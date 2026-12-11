#include "d3d_engine.h"
#include "../core/common.h"

#include "cs_unpack.h"
#include "cs_downsample.h"
#include "cs_flow_level.h"
#include "cs_flow_smooth.h"
#include "vs_quad.h"
#include "ps_composite.h"

#include <dxgi1_3.h>
#include <immintrin.h>
#include <intrin.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <shlwapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <vector>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dcomp.lib")
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "shlwapi.lib")

namespace ff {

using Microsoft::WRL::ComPtr;

namespace {

using PfnDCompositionWaitForCompositorClock = DWORD(WINAPI*)(UINT count, const HANDLE* handles, DWORD timeoutInMs);

PfnDCompositionWaitForCompositorClock getDCompWaitForCompositorClock() {
    static PfnDCompositionWaitForCompositorClock fn = []() -> PfnDCompositionWaitForCompositorClock {
        HMODULE mod = GetModuleHandleW(L"dcomp.dll");
        if (!mod) mod = LoadLibraryW(L"dcomp.dll");
        if (!mod) return nullptr;
        return reinterpret_cast<PfnDCompositionWaitForCompositorClock>(
            GetProcAddress(mod, "DCompositionWaitForCompositorClock"));
    }();
    return fn;
}

bool cpuSupportsAvx2() {
    static const bool supported = []() {
        int info1[4]{};
        __cpuid(info1, 1);
        // Must verify OSXSAVE (bit 27) and OS XMM/YMM state saving before executing AVX2
        if ((info1[2] & (1 << 27)) == 0) return false;
        if ((_xgetbv(0) & 0x6) != 0x6) return false;
        int info0[4]{};
        __cpuid(info0, 0);
        if (info0[0] < 7) return false;
        int ex[4]{};
        __cpuidex(ex, 7, 0);
        return (ex[1] & (1 << 5)) != 0;
    }();
    return supported;
}

inline float halfToFloat(uint16_t h) {
    uint32_t s = (h & 0x8000u) << 16;
    uint32_t e = (h >> 10) & 0x1Fu;
    uint32_t m = h & 0x03FFu;
    uint32_t f = 0;
    if (e == 0) {
        if (m != 0) {
            e = 113;
            while ((m & 0x0400u) == 0) { m <<= 1; --e; }
            m &= 0x03FFu;
            f = s | (e << 23) | (m << 13);
        }
    } else if (e == 31) {
        f = s | 0x7F800000u | (m << 13);
    } else {
        f = s | ((e + 112) << 23) | (m << 13);
    }
    float out = 0.0f;
    memcpy(&out, &f, sizeof(out));
    return out;
}

inline uint32_t blendScalarPremult(uint32_t a, uint32_t b, int t256) {
    int inv256 = 256 - t256;
    uint32_t rb = (((a & 0x00FF00FFu) * inv256 + (b & 0x00FF00FFu) * t256) >> 8) & 0x00FF00FFu;
    uint32_t ag = ((((a >> 8) & 0x00FF00FFu) * inv256 + ((b >> 8) & 0x00FF00FFu) * t256)) & 0xFF00FF00u;
    return rb | ag;
}

inline int divRound65536(int v) {
    return (v >= 0) ? ((v + 32768) >> 16) : -(((-v) + 32768) >> 16);
}

inline void renderSmoothFlowTile8(
    const uint32_t* p0, const uint32_t* p1, const int16_t* rowT0, const int16_t* rowT1,
    int tw, int wy, int wyInv, uint32_t* dst, int tx, int x, int y, int rw, int rh, int t256, int inv256) {
    int txL = (tx > 0) ? (tx - 1) : 0;
    int txR = (tx + 1 < tw) ? (tx + 1) : (tw - 1);
    const int16_t* f0L = rowT0 + txL * 4;
    const int16_t* f0C = rowT0 + tx * 4;
    const int16_t* f0R = rowT0 + txR * 4;
    const int16_t* f1L = rowT1 + txL * 4;
    const int16_t* f1C = rowT1 + tx * 4;
    const int16_t* f1R = rowT1 + txR * 4;

    // Preserve motion cliffs against zero background (>2px) and sharp layer discontinuities (>10px jump) in H and V
    constexpr int kBgJumpQ8 = 2 * 256;
    constexpr int kEdgeJumpQ8 = 10 * 256;
    auto interpVert = [&](const int16_t* top, const int16_t* bot, int& outX, int& outY) {
        int tx0 = top[0], ty0 = top[1], bx0 = bot[0], by0 = bot[1];
        bool topZero = ((tx0 | ty0) == 0);
        bool botZero = ((bx0 | by0) == 0);
        bool snapV = (topZero && std::max(std::abs(bx0), std::abs(by0)) > kBgJumpQ8)
                  || (botZero && std::max(std::abs(tx0), std::abs(ty0)) > kBgJumpQ8)
                  || (std::max(std::abs(tx0 - bx0), std::abs(ty0 - by0)) > kEdgeJumpQ8);
        if (snapV) {
            outX = (wy < 4) ? tx0 : bx0;
            outY = (wy < 4) ? ty0 : by0;
        } else {
            outX = (tx0 * wyInv + bx0 * wy + 4) >> 3;
            outY = (ty0 * wyInv + by0 * wy + 4) >> 3;
        }
    };
    int flX = 0, flY = 0, fcX = 0, fcY = 0, frX = 0, frY = 0;
    interpVert(f0L, f1L, flX, flY);
    interpVert(f0C, f1C, fcX, fcY);
    interpVert(f0R, f1R, frX, frY);

    auto clampNbrH = [&](int& nx, int& ny) {
        bool nZero = ((nx | ny) == 0);
        bool jump = (nZero && std::max(std::abs(fcX), std::abs(fcY)) > kBgJumpQ8)
                 || (std::max(std::abs(nx - fcX), std::abs(ny - fcY)) > kEdgeJumpQ8);
        if (jump) {
            nx = fcX;
            ny = fcY;
        }
    };
    clampNbrH(flX, flY);
    clampNbrH(frX, frY);

    const uint32_t* r0 = p0 + static_cast<size_t>(y) * rw;
    const uint32_t* r1 = p1 + static_cast<size_t>(y) * rw;
    if ((flX | flY | fcX | fcY | frX | frY) == 0) {
        for (int dx = 0; dx < 8; ++dx) {
            dst[x + dx] = blendScalarPremult(r0[x + dx], r1[x + dx], t256);
        }
        return;
    }

    auto blendOcclPremult = [&](uint32_t c0, uint32_t c1, int fx, int fy) -> uint32_t {
        if (std::max(std::abs(fx), std::abs(fy)) >= kBgJumpQ8) {
            uint8_t a0 = static_cast<uint8_t>((c0 >> 24) & 0xFFu);
            uint8_t a1 = static_cast<uint8_t>((c1 >> 24) & 0xFFu);
            // Eliminate translucent half-alpha halo when one warped endpoint lands in empty air
            if ((a0 > 120u && a1 < 24u) || (a1 > 120u && a0 < 24u)) {
                return (t256 < 128) ? c0 : c1;
            }
        }
        return blendScalarPremult(c0, c1, t256);
    };

    // Incremental fixed-point flow across dx=0..3 ([7,9]->[1,15]/16) and dx=4..7 ([15,1]->[9,7]/16)
    // Note: tileFlow stores symmetric f01==f10 in slots [0..1] and [2..3].
    int f0xAcc = flX * 7 + fcX * 9 + 8;
    int f0yAcc = flY * 7 + fcY * 9 + 8;
    int d0x = (fcX - flX) * 2;
    int d0y = (fcY - flY) * 2;
    for (int dx = 0; dx < 4; ++dx) {
        int fx = f0xAcc >> 4;
        int fy = f0yAcc >> 4;
        int pxX = x + dx;
        int sx0 = std::clamp(pxX - divRound65536(fx * t256), 0, rw - 1);
        int sy0 = std::clamp(y - divRound65536(fy * t256), 0, rh - 1);
        int sx1 = std::clamp(pxX + divRound65536(fx * inv256), 0, rw - 1);
        int sy1 = std::clamp(y + divRound65536(fy * inv256), 0, rh - 1);
        dst[pxX] = blendOcclPremult(p0[static_cast<size_t>(sy0) * rw + sx0],
                                    p1[static_cast<size_t>(sy1) * rw + sx1], fx, fy);
        f0xAcc += d0x;
        f0yAcc += d0y;
    }
    int f1xAcc = fcX * 15 + frX + 8;
    int f1yAcc = fcY * 15 + frY + 8;
    int d1x = (frX - fcX) * 2;
    int d1y = (frY - fcY) * 2;
    for (int dx = 4; dx < 8; ++dx) {
        int fx = f1xAcc >> 4;
        int fy = f1yAcc >> 4;
        int pxX = x + dx;
        int sx0 = std::clamp(pxX - divRound65536(fx * t256), 0, rw - 1);
        int sy0 = std::clamp(y - divRound65536(fy * t256), 0, rh - 1);
        int sx1 = std::clamp(pxX + divRound65536(fx * inv256), 0, rw - 1);
        int sy1 = std::clamp(y + divRound65536(fy * inv256), 0, rh - 1);
        dst[pxX] = blendOcclPremult(p0[static_cast<size_t>(sy0) * rw + sx0],
                                    p1[static_cast<size_t>(sy1) * rw + sx1], fx, fy);
        f1xAcc += d1x;
        f1yAcc += d1y;
    }
}

__declspec(noinline) void renderTileFlowAvx2Row(
    const uint32_t* p0, const uint32_t* p1, const int16_t* flowBase, int tw, int th, const uint8_t* tileRow,
    uint32_t* dst, int y, int rw, int rh, int dx0, int dx1, int t256, bool isStatic, bool forceAllTiles) {
    int inv256 = 256 - t256;
    const __m256i vT16 = _mm256_set1_epi16(static_cast<short>(t256));
    const __m256i vInv16 = _mm256_set1_epi16(static_cast<short>(inv256));
    const __m256i vZero = _mm256_setzero_si256();
    int py = y * 2 - 3;
    int ty0 = (py <= 0) ? 0 : std::min(py / 8, th - 1);
    int ty1 = std::min(ty0 + 1, th - 1);
    int wy = (py <= 0 || ty0 >= ty1) ? 0 : (py & 7);
    int wyInv = 8 - wy;
    const int16_t* rowT0 = flowBase ? (flowBase + static_cast<size_t>(ty0) * tw * 4) : nullptr;
    const int16_t* rowT1 = flowBase ? (flowBase + static_cast<size_t>(ty1) * tw * 4) : nullptr;

    for (int x = dx0; x + 8 <= dx1; x += 8) {
        int tx = x >> 3;
        uint8_t mode = tileRow ? tileRow[tx] : 2;
        if (!forceAllTiles && mode == 0) continue;
        if (!isStatic && mode == 2 && rowT0) {
            renderSmoothFlowTile8(p0, p1, rowT0, rowT1, tw, wy, wyInv, dst, tx, x, y, rw, rh, t256, inv256);
            continue;
        }
        const uint32_t* src0Ptr = p0 + y * rw + x;
        const uint32_t* src1Ptr = p1 + y * rw + x;
        __m256i a = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src0Ptr));
        __m256i b = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src1Ptr));
        __m256i alo = _mm256_unpacklo_epi8(a, vZero);
        __m256i blo = _mm256_unpacklo_epi8(b, vZero);
        __m256i ahi = _mm256_unpackhi_epi8(a, vZero);
        __m256i bhi = _mm256_unpackhi_epi8(b, vZero);
        __m256i rlo = _mm256_srli_epi16(_mm256_add_epi16(_mm256_mullo_epi16(alo, vInv16), _mm256_mullo_epi16(blo, vT16)), 8);
        __m256i rhi = _mm256_srli_epi16(_mm256_add_epi16(_mm256_mullo_epi16(ahi, vInv16), _mm256_mullo_epi16(bhi, vT16)), 8);
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + x), _mm256_packus_epi16(rlo, rhi));
    }
}

void renderTileFlowScalarRow(
    const uint32_t* p0, const uint32_t* p1, const int16_t* flowBase, int tw, int th, const uint8_t* tileRow,
    uint32_t* dst, int y, int rw, int rh, int dx0, int dx1, int t256, bool isStatic, bool forceAllTiles) {
    int inv256 = 256 - t256;
    int py = y * 2 - 3;
    int ty0 = (py <= 0) ? 0 : std::min(py / 8, th - 1);
    int ty1 = std::min(ty0 + 1, th - 1);
    int wy = (py <= 0 || ty0 >= ty1) ? 0 : (py & 7);
    int wyInv = 8 - wy;
    const int16_t* rowT0 = flowBase ? (flowBase + static_cast<size_t>(ty0) * tw * 4) : nullptr;
    const int16_t* rowT1 = flowBase ? (flowBase + static_cast<size_t>(ty1) * tw * 4) : nullptr;
    for (int x = dx0; x + 8 <= dx1; x += 8) {
        int tx = x >> 3;
        uint8_t mode = tileRow ? tileRow[tx] : 2;
        if (!forceAllTiles && mode == 0) continue;
        if (!isStatic && mode == 2 && rowT0) {
            renderSmoothFlowTile8(p0, p1, rowT0, rowT1, tw, wy, wyInv, dst, tx, x, y, rw, rh, t256, inv256);
            continue;
        }
        const uint32_t* r0 = p0 + y * rw + x;
        const uint32_t* r1 = p1 + y * rw + x;
        for (int k = 0; k < 8; ++k) {
            dst[x + k] = blendScalarPremult(r0[k], r1[k], t256);
        }
    }
}

struct alignas(16) CbUnpackData {
    uint32_t rgbW, rgbH, alphaW, alphaH;
    uint32_t texRgbW, texRgbH, texAlphaW, texAlphaH;
    float is10BitRgb, is10BitAlpha, pad1, pad2;
};

struct alignas(16) CbDownsampleData {
    uint32_t srcW, srcH, dstW, dstH;
};

struct alignas(16) CbFlowData {
    uint32_t w, h, hasCoarse, searchRad;
    float maxFlowUv, pad0, pad1, pad2;
};

struct alignas(16) CbHitData {
    float u, v, t, inside;
};

struct alignas(16) CbCompositeData {
    float t;
    float opacity;
    uint32_t flowFlags;
    float morphT;
    float rigidBox[4];
    float roiInCanvas[4];
    float prevRoiInCanvas[4];
    float invFrameDim[2];
    float morphActive;
    float sharpStrength;
};

struct KeyframeSlot {
    int kfIndex = -1;
    uint32_t w = 0, h = 0;
    ComPtr<ID3D11Texture2D> rgbaTex;
    ComPtr<ID3D11ShaderResourceView> rgbaSrv;
    ComPtr<ID3D11UnorderedAccessView> rgbaUav;

    uint32_t lw[4]{}, lh[4]{};
    ComPtr<ID3D11Texture2D> guideTex[4];
    ComPtr<ID3D11ShaderResourceView> guideSrv[4];
    ComPtr<ID3D11UnorderedAccessView> guideUav[4];
};

struct FlowBuffers {
    uint32_t w = 0, h = 0;
    uint32_t lw[4]{}, lh[4]{};
    ComPtr<ID3D11Texture2D> pyrTex[4];
    ComPtr<ID3D11ShaderResourceView> pyrSrv[4];
    ComPtr<ID3D11UnorderedAccessView> pyrUav[4];
    ComPtr<ID3D11Texture2D> pyrSmoothTex[4];
    ComPtr<ID3D11ShaderResourceView> pyrSmoothSrv[4];
    ComPtr<ID3D11UnorderedAccessView> pyrSmoothUav[4];

    ComPtr<ID3D11Texture2D> flowTex[2];  // rolling curr/prev final smooth flows
    ComPtr<ID3D11ShaderResourceView> flowSrv[2];
    ComPtr<ID3D11UnorderedAccessView> flowUav[2];
    int currSlot = 0;
};

bool createTex2D(
    ID3D11Device* dev, uint32_t w, uint32_t h, DXGI_FORMAT fmt, UINT bindFlags,
    ComPtr<ID3D11Texture2D>& texOut, ComPtr<ID3D11ShaderResourceView>* srvOut,
    ComPtr<ID3D11UnorderedAccessView>* uavOut, DXGI_FORMAT srvFmt = DXGI_FORMAT_UNKNOWN) {
    D3D11_TEXTURE2D_DESC td{};
    td.Width = std::max(1u, w);
    td.Height = std::max(1u, h);
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = fmt;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = bindFlags;
    if (FAILED(dev->CreateTexture2D(&td, nullptr, texOut.ReleaseAndGetAddressOf()))) return false;
    if (srvOut && (bindFlags & D3D11_BIND_SHADER_RESOURCE)) {
        D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
        sd.Format = (srvFmt == DXGI_FORMAT_UNKNOWN) ? fmt : srvFmt;
        sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        sd.Texture2D.MipLevels = 1;
        if (FAILED(dev->CreateShaderResourceView(texOut.Get(), &sd, srvOut->ReleaseAndGetAddressOf()))) return false;
    }
    if (uavOut && (bindFlags & D3D11_BIND_UNORDERED_ACCESS)) {
        D3D11_UNORDERED_ACCESS_VIEW_DESC ud{};
        ud.Format = fmt;
        ud.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
        if (FAILED(dev->CreateUnorderedAccessView(texOut.Get(), &ud, uavOut->ReleaseAndGetAddressOf()))) return false;
    }
    return true;
}

bool ensureSlotSize(ID3D11Device* dev, KeyframeSlot& s, uint32_t w, uint32_t h) {
    if (s.w == w && s.h == h && s.rgbaTex) return true;
    s.kfIndex = -1;
    s.w = w;
    s.h = h;
    if (!createTex2D(dev, w, h, DXGI_FORMAT_R16G16B16A16_FLOAT,
                     D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS,
                     s.rgbaTex, &s.rgbaSrv, &s.rgbaUav)) {
        return false;
    }
    uint32_t cw = w, ch = h;
    for (int lvl = 0; lvl < 4; ++lvl) {
        s.lw[lvl] = cw;
        s.lh[lvl] = ch;
        if (!createTex2D(dev, cw, ch, DXGI_FORMAT_R16G16_FLOAT,
                         D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS,
                         s.guideTex[lvl], &s.guideSrv[lvl], &s.guideUav[lvl])) {
            return false;
        }
        cw = std::max(8u, (cw + 1u) / 2u);
        ch = std::max(8u, (ch + 1u) / 2u);
    }
    return true;
}

bool ensureFlowSize(ID3D11Device* dev, ID3D11DeviceContext* ctx, FlowBuffers& fb, uint32_t w, uint32_t h) {
    if (fb.w == w && fb.h == h && fb.flowTex[0]) return true;
    fb.w = w;
    fb.h = h;
    uint32_t cw = w, ch = h;
    for (int lvl = 0; lvl < 4; ++lvl) {
        fb.lw[lvl] = cw;
        fb.lh[lvl] = ch;
        if (!createTex2D(dev, cw, ch, DXGI_FORMAT_R16G16B16A16_FLOAT,
                         D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS,
                         fb.pyrTex[lvl], &fb.pyrSrv[lvl], &fb.pyrUav[lvl])) {
            return false;
        }
        if (lvl > 0 && !createTex2D(dev, cw, ch, DXGI_FORMAT_R16G16B16A16_FLOAT,
                                    D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS,
                                    fb.pyrSmoothTex[lvl], &fb.pyrSmoothSrv[lvl], &fb.pyrSmoothUav[lvl])) {
            return false;
        }
        cw = std::max(8u, (cw + 1u) / 2u);
        ch = std::max(8u, (ch + 1u) / 2u);
    }
    for (int i = 0; i < 2; ++i) {
        if (!createTex2D(dev, w, h, DXGI_FORMAT_R16G16B16A16_FLOAT,
                         D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS,
                         fb.flowTex[i], &fb.flowSrv[i], &fb.flowUav[i])) {
            return false;
        }
        static const float zeros[4]{};
        ctx->ClearUnorderedAccessViewFloat(fb.flowUav[i].Get(), zeros);
    }
    fb.currSlot = 0;
    return true;
}

bool createViewsForVideoTex(
    ID3D11Device* dev, ID3D11DeviceContext* ctx,
    ID3D11Texture2D* mfTex, UINT subIdx,
    bool& isP010InOut, uint32_t& texWOut, uint32_t& texHOut,
    ComPtr<ID3D11Texture2D>& scratchOut,
    ComPtr<ID3D11ShaderResourceView>& ySrvOut,
    ComPtr<ID3D11ShaderResourceView>* uvSrvOut) {
    D3D11_TEXTURE2D_DESC td{};
    mfTex->GetDesc(&td);
    texWOut = td.Width;
    texHOut = td.Height;

    DXGI_FORMAT texFmt = td.Format;
    if (texFmt == DXGI_FORMAT_P010) isP010InOut = true;
    else if (texFmt == DXGI_FORMAT_NV12) isP010InOut = false;
    DXGI_FORMAT yFmt = isP010InOut ? DXGI_FORMAT_R16_UNORM : DXGI_FORMAT_R8_UNORM;
    DXGI_FORMAT uvFmt = isP010InOut ? DXGI_FORMAT_R16G16_UNORM : DXGI_FORMAT_R8G8_UNORM;

    // Ensure non-array single-slice SRV compatibility (also releases MF decoder buffer pool fast!)
    bool needScratch = !scratchOut;
    if (!needScratch) {
        D3D11_TEXTURE2D_DESC sd{};
        scratchOut->GetDesc(&sd);
        if (sd.Width != td.Width || sd.Height != td.Height || sd.Format != texFmt) needScratch = true;
    }
    if (needScratch) {
        D3D11_TEXTURE2D_DESC std{};
        std.Width = td.Width;
        std.Height = td.Height;
        std.MipLevels = 1;
        std.ArraySize = 1;
        std.Format = texFmt;
        std.SampleDesc.Count = 1;
        std.Usage = D3D11_USAGE_DEFAULT;
        std.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(dev->CreateTexture2D(&std, nullptr, scratchOut.ReleaseAndGetAddressOf()))) return false;
        ySrvOut.Reset();
        if (uvSrvOut) uvSrvOut->Reset();
    }

    ctx->CopySubresourceRegion(scratchOut.Get(), 0, 0, 0, 0, mfTex, subIdx, nullptr);

    if (!ySrvOut) {
        D3D11_SHADER_RESOURCE_VIEW_DESC ys{};
        ys.Format = yFmt;
        ys.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        ys.Texture2D.MipLevels = 1;
        if (FAILED(dev->CreateShaderResourceView(scratchOut.Get(), &ys, ySrvOut.ReleaseAndGetAddressOf()))) return false;
    }
    if (uvSrvOut && !(*uvSrvOut)) {
        D3D11_SHADER_RESOURCE_VIEW_DESC uvs{};
        uvs.Format = uvFmt;
        uvs.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        uvs.Texture2D.MipLevels = 1;
        if (FAILED(dev->CreateShaderResourceView(scratchOut.Get(), &uvs, uvSrvOut->ReleaseAndGetAddressOf()))) return false;
    }
    return true;
}

uint32_t readU32BE(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

uint64_t readU64BE(const uint8_t* p) {
    return (static_cast<uint64_t>(readU32BE(p)) << 32) | static_cast<uint64_t>(readU32BE(p + 4));
}

bool nextIsobmffBox(const uint8_t*& cur, const uint8_t* end, char typeOut[4],
                    const uint8_t*& payloadOut, const uint8_t*& boxEndOut) {
    if (!cur || cur + 8 > end) return false;
    uint64_t sz = readU32BE(cur);
    std::memcpy(typeOut, cur + 4, 4);
    size_t hdr = 8;
    if (sz == 1) {
        if (cur + 16 > end) return false;
        sz = readU64BE(cur + 8);
        hdr = 16;
    } else if (sz == 0) {
        sz = static_cast<uint64_t>(end - cur);
    }
    if (sz < hdr || sz > static_cast<uint64_t>(end - cur)) return false;
    payloadOut = cur + hdr;
    boxEndOut = cur + sz;
    cur = boxEndOut;
    return true;
}

struct Mp4Av1Track {
    int highBit = -1;
    std::vector<uint8_t> configObus;
};

bool parseAv1cRecord(const uint8_t* data, size_t len, Mp4Av1Track& outInfo) {
    if (!data) return false;
    const uint8_t* rec = nullptr;
    size_t recLen = 0;
    if (len >= 4 && data[0] == 0x81) {
        rec = data;
        recLen = len;
    } else if (len >= 12 && std::memcmp(data + 4, "av1C", 4) == 0 && data[8] == 0x81) {
        rec = data + 8;
        recLen = len - 8;
    } else {
        return false;
    }
    outInfo.highBit = (rec[2] & 0x40) ? 1 : 0;
    if (recLen > 4) {
        outInfo.configObus.assign(rec + 4, rec + recLen);
    } else {
        outInfo.configObus.clear();
    }
    return true;
}

int queryMfAv1Meta(IMFMediaType* mt, std::vector<uint8_t>& seqHdrOut) {
    seqHdrOut.clear();
    if (!mt) return -1;
    const GUID kKeys[2] = {MF_MT_USER_DATA, MF_MT_MPEG_SEQUENCE_HEADER};
    for (const GUID& key : kKeys) {
        UINT32 sz = 0;
        if (SUCCEEDED(mt->GetBlobSize(key, &sz)) && sz >= 4 && sz <= 4096) {
            std::vector<uint8_t> buf(sz);
            UINT32 cb = 0;
            if (SUCCEEDED(mt->GetBlob(key, buf.data(), sz, &cb)) && cb >= 4) {
                buf.resize(cb);
                Mp4Av1Track parsed{};
                if (parseAv1cRecord(buf.data(), cb, parsed)) {
                    if (!parsed.configObus.empty()) seqHdrOut = std::move(parsed.configObus);
                    return parsed.highBit;
                }
                if (key == MF_MT_MPEG_SEQUENCE_HEADER && seqHdrOut.empty()) {
                    seqHdrOut = std::move(buf);
                }
            }
        }
    }
    return -1;
}

std::vector<Mp4Av1Track> scanMp4VideoTracks(const uint8_t* data, size_t len) {
    std::vector<Mp4Av1Track> out;
    if (!data || len < 16) return out;
    const uint8_t* cur = data;
    const uint8_t* end = data + len;
    char t0[4]{};
    const uint8_t *p0 = nullptr, *e0 = nullptr;
    while (nextIsobmffBox(cur, end, t0, p0, e0)) {
        if (std::memcmp(t0, "moov", 4) != 0) continue;
        const uint8_t* mc = p0;
        char t1[4]{};
        const uint8_t *p1 = nullptr, *e1 = nullptr;
        while (nextIsobmffBox(mc, e0, t1, p1, e1)) {
            if (std::memcmp(t1, "trak", 4) != 0) continue;
            const uint8_t* tc = p1;
            char t2[4]{};
            const uint8_t *p2 = nullptr, *e2 = nullptr;
            while (nextIsobmffBox(tc, e1, t2, p2, e2)) {
                if (std::memcmp(t2, "mdia", 4) != 0) continue;
                bool isVide = false;
                Mp4Av1Track trackInfo{};
                const uint8_t* mdc = p2;
                char t3[4]{};
                const uint8_t *p3 = nullptr, *e3 = nullptr;
                while (nextIsobmffBox(mdc, e2, t3, p3, e3)) {
                    if (std::memcmp(t3, "hdlr", 4) == 0 && p3 + 12 <= e3) {
                        isVide = (std::memcmp(p3 + 8, "vide", 4) == 0);
                    } else if (std::memcmp(t3, "minf", 4) == 0) {
                        const uint8_t* minfc = p3;
                        char t4[4]{};
                        const uint8_t *p4 = nullptr, *e4 = nullptr;
                        while (nextIsobmffBox(minfc, e3, t4, p4, e4)) {
                            if (std::memcmp(t4, "stbl", 4) != 0) continue;
                            const uint8_t* stc = p4;
                            char t5[4]{};
                            const uint8_t *p5 = nullptr, *e5 = nullptr;
                            while (nextIsobmffBox(stc, e4, t5, p5, e5)) {
                                if (std::memcmp(t5, "stsd", 4) != 0 || p5 + 8 > e5) continue;
                                const uint8_t* sdc = p5 + 8;
                                char t6[4]{};
                                const uint8_t *p6 = nullptr, *e6 = nullptr;
                                while (nextIsobmffBox(sdc, e5, t6, p6, e6)) {
                                    // VisualSampleEntry fixed header is 78 bytes after box header
                                    if (p6 + 78 <= e6) {
                                        const uint8_t* vc = p6 + 78;
                                        char t7[4]{};
                                        const uint8_t *p7 = nullptr, *e7 = nullptr;
                                        while (nextIsobmffBox(vc, e6, t7, p7, e7)) {
                                            if (std::memcmp(t7, "av1C", 4) == 0) {
                                                parseAv1cRecord(p7, static_cast<size_t>(e7 - p7), trackInfo);
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                if (isVide) out.push_back(std::move(trackInfo));
            }
        }
        break;
    }
    return out;
}

class ClipDecoder {
public:
    void close() {
        reader_.Reset();
        byteStream_.Reset();
        memStream_.Reset();
        clip_ = nullptr;
        rgbStreamIdx_ = 0;
        alphaStreamIdx_ = 1;
        rgbIs10Bit_ = false;
        decodedCount_ = 0;
        eos_ = false;
    }

    bool open(const ClipInfo* clip, IMFDXGIDeviceManager* dxgiMgr, std::string& errOut) {
        close();
        if (!clip || !clip->mp4Data || clip->mp4Size == 0) {
            errOut = "invalid clip mp4 payload";
            return false;
        }
        IStream* rawMem = SHCreateMemStream(clip->mp4Data, clip->mp4Size);
        if (!rawMem) {
            errOut = "SHCreateMemStream failed";
            return false;
        }
        memStream_.Attach(rawMem);

        if (FAILED(MFCreateMFByteStreamOnStream(memStream_.Get(), byteStream_.ReleaseAndGetAddressOf()))) {
            errOut = "MFCreateMFByteStreamOnStream failed";
            close();
            return false;
        }
        ComPtr<IMFAttributes> bsAttrs;
        if (SUCCEEDED(byteStream_.As(&bsAttrs)) && bsAttrs) {
            bsAttrs->SetString(MF_BYTESTREAM_CONTENT_TYPE, L"video/mp4");
        }

        ComPtr<IMFAttributes> attrs;
        if (FAILED(MFCreateAttributes(attrs.ReleaseAndGetAddressOf(), 4))) {
            errOut = "MFCreateAttributes failed";
            close();
            return false;
        }
        if (dxgiMgr) {
            attrs->SetUnknown(MF_SOURCE_READER_D3D_MANAGER, dxgiMgr);
        }
        attrs->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
        attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, FALSE);
        attrs->SetUINT32(MF_LOW_LATENCY, TRUE);

        HRESULT hr = MFCreateSourceReaderFromByteStream(byteStream_.Get(), attrs.Get(), reader_.ReleaseAndGetAddressOf());
        if (FAILED(hr)) {
            errOut = "MFCreateSourceReaderFromByteStream failed";
            close();
            return false;
        }

        // Probe actual track order in MP4 (NEVER assume stream 0 = RGB; Windows MF may reorder streams!)
        struct VideoStreamMeta {
            DWORD sIdx = 0;
            UINT32 w = 0;
            UINT32 h = 0;
            int highBit = -1;
            std::vector<uint8_t> seqHdr;
        };
        std::vector<VideoStreamMeta> vidStreams;
        for (DWORD sIdx = 0; sIdx < 4; ++sIdx) {
            ComPtr<IMFMediaType> nativeMt;
            if (FAILED(reader_->GetNativeMediaType(sIdx, 0, nativeMt.ReleaseAndGetAddressOf()))) continue;
            GUID major{};
            if (FAILED(nativeMt->GetGUID(MF_MT_MAJOR_TYPE, &major)) || major != MFMediaType_Video) continue;
            UINT32 w = 0, h = 0;
            MFGetAttributeSize(nativeMt.Get(), MF_MT_FRAME_SIZE, &w, &h);
            std::vector<uint8_t> seq;
            int hb = queryMfAv1Meta(nativeMt.Get(), seq);
            vidStreams.push_back({sIdx, w, h, hb, std::move(seq)});
        }
        if (vidStreams.size() < 2) {
            errOut = "dual-track video streams missing";
            close();
            return false;
        }

        int foundRgb = -1;
        int foundAlpha = -1;
        const bool sameRes = (clip->rgbW == clip->alphaW && clip->rgbH == clip->alphaH);
        if (!sameRes) {
            for (const auto& vs : vidStreams) {
                if (vs.w == clip->rgbW && vs.h == clip->rgbH && foundRgb < 0) {
                    foundRgb = static_cast<int>(vs.sIdx);
                } else if (vs.w == clip->alphaW && vs.h == clip->alphaH && foundAlpha < 0) {
                    foundAlpha = static_cast<int>(vs.sIdx);
                }
            }
        }

        if (foundRgb < 0 || foundAlpha < 0 || foundRgb == foundAlpha) {
            foundRgb = -1;
            foundAlpha = -1;
            if (sameRes) {
                auto tryResolveByBitDepth = [&](std::vector<VideoStreamMeta>& list) -> bool {
                    int hbRgb = -1, hbAlpha = -1, cntRgb = 0, cntAlpha = 0;
                    for (const auto& vs : list) {
                        if (vs.highBit == 1) {
                            hbRgb = static_cast<int>(vs.sIdx);
                            ++cntRgb;
                        } else if (vs.highBit == 0) {
                            hbAlpha = static_cast<int>(vs.sIdx);
                            ++cntAlpha;
                        }
                    }
                    if (cntRgb == 1 && cntAlpha == 1 && hbRgb != hbAlpha) {
                        foundRgb = hbRgb;
                        foundAlpha = hbAlpha;
                        return true;
                    }
                    return false;
                };

                if (!tryResolveByBitDepth(vidStreams)) {
                    std::vector<Mp4Av1Track> mp4Tracks = scanMp4VideoTracks(clip->mp4Data, clip->mp4Size);
                    // Primary match: compare exact AV1 configOBUs byte-for-byte against MF_MT_MPEG_SEQUENCE_HEADER
                    // (immune to MF SourceReader enumerating MP4 tracks out of container order)
                    for (auto& vs : vidStreams) {
                        if (vs.highBit >= 0 || vs.seqHdr.empty()) continue;
                        int matchedHighBit = -1;
                        int matchCount = 0;
                        for (const auto& tr : mp4Tracks) {
                            if (tr.highBit >= 0 && tr.configObus == vs.seqHdr) {
                                matchedHighBit = tr.highBit;
                                ++matchCount;
                            }
                        }
                        if (matchCount == 1) {
                            vs.highBit = matchedHighBit;
                        }
                    }
                    if (!tryResolveByBitDepth(vidStreams)) {
                        // Secondary positional fallback if sequence headers were identical or stripped
                        for (size_t i = 0; i < vidStreams.size() && i < mp4Tracks.size(); ++i) {
                            if (vidStreams[i].highBit < 0 && mp4Tracks[i].highBit >= 0) {
                                vidStreams[i].highBit = mp4Tracks[i].highBit;
                            }
                        }
                        tryResolveByBitDepth(vidStreams);
                    }
                }
            }

            if (foundRgb < 0 || foundAlpha < 0 || foundRgb == foundAlpha) {
                // Final deterministic fallback: width descending / container order
                if (vidStreams[0].w >= vidStreams[1].w) {
                    foundRgb = static_cast<int>(vidStreams[0].sIdx);
                    foundAlpha = static_cast<int>(vidStreams[1].sIdx);
                } else {
                    foundRgb = static_cast<int>(vidStreams[1].sIdx);
                    foundAlpha = static_cast<int>(vidStreams[0].sIdx);
                }
            }
        }
        if (foundRgb < 0 || foundAlpha < 0 || foundRgb == foundAlpha) {
            errOut = "invalid dual-track stream mapping";
            close();
            return false;
        }
        rgbStreamIdx_ = static_cast<DWORD>(foundRgb);
        alphaStreamIdx_ = static_cast<DWORD>(foundAlpha);

        reader_->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE);
        reader_->SetStreamSelection(rgbStreamIdx_, TRUE);
        reader_->SetStreamSelection(alphaStreamIdx_, TRUE);

        // Configure RGB output subtype: prefer 10-bit P010, fallback NV12
        ComPtr<IMFMediaType> mtRgb;
        MFCreateMediaType(mtRgb.ReleaseAndGetAddressOf());
        mtRgb->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        mtRgb->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_P010);
        if (SUCCEEDED(reader_->SetCurrentMediaType(rgbStreamIdx_, nullptr, mtRgb.Get()))) {
            rgbIs10Bit_ = true;
        } else {
            mtRgb->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
            if (FAILED(reader_->SetCurrentMediaType(rgbStreamIdx_, nullptr, mtRgb.Get()))) {
                errOut = "SetCurrentMediaType RGB failed (neither P010 nor NV12 accepted)";
                close();
                return false;
            }
            rgbIs10Bit_ = false;
        }

        // Configure Alpha output subtype: 8-bit NV12
        ComPtr<IMFMediaType> mtAlpha;
        MFCreateMediaType(mtAlpha.ReleaseAndGetAddressOf());
        mtAlpha->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        mtAlpha->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
        if (FAILED(reader_->SetCurrentMediaType(alphaStreamIdx_, nullptr, mtAlpha.Get()))) {
            errOut = "SetCurrentMediaType Alpha NV12 failed";
            close();
            return false;
        }

        clip_ = clip;
        return true;
    }

    bool rewind() {
        if (!reader_ || !clip_) return false;
        PROPVARIANT var{};
        PropVariantInit(&var);
        var.vt = VT_I8;
        var.hVal.QuadPart = 0;
        HRESULT hr = reader_->SetCurrentPosition(GUID_NULL, var);
        PropVariantClear(&var);
        if (FAILED(hr)) return false;
        eos_ = false;
        decodedCount_ = 0;
        return true;
    }

    bool readFrameIntoTextures(
        ID3D11Device* dev, ID3D11DeviceContext* ctx,
        ComPtr<ID3D11Texture2D>& scratchRgb, ComPtr<ID3D11Texture2D>& scratchRgbUv,
        ComPtr<ID3D11ShaderResourceView>& yRgbSrv, ComPtr<ID3D11ShaderResourceView>& uvRgbSrv,
        ComPtr<ID3D11Texture2D>& scratchAlp, ComPtr<ID3D11ShaderResourceView>& yAlpSrv,
        uint32_t& texRgbW, uint32_t& texRgbH, uint32_t& texAlphaW, uint32_t& texAlphaH,
        bool& is10BitOut, bool& is10BitAlphaOut, bool& usedDxgiOut, bool& eosOut, std::string* failMsgOut = nullptr) {
        eosOut = false;
        usedDxgiOut = false;
        is10BitAlphaOut = false;
        auto setFail = [&](const std::string& m) -> bool {
            if (failMsgOut) *failMsgOut = m;
            return false;
        };
        if (!reader_ || !clip_) {
            eosOut = true;
            return setFail("decoder not open");
        }

        auto pullOneSample = [&](DWORD sIdx, const char* tag, ComPtr<IMFSample>& sampleOut) -> bool {
            for (int tries = 0; tries < 8; ++tries) {
                DWORD act = 0, flags = 0;
                LONGLONG ts = 0;
                ComPtr<IMFSample> smp;
                HRESULT hr = reader_->ReadSample(sIdx, 0, &act, &flags, &ts, smp.ReleaseAndGetAddressOf());
                if (FAILED(hr)) {
                    char buf[128];
                    snprintf(buf, sizeof(buf), "ReadSample(%s idx=%lu) hr=0x%08X", tag, static_cast<unsigned long>(sIdx), static_cast<unsigned int>(hr));
                    return setFail(buf);
                }
                if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
                    eosOut = true;
                    return setFail(std::string("EOS on ") + tag);
                }
                if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) {
                    ComPtr<IMFMediaType> cmt;
                    if (sIdx == rgbStreamIdx_ && SUCCEEDED(reader_->GetCurrentMediaType(sIdx, cmt.ReleaseAndGetAddressOf()))) {
                        GUID sub{};
                        if (SUCCEEDED(cmt->GetGUID(MF_MT_SUBTYPE, &sub))) {
                            rgbIs10Bit_ = (sub == MFVideoFormat_P010);
                        }
                    }
                }
                if (smp) {
                    sampleOut = smp;
                    return true;
                }
            }
            return setFail(std::string("8 tries no sample on ") + tag);
        };

        ComPtr<IMFSample> smpRgb, smpAlpha;
        if (!pullOneSample(rgbStreamIdx_, "rgb", smpRgb)) return false;
        if (!pullOneSample(alphaStreamIdx_, "alpha", smpAlpha)) return false;

        auto bindSample = [&](IMFSample* smp, bool& isP010, bool isRgb,
                              ComPtr<ID3D11Texture2D>& scratchY,
                              ComPtr<ID3D11Texture2D>* scratchUv,
                              ComPtr<ID3D11ShaderResourceView>& ySrv,
                              ComPtr<ID3D11ShaderResourceView>* uvSrv,
                              uint32_t expectW, uint32_t expectH,
                              uint32_t& twOut, uint32_t& thOut, bool& sampleDxgiOut) -> bool {
            sampleDxgiOut = false;
            ComPtr<IMFMediaBuffer> buf;
            if (FAILED(smp->GetBufferByIndex(0, buf.ReleaseAndGetAddressOf())) || !buf) return false;
            ComPtr<IMFDXGIBuffer> dxgiBuf;
            if (SUCCEEDED(buf.As(&dxgiBuf)) && dxgiBuf) {
                ComPtr<ID3D11Texture2D> mfTex;
                UINT subIdx = 0;
                if (SUCCEEDED(dxgiBuf->GetResource(IID_PPV_ARGS(mfTex.ReleaseAndGetAddressOf()))) &&
                    SUCCEEDED(dxgiBuf->GetSubresourceIndex(&subIdx))) {
                    sampleDxgiOut = true;
                    D3D11_TEXTURE2D_DESC dbgTd{};
                    mfTex->GetDesc(&dbgTd);
                    bool ok = createViewsForVideoTex(dev, ctx, mfTex.Get(), subIdx, isP010, twOut, thOut, scratchY, ySrv, uvSrv);
                    if (!ok && failMsgOut) {
                        char bufMsg[160];
                        snprintf(bufMsg, sizeof(bufMsg), "dxgi %s view fail fmt=%u %ux%u rgbIdx=%lu alpIdx=%lu",
                                 isRgb ? "rgb" : "alp", static_cast<unsigned>(dbgTd.Format),
                                 dbgTd.Width, dbgTd.Height,
                                 static_cast<unsigned long>(rgbStreamIdx_),
                                 static_cast<unsigned long>(alphaStreamIdx_));
                        *failMsgOut = bufMsg;
                    }
                    return ok;
                }
            }

            // Software fallback upload (clean R8/R16 + R8G8/R16G16 split for WARP / VMs)
            BYTE* ptr = nullptr;
            DWORD curLen = 0;
            if (FAILED(buf->Lock(&ptr, nullptr, &curLen)) || !ptr) return false;
            uint32_t alignedH = ((expectH + 15u) / 16u) * 16u;
            uint32_t bpp = isP010 ? 2u : 1u;
            uint32_t useW = expectW;
            uint32_t useH = (curLen >= expectW * alignedH * 3 / 2 * bpp) ? alignedH : expectH;
            DXGI_FORMAT yFmt = isP010 ? DXGI_FORMAT_R16_UNORM : DXGI_FORMAT_R8_UNORM;
            DXGI_FORMAT uvFmt = isP010 ? DXGI_FORMAT_R16G16_UNORM : DXGI_FORMAT_R8G8_UNORM;
            bool ok = true;

            auto ensurePlane = [&](ComPtr<ID3D11Texture2D>& tx, ComPtr<ID3D11ShaderResourceView>& sv,
                                   uint32_t pw, uint32_t ph, DXGI_FORMAT pfmt) -> bool {
                bool need = !tx;
                if (!need) {
                    D3D11_TEXTURE2D_DESC sd{};
                    tx->GetDesc(&sd);
                    if (sd.Width != pw || sd.Height != ph || sd.Format != pfmt) need = true;
                }
                if (need) {
                    D3D11_TEXTURE2D_DESC std{};
                    std.Width = pw; std.Height = ph; std.MipLevels = 1; std.ArraySize = 1;
                    std.Format = pfmt; std.SampleDesc.Count = 1;
                    std.Usage = D3D11_USAGE_DEFAULT; std.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                    if (FAILED(dev->CreateTexture2D(&std, nullptr, tx.ReleaseAndGetAddressOf()))) return false;
                    sv.Reset();
                }
                if (!sv) {
                    D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
                    sd.Format = pfmt; sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sd.Texture2D.MipLevels = 1;
                    if (FAILED(dev->CreateShaderResourceView(tx.Get(), &sd, sv.ReleaseAndGetAddressOf()))) return false;
                }
                return true;
            };

            ok = ensurePlane(scratchY, ySrv, useW, useH, yFmt);
            if (ok) {
                ctx->UpdateSubresource(scratchY.Get(), 0, nullptr, ptr, useW * bpp, 0);
            }
            if (ok && scratchUv && uvSrv) {
                uint32_t uvw = std::max(1u, useW / 2u);
                uint32_t uvh = std::max(1u, useH / 2u);
                const BYTE* uvPtr = ptr + static_cast<size_t>(useW) * useH * bpp;
                if (uvPtr + static_cast<size_t>(uvw) * uvh * 2u * bpp <= ptr + curLen) {
                    ok = ensurePlane(*scratchUv, *uvSrv, uvw, uvh, uvFmt);
                    if (ok) ctx->UpdateSubresource(scratchUv->Get(), 0, nullptr, uvPtr, uvw * 2u * bpp, 0);
                }
            }
            twOut = useW;
            thOut = useH;
            buf->Unlock();
            return ok;
        };

        bool rgbDxgi = false, alpDxgi = false;
        bool actualRgb10 = rgbIs10Bit_;
        bool actualAlp10 = false;
        if (!bindSample(smpRgb.Get(), actualRgb10, true, scratchRgb, &scratchRgbUv, yRgbSrv, &uvRgbSrv,
                        clip_->rgbW, clip_->rgbH, texRgbW, texRgbH, rgbDxgi)) {
            if (failMsgOut && failMsgOut->empty()) *failMsgOut = "bindSample rgb failed";
            return false;
        }
        if (!bindSample(smpAlpha.Get(), actualAlp10, false, scratchAlp, nullptr, yAlpSrv, nullptr,
                        clip_->alphaW, clip_->alphaH, texAlphaW, texAlphaH, alpDxgi)) {
            if (failMsgOut && failMsgOut->empty()) *failMsgOut = "bindSample alpha failed";
            return false;
        }
        usedDxgiOut = rgbDxgi && alpDxgi;
        is10BitOut = actualRgb10;
        is10BitAlphaOut = actualAlp10;
        ++decodedCount_;
        return true;
    }

    const ClipInfo* clip() const { return clip_; }
    uint32_t decodedCount() const { return decodedCount_; }

private:
    const ClipInfo* clip_ = nullptr;
    ComPtr<IStream> memStream_;
    ComPtr<IMFByteStream> byteStream_;
    ComPtr<IMFSourceReader> reader_;
    DWORD rgbStreamIdx_ = 0;
    DWORD alphaStreamIdx_ = 1;
    bool rgbIs10Bit_ = false;
    uint32_t decodedCount_ = 0;
    bool eos_ = false;
};

}  // namespace

struct D3DEngine::Impl {
    HWND hwnd = nullptr;
    const PakArchive* pak = nullptr;
    RenderCallbacks callbacks;

    // Synchronized shared state from UI thread
    mutable std::mutex stateMtx;
    int targetWidthPx = 440;
    int targetHeightPx = 248;
    float dpiScale = 1.0f;
    int opacityPct = 100;
    double playbackRate = 1.0;
    bool paused = false;
    bool sessionLocked = false;
    bool reducedMotion = false;
    bool cursorInside = false;
    float cursorCanvasU = 0.5f;
    float cursorCanvasV = 0.5f;
    int cursorProbeW = 0;
    int cursorProbeH = 0;

    uint64_t targetGeomSeq = 1;
    uint64_t appliedGeomSeq = 1;
    uint64_t awaitingUiCommitSeq = 0;
    bool pendingPosValid = false;
    int pendingPosX = 0;
    int pendingPosY = 0;
    bool sharpReopenPending = false;
    bool showingResizePreview = false;
    int64_t lastTargetChangeMs = 0;
    uint64_t staleResizeAborts = 0;
    uint32_t uiCommitFailStreak = 0;
    bool needsFullDrawOnUnlock = false;

    std::vector<uint32_t> sharpSourceBgra;
    int sharpSourceW = 0;
    int sharpSourceH = 0;
    const ClipInfo* sharpSourceClip = nullptr;

    mutable std::mutex uiCommitMtx;
    bool hasPendingUiCommit = false;
    UiCommitFrame pendingUiCommit;

    struct ClipRequest {
        bool pending = false;
        std::string clipId;
        std::string source = "automatic";
        int generation = 0;
        bool manualRestart = false;
    } nextReq;

    struct HintRequest {
        bool dirty = false;
        std::string textUtf8;
        int64_t endMs = 0;
    } hintReq;

    mutable std::mutex statsMtx;
    RenderStatsSnapshot stats;

    HANDLE wakeEvent = nullptr;
    std::atomic<bool> stopFlag{false};
    std::thread renderThread;

    // D3D11 + MF Device resources (owned exclusively by renderThread)
    UINT mfResetToken = 0;
    bool mfStarted = false;
    ComPtr<IDXGIFactory2> dxgiFactory;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<IMFDXGIDeviceManager> dxgiMgr;

    ComPtr<ID2D1Factory1> d2dFactory;
    ComPtr<IDWriteFactory> dwriteFactory;
    ComPtr<IDWriteTextFormat> textFormat;

    // Shaders + Pipeline state (GPU Burst Pass 1 only)
    ComPtr<ID3D11ComputeShader> csUnpack;
    ComPtr<ID3D11ComputeShader> csDownsample;
    ComPtr<ID3D11ComputeShader> csFlowLevel;
    ComPtr<ID3D11ComputeShader> csFlowSmooth;
    ComPtr<ID3D11VertexShader> vsQuad;
    ComPtr<ID3D11PixelShader> psComposite;
    ComPtr<ID3D11SamplerState> sampLinear;
    ComPtr<ID3D11SamplerState> sampPoint;
    ComPtr<ID3D11BlendState> blendOpaquePreMult;
    ComPtr<ID3D11Buffer> cbUnpack;
    ComPtr<ID3D11Buffer> cbDown;
    ComPtr<ID3D11Buffer> cbFlow;
    ComPtr<ID3D11Buffer> cbComp;

    uint8_t lastHoverAlpha = 0;

    // NVDEC temporary per-track single-slice scratch + SRVs
    ComPtr<ID3D11Texture2D> scratchRgb, scratchRgbUv, scratchAlp;
    ComPtr<ID3D11ShaderResourceView> srvRgbY, srvRgbUV, srvAlpY;
    bool useWarpDriver = false;

    // Live ULW DIBSurface + D2D Hint DC target (zero 120Hz D3D11/SwapChain driver wakeups)
    HDC ulwScreenDc = nullptr;
    HDC ulwMemDc = nullptr;
    HBITMAP ulwDibBmp = nullptr;
    HGDIOBJ ulwOldBmp = nullptr;
    uint32_t* ulwBits = nullptr;
    int ulwW = 0, ulwH = 0;

    HDC hintMemDc = nullptr;
    HBITMAP hintDibBmp = nullptr;
    HGDIOBJ hintOldBmp = nullptr;
    uint32_t* hintBits = nullptr;
    ComPtr<ID2D1DCRenderTarget> d2dDcRt;

    // GPU Burst Export helpers (used ONLY on uncached Pass 1 keyframes)
    ComPtr<ID3D11Texture2D> roiRtTex, roiStageTex;
    ComPtr<ID3D11RenderTargetView> roiRtv;
    int roiTexW = 0, roiTexH = 0;
    ComPtr<ID3D11Texture2D> flowStageTex;
    uint32_t flowStageW = 0, flowStageH = 0;

    struct CpuKfData {
        bool hasRgba = false;
        bool hasFlow = false;
        std::vector<uint32_t> bgra;
        std::vector<int16_t> tileFlow;
        std::vector<uint8_t> tileDirty;
        RECT dirtyRel{0, 0, 0, 0};
        int pairMaxSignal = 255;
        int dirtyTilePct = 100;
    };
    struct CpuClipEntry {
        const ClipInfo* clip = nullptr;
        int winW = 0, winH = 0;
        int rx0 = 0, ry0 = 0, rw = 0, rh = 0;
        int tw = 0, th = 0;
        std::vector<CpuKfData> kfs;
        bool streamingOnly = false;
        bool allCached = false;
        uint64_t approxBytes = 0;
    };

    // Decoding & Playback State
    ClipDecoder decoder;
    const ClipInfo* activeClip = nullptr;
    int activeGen = 0;
    std::string activeSource = "automatic";
    KeyframeSlot kfSlots[3];
    FlowBuffers flowBuf;
    std::deque<CpuClipEntry> cpuCache;
    CpuClipEntry* activeCpuEntry = nullptr;
    int lastCacheWinW = 0, lastCacheWinH = 0;
    RECT prevPairDirtyWin{0, 0, 0, 0};
    uint32_t prevDrawnKf = UINT32_MAX;
    int prevDrawnT256 = -1;
    const ClipInfo* prevDrawnClip = nullptr;
    int prevDrawnGen = -1;
    std::vector<uint32_t> morphFullCanvas;
    int morphWinW = 0, morphWinH = 0;
    RECT morphUnionWin{0, 0, 0, 0};
    bool morphNeedClearUnion = false;
    RECT lastHintRectWin{0, 0, 0, 0};
    bool hintClearedDirty = false;
    bool hasRenderedOnce = false;
    const ClipInfo* lastStaticClip = nullptr;
    int lastStaticGen = -1;
    uint32_t lastStaticKf = UINT32_MAX;
    int lastStaticOp = -1;
    int lastStaticW = -1;
    int lastStaticH = -1;
    int lastDrawnOpPct = -1;
    int64_t activeHintEndMs = 0;
    uint32_t currKf = 0;
    double clipTimeSec = 0.0;
    double lastTickSec = 0.0;
    int64_t clipLoopCount = 0;

    // Morph Snapshot State
    ComPtr<ID3D11Texture2D> morphPrevTex;
    ComPtr<ID3D11ShaderResourceView> morphPrevSrv;
    uint32_t morphPrevW = 0, morphPrevH = 0;
    float prevRoiCanvas[4]{0.0f, 0.0f, 1.0f, 1.0f};
    bool morphActive = false;
    double morphElapsedSec = 0.0;
    double morphDurationSec = 0.14;

    int currSwapW = 0, currSwapH = 0;
    uint32_t hintSurfW = 0, hintSurfH = 0;
    bool hintVisible = false;
    double refreshHz = 60.0;
    std::atomic<bool> displayDirty{false};
    uint32_t deviceLostCount = 0;
    uint64_t hwDecodeFrames = 0;
    uint64_t swFallbackFrames = 0;
    uint64_t staticSkips = 0;
    std::string gpuAdapterName;
    double ewmaDecodeUs = 0.0;
    double ewmaFlowUs = 0.0;
    double ewmaDrawUs = 0.0;
    double ewmaPresentUs = 0.0;
    double ewmaWaitUs = 0.0;

    bool ensureUlwDibSize(int w, int h);
    bool ensureGpuRoiTarget(int rw, int rh);
    CpuClipEntry* findOrCreateCpuCache(const ClipInfo* clip, int w, int h);
    void evictIncompleteCpuEntries(const ClipInfo* keepClip);
    void cacheRenderedKeyframeFromGpu(uint32_t kfIdx, ID3D11ShaderResourceView* rgbaSrv);
    void cacheTileFlowAndDirtyFromGpu(uint32_t k0, uint32_t k1, bool isStatic);
    bool initGraphics(std::string& errOut);
    void releaseGraphics();
    bool resizeSwapChainIfNeeded(int w, int h);
    bool openClipOnRenderThread(const ClipInfo* clip, int gen, const std::string& source, bool keepMorph, bool preservePhase = false);
    bool decodeKeyframeIntoSlot(uint32_t kfIdx);
    void computeOpticalFlowForPair(uint32_t k0, uint32_t k1, bool isStatic);
    void captureMorphSnapshotFromCurrent(uint32_t slotIdx);
    void updateHintSurface(const std::string& textUtf8, float alphaFade);
    double queryWindowRefreshHz() const;
    bool composeActiveClipIntoUlw(bool advancing, bool allowCacheBuild, RECT& drawRectWinOut, uint32_t& outK0, float& outTPhase, int& outRx0, int& outRy0, int& outRw, int& outRh, bool& outIsPairStatic, double userRate, bool redMotion);
    void renderAndPostGeomCommit(uint64_t capturedSeq, int capW, int capH, bool capHasPos, int capX, int capY, int capOpPct, bool capLocked, double userRate, bool redMotion);
    void renderLoop();
    void renderFrameAndPresent(bool advancing);
};

static void resampleBgraPremult(const uint32_t* src, int sw, int sh, uint32_t* dst, int dw, int dh) {
    if (!src || !dst || sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return;
    if (sw == dw && sh == dh) {
        memcpy(dst, src, static_cast<size_t>(dw) * dh * 4);
        return;
    }
    const float sxScale = static_cast<float>(sw) / static_cast<float>(dw);
    const float syScale = static_cast<float>(sh) / static_cast<float>(dh);
    for (int y = 0; y < dh; ++y) {
        float fy = (static_cast<float>(y) + 0.5f) * syScale - 0.5f;
        int y0 = std::clamp(static_cast<int>(std::floor(fy)), 0, sh - 1);
        int y1 = std::min(y0 + 1, sh - 1);
        int wy1 = static_cast<int>(std::clamp(std::lround((fy - static_cast<float>(y0)) * 256.0f), 0L, 256L));
        int wy0 = 256 - wy1;
        const uint32_t* r0 = src + y0 * sw;
        const uint32_t* r1 = src + y1 * sw;
        uint32_t* dr = dst + y * dw;
        for (int x = 0; x < dw; ++x) {
            float fx = (static_cast<float>(x) + 0.5f) * sxScale - 0.5f;
            int x0 = std::clamp(static_cast<int>(std::floor(fx)), 0, sw - 1);
            int x1 = std::min(x0 + 1, sw - 1);
            int wx1 = static_cast<int>(std::clamp(std::lround((fx - static_cast<float>(x0)) * 256.0f), 0L, 256L));
            int wx0 = 256 - wx1;

            int w00 = (wx0 * wy0 + 128) >> 8;
            int w10 = (wx1 * wy0 + 128) >> 8;
            int w01 = (wx0 * wy1 + 128) >> 8;
            int w11 = std::max(0, 256 - w00 - w10 - w01);

            uint32_t c00 = r0[x0], c10 = r0[x1], c01 = r1[x0], c11 = r1[x1];
            uint32_t b = (((c00 & 0xFFu) * w00 + (c10 & 0xFFu) * w10 + (c01 & 0xFFu) * w01 + (c11 & 0xFFu) * w11 + 128u) >> 8);
            uint32_t g = ((((c00 >> 8) & 0xFFu) * w00 + ((c10 >> 8) & 0xFFu) * w10 + ((c01 >> 8) & 0xFFu) * w01 + ((c11 >> 8) & 0xFFu) * w11 + 128u) >> 8);
            uint32_t r = ((((c00 >> 16) & 0xFFu) * w00 + ((c10 >> 16) & 0xFFu) * w10 + ((c01 >> 16) & 0xFFu) * w01 + ((c11 >> 16) & 0xFFu) * w11 + 128u) >> 8);
            uint32_t a = ((((c00 >> 24) & 0xFFu) * w00 + ((c10 >> 24) & 0xFFu) * w10 + ((c01 >> 24) & 0xFFu) * w01 + ((c11 >> 24) & 0xFFu) * w11 + 128u) >> 8);
            dr[x] = (std::min(255u, a) << 24) | (std::min(255u, r) << 16) | (std::min(255u, g) << 8) | std::min(255u, b);
        }
    }
}

double D3DEngine::Impl::queryWindowRefreshHz() const {
    if (!hwnd) return 60.0;
    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (mon && GetMonitorInfoW(mon, &mi)) {
        DEVMODEW dm{};
        dm.dmSize = sizeof(dm);
        if (EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency >= 24) {
            return static_cast<double>(dm.dmDisplayFrequency);
        }
    }
    return 60.0;
}

bool D3DEngine::Impl::initGraphics(std::string& errOut) {
    if (!mfStarted) {
        if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) {
            errOut = "MFStartup failed";
            return false;
        }
        mfStarted = true;
    }

    if (FAILED(CreateDXGIFactory2(0, IID_PPV_ARGS(dxgiFactory.ReleaseAndGetAddressOf())))) {
        errOut = "CreateDXGIFactory2 failed";
        return false;
    }

    wchar_t modeEnv[64]{};
    DWORD modeLen = GetEnvironmentVariableW(L"FATFISH_RENDER_MODE", modeEnv, 64);
    std::wstring modeStr = (modeLen > 0) ? ToLowerWide(std::wstring(modeEnv, modeLen)) : L"gpu_burst_ulw";
    useWarpDriver = (modeStr == L"warp");

    static const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    HRESULT hr = E_FAIL;
    if (!useWarpDriver) {
        UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT;
        hr = D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
            levels, ARRAYSIZE(levels), D3D11_SDK_VERSION,
            device.ReleaseAndGetAddressOf(), nullptr, ctx.ReleaseAndGetAddressOf());
    }
    if (FAILED(hr)) {
        useWarpDriver = true;
        UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        hr = D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags,
            levels, ARRAYSIZE(levels), D3D11_SDK_VERSION,
            device.ReleaseAndGetAddressOf(), nullptr, ctx.ReleaseAndGetAddressOf());
    }
    if (FAILED(hr) || !device || !ctx) {
        errOut = "D3D11CreateDevice failed";
        return false;
    }

    if (!useWarpDriver) {
        ComPtr<ID3D10Multithread> mt;
        if (SUCCEEDED(device.As(&mt)) && mt) {
            mt->SetMultithreadProtected(TRUE);
        }
        if (SUCCEEDED(MFCreateDXGIDeviceManager(&mfResetToken, dxgiMgr.ReleaseAndGetAddressOf())) && dxgiMgr) {
            dxgiMgr->ResetDevice(device.Get(), mfResetToken);
        }
    }

    ComPtr<IDXGIDevice> dxgiDev;
    if (FAILED(device.As(&dxgiDev))) {
        errOut = "Query IDXGIDevice failed";
        return false;
    }
    ComPtr<IDXGIAdapter> dxgiAdapter;
    if (SUCCEEDED(dxgiDev->GetAdapter(dxgiAdapter.ReleaseAndGetAddressOf())) && dxgiAdapter) {
        DXGI_ADAPTER_DESC ad{};
        if (SUCCEEDED(dxgiAdapter->GetDesc(&ad))) {
            gpuAdapterName = WideToUtf8(ad.Description);
        }
    }
    // Note: WS_EX_LAYERED uses DCompositionWaitForCompositorClock directly (no DComp visual tree attached to HWND).

    // Direct2D DC RenderTarget + DirectWrite for crisp translucent Hint pill in RAM
    D2D1_FACTORY_OPTIONS d2dOpts{};
    if (SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &d2dOpts,
                                    reinterpret_cast<void**>(d2dFactory.ReleaseAndGetAddressOf())))) {
        D2D1_RENDER_TARGET_PROPERTIES rtp = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            0.0f, 0.0f, D2D1_RENDER_TARGET_USAGE_NONE, D2D1_FEATURE_LEVEL_DEFAULT);
        d2dFactory->CreateDCRenderTarget(&rtp, d2dDcRt.ReleaseAndGetAddressOf());
    }
    if (SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                      reinterpret_cast<IUnknown**>(dwriteFactory.ReleaseAndGetAddressOf())))) {
        dwriteFactory->CreateTextFormat(
            L"Microsoft YaHei UI", nullptr,
            DWRITE_FONT_WEIGHT_MEDIUM, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
            13.5f, L"zh-CN", textFormat.ReleaseAndGetAddressOf());
        if (textFormat) {
            textFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            textFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }

    // Compile prebuilt shaders from embedded headers (zero runtime d3dcompiler dep)
    if (FAILED(device->CreateComputeShader(g_CS_UnpackFrame, sizeof(g_CS_UnpackFrame), nullptr, csUnpack.ReleaseAndGetAddressOf())) ||
        FAILED(device->CreateComputeShader(g_CS_DownsampleGuide, sizeof(g_CS_DownsampleGuide), nullptr, csDownsample.ReleaseAndGetAddressOf())) ||
        FAILED(device->CreateComputeShader(g_CS_FlowPyramidLevel, sizeof(g_CS_FlowPyramidLevel), nullptr, csFlowLevel.ReleaseAndGetAddressOf())) ||
        FAILED(device->CreateComputeShader(g_CS_FlowBilateralFilter, sizeof(g_CS_FlowBilateralFilter), nullptr, csFlowSmooth.ReleaseAndGetAddressOf())) ||
        FAILED(device->CreateVertexShader(g_VS_FullscreenQuad, sizeof(g_VS_FullscreenQuad), nullptr, vsQuad.ReleaseAndGetAddressOf())) ||
        FAILED(device->CreatePixelShader(g_PS_InterpolateComposite, sizeof(g_PS_InterpolateComposite), nullptr, psComposite.ReleaseAndGetAddressOf()))) {
        errOut = "CreateShader failed";
        return false;
    }

    auto makeCb = [&](UINT byteSz, ComPtr<ID3D11Buffer>& out) {
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = ((byteSz + 15u) / 16u) * 16u;
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        return SUCCEEDED(device->CreateBuffer(&bd, nullptr, out.ReleaseAndGetAddressOf()));
    };
    if (!makeCb(sizeof(CbUnpackData), cbUnpack) ||
        !makeCb(sizeof(CbDownsampleData), cbDown) ||
        !makeCb(sizeof(CbFlowData), cbFlow) ||
        !makeCb(sizeof(CbCompositeData), cbComp)) {
        errOut = "Create constant buffers failed";
        return false;
    }

    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    device->CreateSamplerState(&sd, sampLinear.ReleaseAndGetAddressOf());
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    device->CreateSamplerState(&sd, sampPoint.ReleaseAndGetAddressOf());

    D3D11_BLEND_DESC bld{};
    bld.RenderTarget[0].BlendEnable = FALSE;
    bld.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    device->CreateBlendState(&bld, blendOpaquePreMult.ReleaseAndGetAddressOf());

    int initW = 440, initH = 248;
    {
        std::lock_guard<std::mutex> lk(stateMtx);
        initW = std::max(64, targetWidthPx);
        initH = std::max(48, targetHeightPx);
    }
    if (!ensureUlwDibSize(initW, initH)) {
        errOut = "Create ULW DIBSurface failed";
        return false;
    }
    refreshHz = queryWindowRefreshHz();
    return true;
}

bool D3DEngine::Impl::ensureUlwDibSize(int w, int h) {
    w = std::max(64, w);
    h = std::max(48, h);
    if (ulwDibBmp && w == ulwW && h == ulwH) return true;

    if (!ulwScreenDc) ulwScreenDc = GetDC(nullptr);
    if (!ulwMemDc && ulwScreenDc) ulwMemDc = CreateCompatibleDC(ulwScreenDc);
    if (!ulwScreenDc || !ulwMemDc) return false;

    if (ulwDibBmp) {
        SelectObject(ulwMemDc, ulwOldBmp);
        DeleteObject(ulwDibBmp);
        ulwDibBmp = nullptr;
        ulwBits = nullptr;
    }

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* rawBits = nullptr;
    ulwDibBmp = CreateDIBSection(ulwScreenDc, &bi, DIB_RGB_COLORS, &rawBits, nullptr, 0);
    if (!ulwDibBmp || !rawBits) return false;
    ulwOldBmp = SelectObject(ulwMemDc, ulwDibBmp);
    ulwBits = static_cast<uint32_t*>(rawBits);
    memset(ulwBits, 0, static_cast<size_t>(w) * h * 4);
    ulwW = w;
    ulwH = h;
    currSwapW = w;
    currSwapH = h;
    hasRenderedOnce = false;
    prevDrawnClip = nullptr;
    lastStaticClip = nullptr;
    prevDrawnT256 = -1;
    return true;
}

bool D3DEngine::Impl::resizeSwapChainIfNeeded(int w, int h) {
    return ensureUlwDibSize(w, h);
}

void D3DEngine::Impl::releaseGraphics() {
    decoder.close();
    cpuCache.clear();
    activeCpuEntry = nullptr;
    lastStaticClip = nullptr;
    prevDrawnClip = nullptr;
    roiRtv.Reset();
    roiRtTex.Reset();
    roiStageTex.Reset();
    flowStageTex.Reset();
    roiTexW = roiTexH = 0;
    flowStageW = flowStageH = 0;
    d2dDcRt.Reset();
    if (hintDibBmp) {
        SelectObject(hintMemDc, hintOldBmp);
        DeleteObject(hintDibBmp);
        hintDibBmp = nullptr;
        hintBits = nullptr;
    }
    if (hintMemDc) { DeleteDC(hintMemDc); hintMemDc = nullptr; }
    if (ulwDibBmp) {
        SelectObject(ulwMemDc, ulwOldBmp);
        DeleteObject(ulwDibBmp);
        ulwDibBmp = nullptr;
        ulwBits = nullptr;
    }
    if (ulwMemDc) { DeleteDC(ulwMemDc); ulwMemDc = nullptr; }
    if (ulwScreenDc) { ReleaseDC(nullptr, ulwScreenDc); ulwScreenDc = nullptr; }
    for (int i = 0; i < 3; ++i) kfSlots[i] = KeyframeSlot{};
    flowBuf = FlowBuffers{};
    morphPrevTex.Reset();
    morphPrevSrv.Reset();
    morphPrevW = morphPrevH = 0;
    scratchRgb.Reset();
    scratchRgbUv.Reset();
    scratchAlp.Reset();
    srvRgbY.Reset();
    srvRgbUV.Reset();
    srvAlpY.Reset();
    textFormat.Reset();
    dwriteFactory.Reset();
    d2dFactory.Reset();
    cbUnpack.Reset();
    cbDown.Reset();
    cbFlow.Reset();
    cbComp.Reset();
    blendOpaquePreMult.Reset();
    sampPoint.Reset();
    sampLinear.Reset();
    psComposite.Reset();
    vsQuad.Reset();
    csFlowSmooth.Reset();
    csFlowLevel.Reset();
    csDownsample.Reset();
    csUnpack.Reset();
    if (dxgiMgr) { dxgiMgr.Reset(); }
    ctx.Reset();
    device.Reset();
    dxgiFactory.Reset();
    currSwapW = currSwapH = 0;
    hintSurfW = hintSurfH = 0;
    hintVisible = false;
    if (mfStarted) {
        MFShutdown();
        mfStarted = false;
    }
}

bool D3DEngine::Impl::ensureGpuRoiTarget(int rw, int rh) {
    if (roiRtTex && roiTexW == rw && roiTexH == rh) return true;
    roiRtv.Reset();
    roiRtTex.Reset();
    roiStageTex.Reset();
    D3D11_TEXTURE2D_DESC td{};
    td.Width = static_cast<UINT>(rw);
    td.Height = static_cast<UINT>(rh);
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_RENDER_TARGET;
    if (FAILED(device->CreateTexture2D(&td, nullptr, roiRtTex.ReleaseAndGetAddressOf()))) return false;
    if (FAILED(device->CreateRenderTargetView(roiRtTex.Get(), nullptr, roiRtv.ReleaseAndGetAddressOf()))) return false;
    td.Usage = D3D11_USAGE_STAGING;
    td.BindFlags = 0;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(device->CreateTexture2D(&td, nullptr, roiStageTex.ReleaseAndGetAddressOf()))) return false;
    roiTexW = rw;
    roiTexH = rh;
    return true;
}

D3DEngine::Impl::CpuClipEntry* D3DEngine::Impl::findOrCreateCpuCache(const ClipInfo* clip, int w, int h) {
    if (!clip || w < 64 || h < 48) return nullptr;
    if (w != lastCacheWinW || h != lastCacheWinH) {
        cpuCache.clear();
        activeCpuEntry = nullptr;
        lastCacheWinW = w;
        lastCacheWinH = h;
    }

    for (size_t i = 0; i < cpuCache.size(); ++i) {
        if (cpuCache[i].clip == clip && cpuCache[i].winW == w && cpuCache[i].winH == h) {
            if (i + 1 < cpuCache.size()) {
                CpuClipEntry tmp = std::move(cpuCache[i]);
                cpuCache.erase(cpuCache.begin() + static_cast<ptrdiff_t>(i));
                cpuCache.push_back(std::move(tmp));
            }
            return &cpuCache.back();
        }
    }

    if (clip->keyframeCount == 0 || clip->keyframeCount > 256) return nullptr;

    int rx0 = std::clamp(static_cast<int>(std::floor(static_cast<double>(clip->roiX) * w / 1280.0)), 0, std::max(0, w - 8));
    int ry0 = std::clamp(static_cast<int>(std::floor(static_cast<double>(clip->roiY) * h / 720.0)), 0, std::max(0, h - 8));
    int rx1 = std::clamp(static_cast<int>(std::ceil(static_cast<double>(clip->roiX + clip->roiW) * w / 1280.0)), rx0 + 8, w);
    int ry1 = std::clamp(static_cast<int>(std::ceil(static_cast<double>(clip->roiY + clip->roiH) * h / 720.0)), ry0 + 8, h);
    int rw = std::min((w & ~7), ((rx1 - rx0 + 7) & ~7));
    rw = std::max(8, rw);
    if (rx0 + rw > w) rx0 = std::max(0, w - rw);
    int rh = std::min((h & ~3), ((ry1 - ry0 + 3) & ~3));
    rh = std::max(4, rh);
    if (ry0 + rh > h) ry0 = std::max(0, h - rh);

    CpuClipEntry ce;
    ce.clip = clip;
    ce.winW = w;
    ce.winH = h;
    ce.rx0 = rx0;
    ce.ry0 = ry0;
    ce.rw = rw;
    ce.rh = rh;
    ce.tw = rw / 8;
    ce.th = rh / 4;
    ce.kfs.resize(clip->keyframeCount);
    uint64_t perFrameBytes = static_cast<uint64_t>(rw) * rh * 4 + static_cast<uint64_t>(ce.tw) * ce.th * 10;
    uint64_t rawApprox = static_cast<uint64_t>(clip->keyframeCount) * perFrameBytes;
    // Enforce hard <= 48 MB CPU cache budget even on 2048px giant canvases (stream 2-slot sliding window when oversized)
    if (rawApprox > 44ULL * 1024 * 1024) {
        ce.streamingOnly = true;
        ce.approxBytes = std::min<uint64_t>(rawApprox, 2ULL * perFrameBytes);
    } else {
        ce.streamingOnly = false;
        ce.approxBytes = rawApprox;
    }

    // Evict stale LRU entries strictly accounting for incoming ce.approxBytes under 48 MB budget (max 2 clips)
    uint64_t totalBytes = 0;
    for (const auto& e : cpuCache) totalBytes += e.approxBytes;
    while (!cpuCache.empty() && (cpuCache.size() >= 2 || (totalBytes + ce.approxBytes) > 48ULL * 1024 * 1024)) {
        totalBytes -= cpuCache.front().approxBytes;
        cpuCache.pop_front();
    }

    cpuCache.push_back(std::move(ce));
    return &cpuCache.back();
}

void D3DEngine::Impl::evictIncompleteCpuEntries(const ClipInfo* keepClip) {
    for (auto it = cpuCache.begin(); it != cpuCache.end();) {
        if (!it->allCached && it->clip != keepClip) {
            it = cpuCache.erase(it);
        } else {
            ++it;
        }
    }
}

void D3DEngine::Impl::cacheRenderedKeyframeFromGpu(uint32_t kfIdx, ID3D11ShaderResourceView* rgbaSrv) {
    if (!activeCpuEntry || !activeClip || !rgbaSrv || kfIdx >= activeCpuEntry->kfs.size()) return;
    CpuKfData& ck = activeCpuEntry->kfs[kfIdx];
    if (ck.hasRgba) return;
    int rw = activeCpuEntry->rw;
    int rh = activeCpuEntry->rh;
    if (!ensureGpuRoiTarget(rw, rh)) return;

    static const float clearZero[4]{0, 0, 0, 0};
    ctx->ClearRenderTargetView(roiRtv.Get(), clearZero);
    ID3D11RenderTargetView* rtvs[] = {roiRtv.Get()};
    ctx->OMSetRenderTargets(1, rtvs, nullptr);
    ctx->OMSetBlendState(blendOpaquePreMult.Get(), nullptr, 0xFFFFFFFF);
    D3D11_VIEWPORT vp{0.0f, 0.0f, static_cast<float>(rw), static_cast<float>(rh), 0.0f, 1.0f};
    ctx->RSSetViewports(1, &vp);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->IASetInputLayout(nullptr);

    CbCompositeData cbc{};
    cbc.t = 0.0f;
    cbc.opacity = 1.0f;
    cbc.flowFlags = kFlowStaticPair;
    cbc.morphT = 1.0f;
    cbc.roiInCanvas[0] = (static_cast<float>(activeClip->roiX) * activeCpuEntry->winW / 1280.0f - activeCpuEntry->rx0) / static_cast<float>(rw);
    cbc.roiInCanvas[1] = (static_cast<float>(activeClip->roiY) * activeCpuEntry->winH / 720.0f - activeCpuEntry->ry0) / static_cast<float>(rh);
    cbc.roiInCanvas[2] = (static_cast<float>(activeClip->roiW) * activeCpuEntry->winW / 1280.0f) / static_cast<float>(rw);
    cbc.roiInCanvas[3] = (static_cast<float>(activeClip->roiH) * activeCpuEntry->winH / 720.0f) / static_cast<float>(rh);
    cbc.invFrameDim[0] = 1.0f / static_cast<float>(std::max<uint16_t>(1, activeClip->rgbW));
    cbc.invFrameDim[1] = 1.0f / static_cast<float>(std::max<uint16_t>(1, activeClip->rgbH));
    cbc.morphActive = 0.0f;
    cbc.sharpStrength = 0.24f;
    ctx->UpdateSubresource(cbComp.Get(), 0, nullptr, &cbc, 0, 0);

    ID3D11ShaderResourceView* psSrvs[] = {rgbaSrv, rgbaSrv, nullptr, nullptr, nullptr};
    ID3D11SamplerState* samps[] = {sampLinear.Get(), sampPoint.Get()};
    ID3D11Buffer* cbs[] = {cbComp.Get()};
    ctx->VSSetShader(vsQuad.Get(), nullptr, 0);
    ctx->PSSetShader(psComposite.Get(), nullptr, 0);
    ctx->PSSetConstantBuffers(0, 1, cbs);
    ctx->PSSetSamplers(0, 2, samps);
    ctx->PSSetShaderResources(0, 5, psSrvs);
    ctx->Draw(3, 0);

    ID3D11ShaderResourceView* nullPs[5]{};
    ID3D11RenderTargetView* nullRtv[1]{};
    ctx->PSSetShaderResources(0, 5, nullPs);
    ctx->OMSetRenderTargets(1, nullRtv, nullptr);

    ctx->CopyResource(roiStageTex.Get(), roiRtTex.Get());
    D3D11_MAPPED_SUBRESOURCE mr{};
    if (SUCCEEDED(ctx->Map(roiStageTex.Get(), 0, D3D11_MAP_READ, 0, &mr)) && mr.pData) {
        ck.bgra.resize(static_cast<size_t>(rw) * rh);
        const uint8_t* src = static_cast<const uint8_t*>(mr.pData);
        for (int y = 0; y < rh; ++y) {
            memcpy(ck.bgra.data() + y * rw, src + y * mr.RowPitch, static_cast<size_t>(rw) * 4);
        }
        ctx->Unmap(roiStageTex.Get(), 0);
        ck.hasRgba = true;
    }
}

inline int tileBlockSadSampled(
    const uint32_t* p0, const uint32_t* p1, int rw, int rh, int bx, int by,
    int off0x, int off0y, int off1x, int off1y) {
    int sad = 0;
    for (int dy = 0; dy < 4; ++dy) {
        int y0 = std::clamp(by + dy + off0y, 0, rh - 1);
        int y1 = std::clamp(by + dy + off1y, 0, rh - 1);
        const uint32_t* r0 = p0 + y0 * rw;
        const uint32_t* r1 = p1 + y1 * rw;
        for (int dx = 0; dx < 8; dx += 2) {
            uint32_t c0 = r0[std::clamp(bx + dx + off0x, 0, rw - 1)];
            uint32_t c1 = r1[std::clamp(bx + dx + off1x, 0, rw - 1)];
            sad += std::abs(static_cast<int>(c0 & 0xFF) - static_cast<int>(c1 & 0xFF));
            sad += std::abs(static_cast<int>((c0 >> 8) & 0xFF) - static_cast<int>((c1 >> 8) & 0xFF));
            sad += std::abs(static_cast<int>((c0 >> 16) & 0xFF) - static_cast<int>((c1 >> 16) & 0xFF));
            sad += std::abs(static_cast<int>((c0 >> 24) & 0xFF) - static_cast<int>((c1 >> 24) & 0xFF));
        }
    }
    return sad;
}

void D3DEngine::Impl::cacheTileFlowAndDirtyFromGpu(uint32_t k0, uint32_t k1, bool isStatic) {
    if (!activeCpuEntry || !activeClip || k0 >= activeCpuEntry->kfs.size() || k1 >= activeCpuEntry->kfs.size()) return;
    CpuKfData& ck0 = activeCpuEntry->kfs[k0];
    const CpuKfData& ck1 = activeCpuEntry->kfs[k1];
    if (ck0.hasFlow || !ck0.hasRgba || !ck1.hasRgba) return;

    int rw = activeCpuEntry->rw, rh = activeCpuEntry->rh;
    int tw = activeCpuEntry->tw, th = activeCpuEntry->th;
    ck0.tileFlow.assign(static_cast<size_t>(tw) * th * 4, 0);

    const PakKeyframeDisk* m0 = pak->keyframe(activeClip->firstKeyframeIdx + k0);
    // Do not globally crush motion flow with 0.15f damp on kFlowSceneCutFuse; per-tile photometric SAD handles real mismatches locally.
    float damp = isStatic ? 0.0f : 1.0f;
    bool hasRigid = (m0 && (m0->flowFlags & kFlowHasRigidBox));
    float rxA = hasRigid ? static_cast<float>(m0->rigidX) / 255.0f : 0.0f;
    float ryA = hasRigid ? static_cast<float>(m0->rigidY) / 255.0f : 0.0f;
    float rxB = hasRigid ? (rxA + static_cast<float>(m0->rigidW) / 255.0f) : 0.0f;
    float ryB = hasRigid ? (ryA + static_cast<float>(m0->rigidH) / 255.0f) : 0.0f;
    const uint32_t* p0 = ck0.bgra.data();
    const uint32_t* p1 = ck1.bgra.data();
    const size_t tileCount = static_cast<size_t>(tw) * th;
    std::vector<uint8_t> tileSplat(tileCount, 0);

    if (!isStatic && flowBuf.w > 0 && flowBuf.h > 0 && flowBuf.flowTex[flowBuf.currSlot]) {
        if (!flowStageTex || flowStageW != flowBuf.w || flowStageH != flowBuf.h) {
            D3D11_TEXTURE2D_DESC td{};
            td.Width = flowBuf.w;
            td.Height = flowBuf.h;
            td.MipLevels = 1;
            td.ArraySize = 1;
            td.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
            td.SampleDesc.Count = 1;
            td.Usage = D3D11_USAGE_STAGING;
            td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            if (SUCCEEDED(device->CreateTexture2D(&td, nullptr, flowStageTex.ReleaseAndGetAddressOf()))) {
                flowStageW = flowBuf.w;
                flowStageH = flowBuf.h;
            }
        }
        if (flowStageTex) {
            ctx->CopyResource(flowStageTex.Get(), flowBuf.flowTex[flowBuf.currSlot].Get());
            D3D11_MAPPED_SUBRESOURCE mr{};
            if (SUCCEEDED(ctx->Map(flowStageTex.Get(), 0, D3D11_MAP_READ, 0, &mr)) && mr.pData) {
                const uint8_t* fBase = static_cast<const uint8_t*>(mr.pData);
                float roiU0 = (static_cast<float>(activeClip->roiX) * activeCpuEntry->winW / 1280.0f - activeCpuEntry->rx0) / static_cast<float>(rw);
                float roiV0 = (static_cast<float>(activeClip->roiY) * activeCpuEntry->winH / 720.0f - activeCpuEntry->ry0) / static_cast<float>(rh);
                float roiUW = std::max(1e-4f, (static_cast<float>(activeClip->roiW) * activeCpuEntry->winW / 1280.0f) / static_cast<float>(rw));
                float roiVH = std::max(1e-4f, (static_cast<float>(activeClip->roiH) * activeCpuEntry->winH / 720.0f) / static_cast<float>(rh));

                struct FlowPair {
                    float f01x = 0.0f;
                    float f01y = 0.0f;
                    float f10x = 0.0f;
                    float f10y = 0.0f;
                };
                auto sampleFlowAt = [&](float uNorm, float vNorm) -> FlowPair {
                    float uc = std::clamp(uNorm, 0.0f, 1.0f);
                    float vc = std::clamp(vNorm, 0.0f, 1.0f);
                    uint32_t sx = std::clamp(static_cast<uint32_t>(uc * static_cast<float>(flowBuf.w)), 0u, flowBuf.w - 1u);
                    uint32_t sy = std::clamp(static_cast<uint32_t>(vc * static_cast<float>(flowBuf.h)), 0u, flowBuf.h - 1u);
                    const uint16_t* q = reinterpret_cast<const uint16_t*>(fBase + sy * mr.RowPitch) + sx * 4;
                    return {
                        halfToFloat(q[0]) * rw * roiUW,
                        halfToFloat(q[1]) * rh * roiVH,
                        halfToFloat(q[2]) * rw * roiUW,
                        halfToFloat(q[3]) * rh * roiVH,
                    };
                };

                std::vector<float> rawU(tileCount, 0.0f);
                std::vector<float> rawV(tileCount, 0.0f);
                std::vector<uint8_t> tileFg0(tileCount, 0);
                std::vector<uint8_t> tileFg1(tileCount, 0);
                std::vector<uint8_t> tileFg(tileCount, 0);
                std::vector<uint8_t> tileSadStrong(tileCount, 0);
                std::vector<float> tileSadRatio(tileCount, 1.0f);
                std::vector<uint8_t> tileKeepFlow(tileCount, 0);
                std::vector<float> tileGrad(tileCount, 0.0f);
                std::vector<int> tileSad0(tileCount, 0);
                std::vector<uint32_t> tileAvgRgb(tileCount, 0);
                std::vector<float> cand01U(tileCount, 0.0f), cand01V(tileCount, 0.0f);
                std::vector<float> cand10U(tileCount, 0.0f), cand10V(tileCount, 0.0f);
                std::vector<float> cand01R(tileCount, 1.0f), cand10R(tileCount, 1.0f);
                std::vector<uint8_t> candValidMask(tileCount, 0);

                for (int ty = 0; ty < th; ++ty) {
                    float vRoi = ((static_cast<float>(ty * 4 + 2) + 0.5f) / static_cast<float>(rh) - roiV0) / roiVH;
                    float vClamped = std::clamp(vRoi, 0.0f, 1.0f);
                    for (int tx = 0; tx < tw; ++tx) {
                        uint8_t maxA0 = 0, maxA1 = 0;
                        int gradSum = 0;
                        int rgbCnt = 0, sumR = 0, sumG = 0, sumB = 0;
                        for (int dy = 0; dy < 4; ++dy) {
                            int y = ty * 4 + dy;
                            if (y >= rh) continue;
                            const uint32_t* r0 = p0 + y * rw + tx * 8;
                            const uint32_t* r1 = p1 + y * rw + tx * 8;
                            for (int dx = 0; dx < 8; ++dx) {
                                int x = tx * 8 + dx;
                                if (x >= rw) continue;
                                uint32_t c0p = r0[dx];
                                uint8_t a0 = static_cast<uint8_t>((c0p >> 24) & 0xFFu);
                                uint8_t a1 = static_cast<uint8_t>((r1[dx] >> 24) & 0xFFu);
                                if (a0 > maxA0) maxA0 = a0;
                                if (a1 > maxA1) maxA1 = a1;
                                uint32_t refP = (a0 > 12) ? c0p : r1[dx];
                                if ((refP >> 24) > 12) {
                                    sumB += static_cast<int>(refP & 0xFFu);
                                    sumG += static_cast<int>((refP >> 8) & 0xFFu);
                                    sumR += static_cast<int>((refP >> 16) & 0xFFu);
                                    ++rgbCnt;
                                }
                                if (dx > 0) {
                                    uint32_t cL = r0[dx - 1];
                                    gradSum += std::abs(static_cast<int>(c0p & 0xFFu) - static_cast<int>(cL & 0xFFu))
                                             + std::abs(static_cast<int>((c0p >> 8) & 0xFFu) - static_cast<int>((cL >> 8) & 0xFFu))
                                             + std::abs(static_cast<int>((c0p >> 16) & 0xFFu) - static_cast<int>((cL >> 16) & 0xFFu));
                                }
                            }
                        }

                        size_t tidx = static_cast<size_t>(ty) * tw + tx;
                        tileGrad[tidx] = static_cast<float>(gradSum) / 24.0f;
                        if (rgbCnt > 0) {
                            tileAvgRgb[tidx] = (static_cast<uint32_t>(sumB / rgbCnt))
                                             | (static_cast<uint32_t>(sumG / rgbCnt) << 8)
                                             | (static_cast<uint32_t>(sumR / rgbCnt) << 16);
                        }
                        const bool fg0 = (maxA0 > 6);
                        const bool fg1 = (maxA1 > 6);
                        tileFg0[tidx] = fg0 ? 1 : 0;
                        tileFg1[tidx] = fg1 ? 1 : 0;
                        tileFg[tidx] = (fg0 || fg1) ? 1 : 0;
                        if (!tileFg[tidx]) continue;

                        float uRoi = ((static_cast<float>(tx * 8 + 4) + 0.5f) / static_cast<float>(rw) - roiU0) / roiUW;
                        float uClamped = std::clamp(uRoi, 0.0f, 1.0f);
                        float localDamp = damp;
                        if (hasRigid && uClamped >= rxA && uClamped <= rxB && vClamped >= ryA && vClamped <= ryB) localDamp *= 0.18f;

                        FlowPair cur = sampleFlowAt(uClamped, vClamped);
                        const float mag01 = std::hypot(cur.f01x, cur.f01y);
                        const float mag10 = std::hypot(cur.f10x, cur.f10y);
                        const bool has01 = fg0 && (mag01 >= 0.5f);
                        const bool has10 = fg1 && (mag10 >= 0.5f);

                        int sad0 = tileBlockSadSampled(p0, p1, rw, rh, tx * 8, ty * 4, 0, 0, 0, 0);
                        tileSad0[tidx] = sad0;
                        float fbErr = 0.0f;
                        float vxRaw = 0.0f, vyRaw = 0.0f;
                        float bestSadRatio = 1.0f;
                        bool usedFbFallback = false;
                        if (has01 || has10) {
                            float fb01 = 1e9f, v01x = 0.0f, v01y = 0.0f;
                            bool cons01 = false;
                            if (has01) {
                                FlowPair dst01 = sampleFlowAt(uClamped + cur.f01x / (rw * roiUW), vClamped + cur.f01y / (rh * roiVH));
                                fb01 = std::hypot(cur.f01x + dst01.f10x, cur.f01y + dst01.f10y);
                                float fbTol01 = std::max(2.2f, 0.28f * mag01);
                                cons01 = (fb01 < fbTol01);
                                if (cons01) {
                                    v01x = 0.5f * (cur.f01x - dst01.f10x);
                                    v01y = 0.5f * (cur.f01y - dst01.f10y);
                                } else {
                                    v01x = cur.f01x;
                                    v01y = cur.f01y;
                                }
                            }
                            float fb10 = 1e9f, v10x = 0.0f, v10y = 0.0f;
                            bool cons10 = false;
                            if (has10) {
                                FlowPair dst10 = sampleFlowAt(uClamped + cur.f10x / (rw * roiUW), vClamped + cur.f10y / (rh * roiVH));
                                fb10 = std::hypot(cur.f10x + dst10.f01x, cur.f10y + dst10.f01y);
                                float fbTol10 = std::max(2.2f, 0.28f * mag10);
                                cons10 = (fb10 < fbTol10);
                                if (cons10) {
                                    v10x = 0.5f * (dst10.f01x - cur.f10x);
                                    v10y = 0.5f * (dst10.f01y - cur.f10y);
                                } else {
                                    v10x = -cur.f10x;
                                    v10y = -cur.f10y;
                                }
                            }

                            auto evalCand = [&](float cx, float cy, bool cons, float fb, int modeHint) -> float {
                                int icx = static_cast<int>(std::llround(cx * localDamp));
                                int icy = static_cast<int>(std::llround(cy * localDamp));
                                if (std::abs(icx) < 1 && std::abs(icy) < 1) return 2.0f;
                                if (sad0 <= 96) return cons ? 0.80f : 2.0f;
                                int s = 0;
                                if (modeHint == 1) {
                                    if (fg0 && fg1 && sad0 > 260) {
                                        int ex = std::clamp(tx * 8 + icx, 0, std::max(0, rw - 8));
                                        int ey = std::clamp(ty * 4 + icy, 0, std::max(0, rh - 4));
                                        int sadEnd = tileBlockSadSampled(p0, p1, rw, rh, ex, ey, 0, 0, 0, 0);
                                        if (sadEnd <= 220 && sadEnd * 4 < sad0) return 2.0f;
                                    }
                                    s = tileBlockSadSampled(p0, p1, rw, rh, tx * 8, ty * 4, 0, 0, icx, icy);
                                } else if (modeHint == 2) {
                                    if (fg0 && fg1 && sad0 > 260) {
                                        int ex = std::clamp(tx * 8 - icx, 0, std::max(0, rw - 8));
                                        int ey = std::clamp(ty * 4 - icy, 0, std::max(0, rh - 4));
                                        int sadEnd = tileBlockSadSampled(p0, p1, rw, rh, ex, ey, 0, 0, 0, 0);
                                        if (sadEnd <= 220 && sadEnd * 4 < sad0) return 2.0f;
                                    }
                                    s = tileBlockSadSampled(p0, p1, rw, rh, tx * 8, ty * 4, -icx, -icy, 0, 0);
                                } else {
                                    s = tileBlockSadSampled(p0, p1, rw, rh, tx * 8, ty * 4,
                                                            -(icx / 2), -(icy / 2), (icx - icx / 2), (icy - icy / 2));
                                }
                                float r = static_cast<float>(s) / static_cast<float>(sad0);
                                if (!cons && sad0 <= 128) return 2.0f;
                                if (!cons && fg0 && fg1 && (sad0 <= 192 || r >= 0.68f)) return 2.0f;
                                // Prefer consistent FB pairs; strong disocclusion edges still compete cleanly
                                return r + (cons ? 0.0f : 0.12f);
                            };

                            struct Cand { float x, y, fb, score, rawRatio; bool cons; };
                            Cand best{0.0f, 0.0f, 0.0f, 2.0f, 1.0f, false};
                            auto tryCand = [&](float cx, float cy, float fb, bool cons, int modeHint) {
                                int icx = static_cast<int>(std::llround(cx * localDamp));
                                int icy = static_cast<int>(std::llround(cy * localDamp));
                                if (std::abs(icx) < 1 && std::abs(icy) < 1) return;
                                float sc = evalCand(cx, cy, cons, fb, modeHint);
                                float rr = cons ? sc : (sc - 0.12f);
                                if (sc < best.score) {
                                    best = {cx, cy, fb, sc, rr, cons};
                                }
                            };

                            if (fg0 && !fg1) {
                                if (has01) tryCand(v01x, v01y, fb01, cons01, 1);
                                if (has10 && cons10) tryCand(v10x, v10y, fb10, true, 1);
                            } else if (!fg0 && fg1) {
                                if (has10) tryCand(v10x, v10y, fb10, cons10, 2);
                                if (has01 && cons01) tryCand(v01x, v01y, fb01, true, 2);
                            } else {
                                if (has01 && has10 && fb01 < 1.8f && fb10 < 1.8f && std::hypot(v01x - v10x, v01y - v10y) < 1.8f) {
                                    tryCand(0.5f * (v01x + v10x), 0.5f * (v01y + v10y), 0.5f * (fb01 + fb10), true, 0);
                                }
                                if (has01) {
                                    float sc01 = evalCand(v01x, v01y, cons01, fb01, 1);
                                    float sc01m = evalCand(v01x, v01y, cons01, fb01, 0);
                                    if (sc01m < sc01) sc01 = sc01m;
                                    float rr01 = cons01 ? sc01 : (sc01 - 0.12f);
                                    if (sc01 < 1.5f) {
                                        cand01U[tidx] = v01x * localDamp;
                                        cand01V[tidx] = v01y * localDamp;
                                        cand01R[tidx] = rr01;
                                        candValidMask[tidx] |= 1u;
                                    }
                                    if (sc01 < best.score) best = {v01x, v01y, fb01, sc01, rr01, cons01};
                                }
                                if (has10) {
                                    float sc10 = evalCand(v10x, v10y, cons10, fb10, 2);
                                    float sc10m = evalCand(v10x, v10y, cons10, fb10, 0);
                                    if (sc10m < sc10) sc10 = sc10m;
                                    float rr10 = cons10 ? sc10 : (sc10 - 0.12f);
                                    if (sc10 < 1.5f) {
                                        cand10U[tidx] = v10x * localDamp;
                                        cand10V[tidx] = v10y * localDamp;
                                        cand10R[tidx] = rr10;
                                        candValidMask[tidx] |= 2u;
                                    }
                                    if (sc10 < best.score) best = {v10x, v10y, fb10, sc10, rr10, cons10};
                                }
                            }

                            if (best.score < 1.5f) {
                                vxRaw = best.x;
                                vyRaw = best.y;
                                fbErr = best.fb;
                                bestSadRatio = best.rawRatio;
                                usedFbFallback = !best.cons;
                                if (sad0 > 96 && best.rawRatio < 0.65f) {
                                    tileSadStrong[tidx] = 1;
                                }
                                if (sad0 > 96) {
                                    tileSadRatio[tidx] = best.rawRatio;
                                }
                            }
                        }

                        float vx = vxRaw * localDamp;
                        float vy = vyRaw * localDamp;
                        if (usedFbFallback) {
                            // Disocclusion/occlusion boundary: rely on photometric SAD gate rather than broken fbErr
                            if (bestSadRatio > 0.45f) {
                                float sadAtten = std::clamp((0.80f - bestSadRatio) / 0.35f, 0.0f, 1.0f);
                                vx *= sadAtten;
                                vy *= sadAtten;
                            }
                        } else {
                            float vMag = std::hypot(vxRaw, vyRaw);
                            float fbTol = std::max(2.2f, 0.28f * vMag);
                            float fbSpan = std::max(2.8f, 0.35f * vMag);
                            if (fbErr > fbTol && bestSadRatio > 0.55f) {
                                float fbDamp = std::clamp(1.0f - (fbErr - fbTol) / fbSpan, 0.0f, 1.0f);
                                vx *= fbDamp;
                                vy *= fbDamp;
                            }
                            if (bestSadRatio > 0.75f) {
                                float sadAtten = std::clamp((1.05f - bestSadRatio) / 0.30f, 0.0f, 1.0f);
                                vx *= sadAtten;
                                vy *= sadAtten;
                            }
                        }
                        rawU[tidx] = vx;
                        rawV[tidx] = vy;
                    }
                }
                ctx->Unmap(flowStageTex.Get(), 0);

                // 3-pass 5x5 ICM spatial tie-breaker between cand01 vs cand10 on tiles where both had plausible SAD
                for (int icm = 0; icm < 3; ++icm) {
                    std::vector<float> nextRawU = rawU, nextRawV = rawV;
                    for (int ty = 0; ty < th; ++ty) {
                        for (int tx = 0; tx < tw; ++tx) {
                            size_t cidx = static_cast<size_t>(ty) * tw + tx;
                            if (!tileFg[cidx] || candValidMask[cidx] != 3u) continue;
                            float uA = cand01U[cidx], vA = cand01V[cidx];
                            float uB = cand10U[cidx], vB = cand10V[cidx];
                            if (std::hypot(uA - uB, vA - vB) < 3.0f) continue;
                            float penA = cand01R[cidx] * 8.0f, penB = cand10R[cidx] * 8.0f;
                            for (int dy = -2; dy <= 2; ++dy) {
                                int ny = ty + dy;
                                if (ny < 0 || ny >= th) continue;
                                for (int dx = -2; dx <= 2; ++dx) {
                                    int nx = tx + dx;
                                    if (nx < 0 || nx >= tw || (dx == 0 && dy == 0)) continue;
                                    size_t nidx = static_cast<size_t>(ny) * tw + nx;
                                    if (!tileFg[nidx]) continue;
                                    float distW = (std::abs(dx) <= 1 && std::abs(dy) <= 1) ? 1.0f : 0.45f;
                                    float nw = distW * (0.6f + std::clamp(tileGrad[nidx] / 12.0f, 0.0f, 1.4f));
                                    penA += nw * std::min(12.0f, std::hypot(uA - rawU[nidx], vA - rawV[nidx]) * 0.45f);
                                    penB += nw * std::min(12.0f, std::hypot(uB - rawU[nidx], vB - rawV[nidx]) * 0.45f);
                                }
                            }
                            if (penA <= penB) {
                                nextRawU[cidx] = uA; nextRawV[cidx] = vA;
                                tileSadRatio[cidx] = cand01R[cidx];
                                tileSadStrong[cidx] = (tileSad0[cidx] > 96 && cand01R[cidx] < 0.65f) ? 1 : 0;
                            } else {
                                nextRawU[cidx] = uB; nextRawV[cidx] = vB;
                                tileSadRatio[cidx] = cand10R[cidx];
                                tileSadStrong[cidx] = (tileSad0[cidx] > 96 && cand10R[cidx] < 0.65f) ? 1 : 0;
                            }
                        }
                    }
                    rawU.swap(nextRawU);
                    rawV.swap(nextRawV);
                }

                // Foreground-aware 3x3 spatial outlier filter + contour smoothness pass
                std::vector<float> passU(tileCount, 0.0f);
                std::vector<float> passV(tileCount, 0.0f);
                for (int ty = 0; ty < th; ++ty) {
                    for (int tx = 0; tx < tw; ++tx) {
                        size_t cidx = static_cast<size_t>(ty) * tw + tx;
                        if (!tileFg[cidx]) continue;

                        float cvx = rawU[cidx], cvy = rawV[cidx];
                        float cmag = std::hypot(cvx, cvy);
                        float diffTol = std::max(2.0f, 0.40f * cmag);
                        float sumX = cvx * 2.0f, sumY = cvy * 2.0f, wSum = 2.0f;
                        int fgNbrCount = 0;
                        int fgSameCount = 0;
                        for (int dy = -1; dy <= 1; ++dy) {
                            int ny = ty + dy;
                            if (ny < 0 || ny >= th) continue;
                            for (int dx = -1; dx <= 1; ++dx) {
                                int nx = tx + dx;
                                if (nx < 0 || nx >= tw || (dx == 0 && dy == 0)) continue;
                                size_t nidx = static_cast<size_t>(ny) * tw + nx;
                                if (!tileFg[nidx]) continue;
                                ++fgNbrCount;
                                float nvx = rawU[nidx], nvy = rawV[nidx];
                                float diff = std::hypot(cvx - nvx, cvy - nvy);
                                float w = std::exp(-diff * 0.40f);
                                sumX += nvx * w;
                                sumY += nvy * w;
                                wSum += w;
                                if (diff < diffTol) ++fgSameCount;
                            }
                        }

                        bool keepFlow = false;
                        if (fgNbrCount >= 5) keepFlow = (fgSameCount >= 2);
                        else if (fgNbrCount >= 3) keepFlow = (fgSameCount >= 2);
                        else if (fgNbrCount == 2) keepFlow = (fgSameCount >= 1 || tileSadStrong[cidx] || cmag < 3.0f);
                        else if (fgNbrCount == 1) keepFlow = (fgSameCount == 1 || tileSadStrong[cidx] || cmag < 3.0f);
                        else if (fgNbrCount == 0) keepFlow = (tileSadStrong[cidx] || tileSadRatio[cidx] < 0.85f || cmag < 3.0f);

                        if (keepFlow) {
                            tileKeepFlow[cidx] = 1;
                            passU[cidx] = sumX / wSum;
                            passV[cidx] = sumY / wSum;
                        } else if (fgNbrCount >= 2) {
                            // Consensus neighbor healing: replace noisy flat/border outlier with majority consistent neighbor vector instead of zeroing to double-exposure
                            float bestX = 0.0f, bestY = 0.0f;
                            int bestSup = 0;
                            float nbrX[8]{}, nbrY[8]{};
                            int nCnt = 0;
                            for (int dy = -1; dy <= 1; ++dy) {
                                int ny = ty + dy;
                                if (ny < 0 || ny >= th) continue;
                                for (int dx = -1; dx <= 1; ++dx) {
                                    int nx = tx + dx;
                                    if (nx < 0 || nx >= tw || (dx == 0 && dy == 0)) continue;
                                    size_t nidx = static_cast<size_t>(ny) * tw + nx;
                                    if (!tileFg[nidx]) continue;
                                    nbrX[nCnt] = rawU[nidx];
                                    nbrY[nCnt] = rawV[nidx];
                                    ++nCnt;
                                }
                            }
                            for (int a = 0; a < nCnt; ++a) {
                                float amag = std::hypot(nbrX[a], nbrY[a]);
                                float atol = std::max(2.5f, 0.35f * amag);
                                int sup = 0;
                                float ax = 0.0f, ay = 0.0f;
                                for (int b = 0; b < nCnt; ++b) {
                                    if (std::hypot(nbrX[a] - nbrX[b], nbrY[a] - nbrY[b]) < atol) {
                                        ++sup;
                                        ax += nbrX[b];
                                        ay += nbrY[b];
                                    }
                                }
                                if (sup > bestSup) {
                                    bestSup = sup;
                                    bestX = ax / static_cast<float>(sup);
                                    bestY = ay / static_cast<float>(sup);
                                }
                            }
                            if (bestSup >= 2 && std::hypot(bestX, bestY) >= 1.0f) {
                                int ibx = static_cast<int>(std::llround(bestX));
                                int iby = static_cast<int>(std::llround(bestY));
                                int sad0H = tileBlockSadSampled(p0, p1, rw, rh, tx * 8, ty * 4, 0, 0, 0, 0);
                                bool hFg0 = (tileFg0[cidx] != 0);
                                bool hFg1 = (tileFg1[cidx] != 0);
                                int sadH = (hFg0 && !hFg1)
                                    ? tileBlockSadSampled(p0, p1, rw, rh, tx * 8, ty * 4, 0, 0, ibx, iby)
                                    : ((!hFg0 && hFg1)
                                        ? tileBlockSadSampled(p0, p1, rw, rh, tx * 8, ty * 4, -ibx, -iby, 0, 0)
                                        : tileBlockSadSampled(p0, p1, rw, rh, tx * 8, ty * 4, -(ibx / 2), -(iby / 2), (ibx - ibx / 2), (iby - iby / 2)));
                                if (sad0H <= 128 || sadH <= sad0H) {
                                    tileKeepFlow[cidx] = 1;
                                    passU[cidx] = bestX;
                                    passV[cidx] = bestY;
                                } else {
                                    tileKeepFlow[cidx] = 0;
                                    passU[cidx] = 0.0f;
                                    passV[cidx] = 0.0f;
                                }
                            } else {
                                tileKeepFlow[cidx] = 0;
                                passU[cidx] = 0.0f;
                                passV[cidx] = 0.0f;
                            }
                        } else {
                            tileKeepFlow[cidx] = 0;
                            passU[cidx] = 0.0f;
                            passV[cidx] = 0.0f;
                        }
                    }
                }

                // Second stage: thin-detail motion recovery + 6-iteration texture/color-guided bilateral propagation
                // 1) Thin features (ahoge/lace tips) lost in coarse lvl 3 inherit best photometric-verified nearby textured motion
                for (int ty = 0; ty < th; ++ty) {
                    for (int tx = 0; tx < tw; ++tx) {
                        size_t cidx = static_cast<size_t>(ty) * tw + tx;
                        if (!tileFg[cidx]) continue;
                        float cmag = std::hypot(passU[cidx], passV[cidx]);
                        int cs0 = tileSad0[cidx];
                        bool weakExisting = (!tileSadStrong[cidx] && tileSadRatio[cidx] >= 0.72f);
                        if ((cmag >= 4.0f && !weakExisting) || cs0 <= 48) continue;

                        bool hFg0 = (tileFg0[cidx] != 0);
                        bool hFg1 = (tileFg1[cidx] != 0);
                        int bestS = cs0;
                        float bestU = passU[cidx], bestV = passV[cidx];
                        for (int dy = -3; dy <= 3; ++dy) {
                            int ny = ty + dy;
                            if (ny < 0 || ny >= th) continue;
                            for (int dx = -3; dx <= 3; ++dx) {
                                int nx = tx + dx;
                                if (nx < 0 || nx >= tw || (dx == 0 && dy == 0)) continue;
                                size_t nidx = static_cast<size_t>(ny) * tw + nx;
                                if (!tileFg[nidx] || !tileKeepFlow[nidx]) continue;
                                float nu = passU[nidx], nv = passV[nidx];
                                if (std::hypot(nu, nv) < 4.0f) continue;
                                int inx = static_cast<int>(std::llround(nu));
                                int iny = static_cast<int>(std::llround(nv));
                                int s = tileBlockSadSampled(p0, p1, rw, rh, tx * 8, ty * 4, -(inx / 2), -(iny / 2), (inx - inx / 2), (iny - iny / 2));
                                if (hFg0) s = std::min(s, tileBlockSadSampled(p0, p1, rw, rh, tx * 8, ty * 4, 0, 0, inx, iny));
                                if (hFg1) s = std::min(s, tileBlockSadSampled(p0, p1, rw, rh, tx * 8, ty * 4, -inx, -iny, 0, 0));
                                if (s * 100 < bestS * 72) {
                                    bestS = s;
                                    bestU = nu;
                                    bestV = nv;
                                }
                            }
                        }
                        if (bestS < cs0) {
                            passU[cidx] = bestU;
                            passV[cidx] = bestV;
                            tileKeepFlow[cidx] = 1;
                            tileSadRatio[cidx] = static_cast<float>(bestS) / static_cast<float>(std::max(1, cs0));
                            if (bestS * 100 < cs0 * 65) tileSadStrong[cidx] = 1;
                        }
                    }
                }

                // 2) Texture-confidence & color-similarity bilateral relaxation (6 passes) so flat solid interiors follow textured rims cleanly
                std::vector<float> smoothU = passU;
                std::vector<float> smoothV = passV;
                std::vector<float> nextU(tileCount, 0.0f);
                std::vector<float> nextV(tileCount, 0.0f);
                int minFgTx = tw, minFgTy = th, maxFgTx = -1, maxFgTy = -1;
                for (int ty = 0; ty < th; ++ty) {
                    for (int tx = 0; tx < tw; ++tx) {
                        size_t cidx = static_cast<size_t>(ty) * tw + tx;
                        if (!tileFg[cidx]) continue;
                        minFgTx = std::min(minFgTx, tx);
                        minFgTy = std::min(minFgTy, ty);
                        maxFgTx = std::max(maxFgTx, tx);
                        maxFgTy = std::max(maxFgTy, ty);
                    }
                }
                for (int iter = 0; iter < 6; ++iter) {
                    for (int ty = 0; ty < th; ++ty) {
                        for (int tx = 0; tx < tw; ++tx) {
                            size_t cidx = static_cast<size_t>(ty) * tw + tx;
                            if (!tileFg[cidx]) continue;
                            float cu = smoothU[cidx], cv = smoothV[cidx];
                            // Self-weight scales with texture gradient & SAD confidence; flat interiors yield easily to high-confidence neighbors
                            float selfConf = (tileKeepFlow[cidx] ? (0.35f + std::clamp(tileGrad[cidx] / 12.0f, 0.0f, 1.5f)) : 0.0f)
                                           * (tileSadStrong[cidx] ? 1.4f : 0.8f);
                            float sX = cu * selfConf, sY = cv * selfConf, wN = selfConf;
                            uint32_t cCol = tileAvgRgb[cidx];
                            int cR = (cCol >> 16) & 0xFF, cG = (cCol >> 8) & 0xFF, cB = cCol & 0xFF;
                            for (int dy = -1; dy <= 1; ++dy) {
                                int ny = ty + dy;
                                if (ny < 0 || ny >= th) continue;
                                for (int dx = -1; dx <= 1; ++dx) {
                                    int nx = tx + dx;
                                    if (nx < 0 || nx >= tw || (dx == 0 && dy == 0)) continue;
                                    size_t nidx = static_cast<size_t>(ny) * tw + nx;
                                    if (!tileFg[nidx] || !tileKeepFlow[nidx]) continue;
                                    float nu = smoothU[nidx], nv = smoothV[nidx];
                                    uint32_t nCol = tileAvgRgb[nidx];
                                    int colD = std::abs(cR - static_cast<int>((nCol >> 16) & 0xFF))
                                             + std::abs(cG - static_cast<int>((nCol >> 8) & 0xFF))
                                             + std::abs(cB - static_cast<int>(nCol & 0xFF));
                                    float nConf = 0.45f + std::clamp(tileGrad[nidx] / 12.0f, 0.0f, 1.5f);
                                    float wSpat = (dx == 0 || dy == 0) ? 1.0f : 0.65f;
                                    float wCol = std::exp(-static_cast<float>(colD) / 48.0f);
                                    float w = wSpat * wCol * nConf;
                                    // Avoid pulling opposite-side static/moving layer across extreme flow contrast when center already has strong SAD
                                    if (tileSadStrong[cidx] && std::hypot(cu - nu, cv - nv) > 12.0f) w *= 0.15f;
                                    sX += nu * w;
                                    sY += nv * w;
                                    wN += w;
                                }
                            }
                            if (wN > 0.01f) {
                                nextU[cidx] = sX / wN;
                                nextV[cidx] = sY / wN;
                            } else {
                                nextU[cidx] = cu;
                                nextV[cidx] = cv;
                            }
                        }
                    }
                    smoothU.swap(nextU);
                    smoothV.swap(nextV);
                }
                for (int ty = 0; ty < th; ++ty) {
                    for (int tx = 0; tx < tw; ++tx) {
                        size_t cidx = static_cast<size_t>(ty) * tw + tx;
                        if (!tileFg[cidx]) continue;
                        float outX = smoothU[cidx];
                        float outY = smoothV[cidx];
                        int16_t qvX = static_cast<int16_t>(std::clamp(std::llround(outX * 256.0f), -12000LL, 12000LL));
                        int16_t qvY = static_cast<int16_t>(std::clamp(std::llround(outY * 256.0f), -12000LL, 12000LL));
                        size_t idx = cidx * 4;
                        ck0.tileFlow[idx + 0] = qvX;
                        ck0.tileFlow[idx + 1] = qvY;
                        ck0.tileFlow[idx + 2] = qvX;
                        ck0.tileFlow[idx + 3] = qvY;
                    }
                }

                // Fractional Eulerian trajectory midpoint splat into empty transition slots (!tileFg) clamped to foreground bbox
                if (maxFgTx >= minFgTx && maxFgTy >= minFgTy) {
                    std::vector<float> splatU(tileCount, 0.0f);
                    std::vector<float> splatV(tileCount, 0.0f);
                    std::vector<int> splatCnt(tileCount, 0);
                    for (int ty = 0; ty < th; ++ty) {
                        for (int tx = 0; tx < tw; ++tx) {
                            size_t cidx = static_cast<size_t>(ty) * tw + tx;
                            if (!tileFg[cidx] || !tileKeepFlow[cidx]) continue;
                            if (!tileSadStrong[cidx] && tileSadRatio[cidx] >= 0.85f) continue;
                            float cvx = smoothU[cidx], cvy = smoothV[cidx];
                            if (std::abs(cvx) < 3.0f && std::abs(cvy) < 2.0f) continue;

                            int steps = std::clamp(static_cast<int>(std::ceil(std::max(std::abs(cvx) / 6.0f, std::abs(cvy) / 3.0f))), 1, 12);
                            float dirSign = tileFg0[cidx] ? 1.0f : -1.0f;
                            for (int s = 1; s <= steps; ++s) {
                                float frac = static_cast<float>(s) / static_cast<float>(steps + 1);
                                int pxC = tx * 8 + 4 + static_cast<int>(std::lround(dirSign * frac * cvx));
                                int pyC = ty * 4 + 2 + static_cast<int>(std::lround(dirSign * frac * cvy));
                                int fxTile = (pxC >= 0) ? (pxC / 8) : ((pxC - 7) / 8);
                                int fyTile = (pyC >= 0) ? (pyC / 4) : ((pyC - 3) / 4);
                                int ntx = std::clamp(fxTile, minFgTx, maxFgTx);
                                int nty = std::clamp(fyTile, minFgTy, maxFgTy);
                                size_t tidx = static_cast<size_t>(nty) * tw + ntx;
                                if (tileFg[tidx] && (tileSadStrong[tidx] || tileSad0[tidx] <= 160)) continue;
                                splatU[tidx] += cvx;
                                splatV[tidx] += cvy;
                                splatCnt[tidx] += 1;
                            }
                        }
                    }
                    for (int ty = 0; ty < th; ++ty) {
                        for (int tx = 0; tx < tw; ++tx) {
                            size_t tidx = static_cast<size_t>(ty) * tw + tx;
                            if (splatCnt[tidx] <= 0) continue;
                            float mx = splatU[tidx] / static_cast<float>(splatCnt[tidx]);
                            float my = splatV[tidx] / static_cast<float>(splatCnt[tidx]);
                            if (tileFg[tidx]) {
                                int imx = static_cast<int>(std::llround(mx));
                                int imy = static_cast<int>(std::llround(my));
                                int sFly = tileBlockSadSampled(p0, p1, rw, rh, tx * 8, ty * 4, -(imx / 2), -(imy / 2), (imx - imx / 2), (imy - imy / 2));
                                if (sFly * 100 >= tileSad0[tidx] * 72) continue;
                            }
                            int16_t qvX = static_cast<int16_t>(std::clamp(std::llround(mx * 256.0f), -12000LL, 12000LL));
                            int16_t qvY = static_cast<int16_t>(std::clamp(std::llround(my * 256.0f), -12000LL, 12000LL));
                            size_t idx = tidx * 4;
                            ck0.tileFlow[idx + 0] = qvX;
                            ck0.tileFlow[idx + 1] = qvY;
                            ck0.tileFlow[idx + 2] = qvX;
                            ck0.tileFlow[idx + 3] = qvY;
                            tileSplat[tidx] = 1;
                        }
                    }
                }
            }
        }
    }

    // Compute exact 8-pixel x-aligned dirty bounding box & 3-state tile mode (0=skip, 1=blend, 2=flow) for [k0, k1]
    ck0.tileDirty.assign(static_cast<size_t>(tw) * th, 0);
    std::vector<uint8_t> tileAlphaPresent(static_cast<size_t>(tw) * th, 0);
    int minTx = tw, minTy = th, maxTx = -1, maxTy = -1;
    int dirtyTileCount = 0;
    int64_t sumDirtyDiff = 0;
    bool hasSplatTile = false;
    bool hasWeakEdgeTile = false;
    for (int ty = 0; ty < th; ++ty) {
        for (int tx = 0; tx < tw; ++tx) {
            int maxDiff = 0;
            int diffPx = 0;
            uint8_t maxA = 0;
            bool tileWeakEdge = false;
            for (int dy = 0; dy < 4; ++dy) {
                int y = ty * 4 + dy;
                const uint32_t* r0 = p0 + y * rw + tx * 8;
                const uint32_t* r1 = p1 + y * rw + tx * 8;
                for (int dx = 0; dx < 8; ++dx) {
                    uint32_t c0 = r0[dx];
                    uint32_t c1 = r1[dx];
                    uint8_t a0 = static_cast<uint8_t>((c0 >> 24) & 0xFFu);
                    uint8_t a1 = static_cast<uint8_t>((c1 >> 24) & 0xFFu);
                    uint8_t aMax = std::max(a0, a1);
                    if (aMax > maxA) maxA = aMax;
                    if (c0 != c1 && aMax > 1) {
                        int dB = std::abs(static_cast<int>(c0 & 0xFF) - static_cast<int>(c1 & 0xFF));
                        int dG = std::abs(static_cast<int>((c0 >> 8) & 0xFF) - static_cast<int>((c1 >> 8) & 0xFF));
                        int dR = std::abs(static_cast<int>((c0 >> 16) & 0xFF) - static_cast<int>((c1 >> 16) & 0xFF));
                        int dA = std::abs(static_cast<int>(a0) - static_cast<int>(a1));
                        int md = std::max({dB, dG, dR, dA});
                        if (md >= 5) ++diffPx;
                        if (md > maxDiff) maxDiff = md;
                        if ((a0 == 0) != (a1 == 0) || (aMax <= 16 && dA >= 2)) tileWeakEdge = true;
                    }
                }
            }
            size_t tidx = static_cast<size_t>(ty) * tw + tx;
            if (maxA > 6) tileAlphaPresent[tidx] = 1;
            bool isSubstantial = (maxA > 6 && (diffPx >= 2 || maxDiff >= 10));
            uint8_t mode = 0;
            if (tileSplat[tidx] != 0 && !isStatic) {
                mode = 2;
                hasSplatTile = true;
            } else if (isSubstantial) {
                size_t fidx = tidx * 4;
                int maxFlow = isStatic ? 0 : std::max({std::abs(ck0.tileFlow[fidx + 0]), std::abs(ck0.tileFlow[fidx + 1]),
                                                       std::abs(ck0.tileFlow[fidx + 2]), std::abs(ck0.tileFlow[fidx + 3])});
                mode = (maxFlow >= 144) ? 2 : 1;
            } else if (!isStatic && maxA > 20 && diffPx >= 2 && maxDiff >= 5) {
                size_t fidx = tidx * 4;
                int maxFlow = std::max({std::abs(ck0.tileFlow[fidx + 0]), std::abs(ck0.tileFlow[fidx + 1]),
                                        std::abs(ck0.tileFlow[fidx + 2]), std::abs(ck0.tileFlow[fidx + 3])});
                if (maxFlow >= 192) {
                    mode = 2;
                    isSubstantial = true;
                }
            }
            if (mode == 0 && tileWeakEdge) {
                mode = 1;
                hasWeakEdgeTile = true;
            }
            if (mode != 0) {
                ck0.tileDirty[tidx] = mode;
                if (isSubstantial) {
                    ++dirtyTileCount;
                    sumDirtyDiff += maxDiff;
                }
                minTx = std::min(minTx, tx);
                minTy = std::min(minTy, ty);
                maxTx = std::max(maxTx, tx);
                maxTy = std::max(maxTy, ty);
            }
        }
    }
    if (!isStatic) {
        std::vector<uint8_t> promoted = ck0.tileDirty;
        static const int kNbr4[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
        for (int ty = 0; ty < th; ++ty) {
            for (int tx = 0; tx < tw; ++tx) {
                size_t tidx = static_cast<size_t>(ty) * tw + tx;
                if (ck0.tileDirty[tidx] == 2) continue;
                bool hasStrongNbrFlow = false;
                for (const auto& d : kNbr4) {
                    int nx = tx + d[0], ny = ty + d[1];
                    if (nx < 0 || nx >= tw || ny < 0 || ny >= th) continue;
                    size_t nidx = static_cast<size_t>(ny) * tw + nx;
                    if (ck0.tileDirty[nidx] != 2 || tileSplat[nidx] != 0) continue;
                    size_t nf = nidx * 4;
                    int nFlow = std::max({std::abs(ck0.tileFlow[nf + 0]), std::abs(ck0.tileFlow[nf + 1]),
                                          std::abs(ck0.tileFlow[nf + 2]), std::abs(ck0.tileFlow[nf + 3])});
                    if (nFlow >= 160) {
                        hasStrongNbrFlow = true;
                        break;
                    }
                }
                if (hasStrongNbrFlow && (ck0.tileDirty[tidx] == 1 || tileAlphaPresent[tidx])) {
                    promoted[tidx] = 2;
                    if (ck0.tileDirty[tidx] == 0) {
                        ++dirtyTileCount;
                        minTx = std::min(minTx, tx);
                        minTy = std::min(minTy, ty);
                        maxTx = std::max(maxTx, tx);
                        maxTy = std::max(maxTy, ty);
                    }
                }
            }
        }
        ck0.tileDirty.swap(promoted);
    }
    bool isStaticMeta = isStatic || (m0 && (m0->flowFlags & kFlowStaticPair) != 0u);
    if ((dirtyTileCount > 3 || hasSplatTile || (!isStaticMeta && hasWeakEdgeTile)) && maxTx >= minTx && maxTy >= minTy) {
        ck0.dirtyRel = RECT{minTx * 8, minTy * 4, (maxTx + 1) * 8, (maxTy + 1) * 4};
        int avgTileDiff = (dirtyTileCount > 0) ? static_cast<int>(sumDirtyDiff / std::max(1, dirtyTileCount)) : 8;
        int motSig = m0 ? static_cast<int>(m0->motionRadius) * 6 : 32;
        ck0.pairMaxSignal = std::clamp(std::max(motSig, avgTileDiff), 1, 255);
        ck0.dirtyTilePct = (dirtyTileCount == 0) ? 1 : std::clamp((dirtyTileCount * 100) / std::max(1, tw * th), 1, 100);
    } else {
        ck0.dirtyRel = RECT{0, 0, 0, 0};
        ck0.pairMaxSignal = 0;
        ck0.dirtyTilePct = 0;
    }
    ck0.hasFlow = true;

    if (activeCpuEntry->streamingOnly) {
        // Free past keyframes strictly before k0 so <= 2 keyframes stay resident at 2048px
        for (uint32_t i = 0; i < k0 && i < activeCpuEntry->kfs.size(); ++i) {
            if (activeCpuEntry->kfs[i].hasRgba) {
                std::vector<uint32_t>().swap(activeCpuEntry->kfs[i].bgra);
                std::vector<int16_t>().swap(activeCpuEntry->kfs[i].tileFlow);
                std::vector<uint8_t>().swap(activeCpuEntry->kfs[i].tileDirty);
                activeCpuEntry->kfs[i].hasRgba = false;
                activeCpuEntry->kfs[i].hasFlow = false;
            }
        }
        return;
    }

    if (activeClip->keyframeCount > 1 && k1 + 1 == activeClip->keyframeCount) {
        bool allDone = true;
        for (uint32_t i = 0; i + 1 < activeClip->keyframeCount; ++i) {
            if (!activeCpuEntry->kfs[i].hasRgba || !activeCpuEntry->kfs[i].hasFlow) { allDone = false; break; }
        }
        if (allDone && activeCpuEntry->kfs.back().hasRgba) {
            activeCpuEntry->allCached = true;
            decoder.close();
        }
    }
}

void D3DEngine::Impl::captureMorphSnapshotFromCurrent(uint32_t) {
    if (!ulwBits || ulwW <= 0 || ulwH <= 0) return;
    morphFullCanvas.assign(ulwBits, ulwBits + static_cast<size_t>(ulwW) * ulwH);
    morphWinW = ulwW;
    morphWinH = ulwH;
    morphUnionWin = activeCpuEntry
        ? RECT{activeCpuEntry->rx0, activeCpuEntry->ry0, activeCpuEntry->rx0 + activeCpuEntry->rw, activeCpuEntry->ry0 + activeCpuEntry->rh}
        : RECT{0, 0, ulwW, ulwH};
}

bool D3DEngine::Impl::decodeKeyframeIntoSlot(uint32_t kfIdx) {
    if (!activeClip) return false;
    if (activeCpuEntry && kfIdx < activeCpuEntry->kfs.size() && activeCpuEntry->kfs[kfIdx].hasRgba &&
        (activeCpuEntry->allCached || kfSlots[kfIdx % 3].kfIndex == static_cast<int>(kfIdx))) {
        return true;
    }
    uint32_t slotIdx = kfIdx % 3;
    KeyframeSlot& slot = kfSlots[slotIdx];
    if (!ensureSlotSize(device.Get(), slot, activeClip->rgbW, activeClip->rgbH)) return false;

    uint32_t texRgbW = 0, texRgbH = 0, texAlpW = 0, texAlpH = 0;
    bool is10Bit = false, is10BitAlpha = false, usedDxgi = false, eos = false;
    double decT0Us = NowMonotonicMs() * 1000.0;
    std::string decFail;
    if (!decoder.readFrameIntoTextures(device.Get(), ctx.Get(),
                                       scratchRgb, scratchRgbUv, srvRgbY, srvRgbUV,
                                       scratchAlp, srvAlpY,
                                       texRgbW, texRgbH, texAlpW, texAlpH,
                                       is10Bit, is10BitAlpha, usedDxgi, eos, &decFail)) {
        if (callbacks.onClipFailed && !decFail.empty()) callbacks.onClipFailed(activeClip->id, decFail);
        return false;
    }
    if (usedDxgi) ++hwDecodeFrames; else ++swFallbackFrames;

    CbUnpackData cbu{};
    cbu.rgbW = activeClip->rgbW;
    cbu.rgbH = activeClip->rgbH;
    cbu.alphaW = activeClip->alphaW;
    cbu.alphaH = activeClip->alphaH;
    cbu.texRgbW = texRgbW;
    cbu.texRgbH = texRgbH;
    cbu.texAlphaW = texAlpW;
    cbu.texAlphaH = texAlpH;
    cbu.is10BitRgb = is10Bit ? 1.0f : 0.0f;
    cbu.is10BitAlpha = is10BitAlpha ? 1.0f : 0.0f;
    ctx->UpdateSubresource(cbUnpack.Get(), 0, nullptr, &cbu, 0, 0);

    ID3D11ShaderResourceView* srvs[] = {srvRgbY.Get(), srvRgbUV.Get(), srvAlpY.Get()};
    ID3D11UnorderedAccessView* uavs[] = {slot.rgbaUav.Get(), slot.guideUav[0].Get()};
    ID3D11SamplerState* samps[] = {sampLinear.Get(), sampPoint.Get()};
    ID3D11Buffer* cbs[] = {cbUnpack.Get()};
    ctx->CSSetShader(csUnpack.Get(), nullptr, 0);
    ctx->CSSetConstantBuffers(0, 1, cbs);
    ctx->CSSetSamplers(0, 2, samps);
    ctx->CSSetShaderResources(0, 3, srvs);
    ctx->CSSetUnorderedAccessViews(0, 2, uavs, nullptr);
    ctx->Dispatch((slot.w + 7u) / 8u, (slot.h + 7u) / 8u, 1);

    ID3D11ShaderResourceView* nullSrvs[4]{};
    ID3D11UnorderedAccessView* nullUavs[2]{};
    ctx->CSSetUnorderedAccessViews(0, 2, nullUavs, nullptr);
    ctx->CSSetShaderResources(0, 4, nullSrvs);

    // Downsample guide pyramid levels 1, 2, 3
    ctx->CSSetShader(csDownsample.Get(), nullptr, 0);
    for (int lvl = 1; lvl < 4; ++lvl) {
        CbDownsampleData cbd{slot.lw[lvl - 1], slot.lh[lvl - 1], slot.lw[lvl], slot.lh[lvl]};
        ctx->UpdateSubresource(cbDown.Get(), 0, nullptr, &cbd, 0, 0);
        ID3D11Buffer* dcb[] = {cbDown.Get()};
        ID3D11ShaderResourceView* dsrv[] = {slot.guideSrv[lvl - 1].Get()};
        ID3D11UnorderedAccessView* duav[] = {slot.guideUav[lvl].Get()};
        ctx->CSSetConstantBuffers(0, 1, dcb);
        ctx->CSSetShaderResources(0, 1, dsrv);
        ctx->CSSetUnorderedAccessViews(0, 1, duav, nullptr);
        ctx->Dispatch((slot.lw[lvl] + 7u) / 8u, (slot.lh[lvl] + 7u) / 8u, 1);
        ctx->CSSetUnorderedAccessViews(0, 1, nullUavs, nullptr);
        ctx->CSSetShaderResources(0, 1, nullSrvs);
    }

    slot.kfIndex = static_cast<int>(kfIdx);
    cacheRenderedKeyframeFromGpu(kfIdx, slot.rgbaSrv.Get());
    double decUs = std::max(0.0, NowMonotonicMs() * 1000.0 - decT0Us);
    ewmaDecodeUs = (ewmaDecodeUs <= 0.0) ? decUs : (ewmaDecodeUs * 0.90 + decUs * 0.10);
    return true;
}

void D3DEngine::Impl::computeOpticalFlowForPair(uint32_t k0, uint32_t k1, bool isStatic) {
    if (!activeClip) return;
    if (activeCpuEntry && k0 < activeCpuEntry->kfs.size() && activeCpuEntry->kfs[k0].hasFlow) {
        return;
    }
    double flowT0Us = NowMonotonicMs() * 1000.0;
    if (!ensureFlowSize(device.Get(), ctx.Get(), flowBuf, activeClip->rgbW, activeClip->rgbH)) return;
    flowBuf.currSlot = 1 - flowBuf.currSlot;

    if (isStatic) {
        static const float zeros[4]{};
        ctx->ClearUnorderedAccessViewFloat(flowBuf.flowUav[flowBuf.currSlot].Get(), zeros);
        cacheTileFlowAndDirtyFromGpu(k0, k1, true);
        double fUs = std::max(0.0, NowMonotonicMs() * 1000.0 - flowT0Us);
        ewmaFlowUs = (ewmaFlowUs <= 0.0) ? fUs : (ewmaFlowUs * 0.90 + fUs * 0.10);
        return;
    }

    KeyframeSlot& s0 = kfSlots[k0 % 3];
    KeyframeSlot& s1 = kfSlots[k1 % 3];
    if (s0.kfIndex != static_cast<int>(k0) || s1.kfIndex != static_cast<int>(k1)) return;

    const PakKeyframeDisk* kfMeta = pak->keyframe(activeClip->firstKeyframeIdx + k0);
    float maxRadPx = (kfMeta && kfMeta->motionRadius > 0)
        ? std::clamp(static_cast<float>(kfMeta->motionRadius) * 1.15f, 16.0f, 64.0f)
        : 28.0f;
    float maxUv = maxRadPx / static_cast<float>(std::min(activeClip->rgbW, activeClip->rgbH));

    ID3D11SamplerState* samps[] = {sampLinear.Get(), sampPoint.Get()};
    ID3D11ShaderResourceView* nullSrvs[4]{};
    ID3D11UnorderedAccessView* nullUavs[2]{};
    ctx->CSSetSamplers(0, 2, samps);
    ctx->CSSetShader(csFlowLevel.Get(), nullptr, 0);

    for (int lvl = 3; lvl >= 0; --lvl) {
        uint32_t w = flowBuf.lw[lvl], h = flowBuf.lh[lvl];
        CbFlowData cbf{};
        cbf.w = w;
        cbf.h = h;
        cbf.hasCoarse = (lvl < 3) ? 1u : 0u;
        cbf.searchRad = (lvl == 3) ? 4u : ((lvl == 2) ? 2u : 1u);
        cbf.maxFlowUv = maxUv;
        ctx->UpdateSubresource(cbFlow.Get(), 0, nullptr, &cbf, 0, 0);

        ID3D11Buffer* cbs[] = {cbFlow.Get()};
        ID3D11ShaderResourceView* srvs[] = {
            s0.guideSrv[lvl].Get(),
            s1.guideSrv[lvl].Get(),
            (lvl < 3) ? flowBuf.pyrSmoothSrv[lvl + 1].Get() : nullptr
        };
        ID3D11UnorderedAccessView* uavs[] = {flowBuf.pyrUav[lvl].Get()};
        ctx->CSSetShader(csFlowLevel.Get(), nullptr, 0);
        ctx->CSSetConstantBuffers(0, 1, cbs);
        ctx->CSSetShaderResources(0, 3, srvs);
        ctx->CSSetUnorderedAccessViews(0, 1, uavs, nullptr);
        ctx->Dispatch((w + 7u) / 8u, (h + 7u) / 8u, 1);
        ctx->CSSetUnorderedAccessViews(0, 1, nullUavs, nullptr);
        ctx->CSSetShaderResources(0, 3, nullSrvs);

        if (lvl > 0) {
            // Bilateral smooth coarse pyramid flow BEFORE propagating to lvl-1 so flat hair/bowls inherit edge velocity
            ID3D11ShaderResourceView* smSrvs[] = {
                s0.guideSrv[lvl].Get(), s1.guideSrv[lvl].Get(), nullptr, flowBuf.pyrSrv[lvl].Get()
            };
            ID3D11UnorderedAccessView* smUavs[] = {flowBuf.pyrSmoothUav[lvl].Get()};
            ctx->CSSetShader(csFlowSmooth.Get(), nullptr, 0);
            ctx->CSSetConstantBuffers(0, 1, cbs);
            ctx->CSSetShaderResources(0, 4, smSrvs);
            ctx->CSSetUnorderedAccessViews(0, 1, smUavs, nullptr);
            ctx->Dispatch((w + 7u) / 8u, (h + 7u) / 8u, 1);
            ctx->CSSetUnorderedAccessViews(0, 1, nullUavs, nullptr);
            ctx->CSSetShaderResources(0, 4, nullSrvs);
        }
    }

    CbFlowData cbsm{};
    cbsm.w = flowBuf.w;
    cbsm.h = flowBuf.h;
    ctx->UpdateSubresource(cbFlow.Get(), 0, nullptr, &cbsm, 0, 0);
    ID3D11Buffer* cbs[] = {cbFlow.Get()};
    ID3D11ShaderResourceView* srvs[] = {
        s0.guideSrv[0].Get(), s1.guideSrv[0].Get(), nullptr, flowBuf.pyrSrv[0].Get()
    };
    ID3D11UnorderedAccessView* uavs[] = {flowBuf.flowUav[flowBuf.currSlot].Get()};
    ctx->CSSetShader(csFlowSmooth.Get(), nullptr, 0);
    ctx->CSSetConstantBuffers(0, 1, cbs);
    ctx->CSSetShaderResources(0, 4, srvs);
    ctx->CSSetUnorderedAccessViews(0, 1, uavs, nullptr);
    ctx->Dispatch((flowBuf.w + 7u) / 8u, (flowBuf.h + 7u) / 8u, 1);
    ctx->CSSetUnorderedAccessViews(0, 1, nullUavs, nullptr);
    ctx->CSSetShaderResources(0, 4, nullSrvs);
    cacheTileFlowAndDirtyFromGpu(k0, k1, false);
    double flowUs = std::max(0.0, NowMonotonicMs() * 1000.0 - flowT0Us);
    ewmaFlowUs = (ewmaFlowUs <= 0.0) ? flowUs : (ewmaFlowUs * 0.90 + flowUs * 0.10);
}

bool D3DEngine::Impl::openClipOnRenderThread(const ClipInfo* clip, int gen, const std::string& source, bool keepMorph, bool preservePhase) {
    if (!clip) return false;
    int tgtW = 440, tgtH = 248;
    {
        std::lock_guard<std::mutex> lk(stateMtx);
        tgtW = targetWidthPx;
        tgtH = targetHeightPx;
    }
    ensureUlwDibSize(tgtW, tgtH);

    const ClipInfo* oldClip = activeClip;
    double savedTimeSec = clipTimeSec;
    uint32_t savedKf = currKf;
    if (keepMorph && activeClip && hasRenderedOnce) {
        captureMorphSnapshotFromCurrent(currKf % 3);
        uint8_t mad = (oldClip) ? pak->transitionMad(oldClip->index, clip->index) : 20;
        if (mad < 14) morphDurationSec = 0.16;
        else if (mad <= 32) morphDurationSec = 0.11;
        else morphDurationSec = 0.08;
        morphActive = (!morphFullCanvas.empty());
        morphElapsedSec = 0.0;
        morphNeedClearUnion = morphActive;
    } else {
        RECT prevRoi{0, 0, 0, 0};
        bool havePrevRoi = false;
        if (oldClip && oldClip != clip && hasRenderedOnce) {
            if (activeCpuEntry && activeCpuEntry->clip == oldClip &&
                activeCpuEntry->winW == ulwW && activeCpuEntry->winH == ulwH && activeCpuEntry->rw > 0) {
                prevRoi = RECT{
                    activeCpuEntry->rx0, activeCpuEntry->ry0,
                    activeCpuEntry->rx0 + activeCpuEntry->rw, activeCpuEntry->ry0 + activeCpuEntry->rh
                };
                havePrevRoi = true;
            } else if (ulwW > 0 && ulwH > 0) {
                prevRoi = RECT{0, 0, ulwW, ulwH};
                havePrevRoi = true;
            }
        }
        morphActive = false;
        std::vector<uint32_t>().swap(morphFullCanvas);
        if (havePrevRoi) {
            if (morphNeedClearUnion && morphUnionWin.right > morphUnionWin.left && morphUnionWin.bottom > morphUnionWin.top) {
                UnionRect(&morphUnionWin, &morphUnionWin, &prevRoi);
            } else {
                morphUnionWin = prevRoi;
            }
            morphNeedClearUnion = true;
        }
    }

    evictIncompleteCpuEntries(clip);
    activeCpuEntry = findOrCreateCpuCache(clip, ulwW, ulwH);
    lastStaticClip = nullptr;
    prevDrawnT256 = -1;

    bool fullyCached = (activeCpuEntry && activeCpuEntry->allCached && !activeCpuEntry->kfs.empty());
    if (!fullyCached) {
        if (activeCpuEntry) {
            for (auto& kf : activeCpuEntry->kfs) {
                std::vector<uint32_t>().swap(kf.bgra);
                std::vector<int16_t>().swap(kf.tileFlow);
                std::vector<uint8_t>().swap(kf.tileDirty);
                kf.hasRgba = false;
                kf.hasFlow = false;
            }
        }
        std::string openErr;
        bool reusedSameReader = (!preservePhase && clip == oldClip && decoder.clip() == clip && decoder.rewind());
        if (!reusedSameReader && !decoder.open(clip, dxgiMgr.Get(), openErr)) {
            if (callbacks.onClipFailed) callbacks.onClipFailed(clip->id, openErr);
            return false;
        }
    }

    activeClip = clip;
    activeGen = gen;
    activeSource = source;
    currKf = 0;
    clipTimeSec = 0.0;
    for (int i = 0; i < 3; ++i) kfSlots[i].kfIndex = -1;

    if (!fullyCached && ensureFlowSize(device.Get(), ctx.Get(), flowBuf, clip->rgbW, clip->rgbH)) {
        static const float zeros[4]{};
        if (flowBuf.flowUav[0]) ctx->ClearUnorderedAccessViewFloat(flowBuf.flowUav[0].Get(), zeros);
        if (flowBuf.flowUav[1]) ctx->ClearUnorderedAccessViewFloat(flowBuf.flowUav[1].Get(), zeros);
    }

    if (!decodeKeyframeIntoSlot(0)) {
        return false;
    }
    if (clip->keyframeCount > 1) {
        if (!decodeKeyframeIntoSlot(1)) {
            if (callbacks.onClipFailed) callbacks.onClipFailed(clip->id, "decode keyframe 1 failed");
            return false;
        }
        const PakKeyframeDisk* m0 = pak->keyframe(clip->firstKeyframeIdx);
        computeOpticalFlowForPair(0, 1, m0 && (m0->flowFlags & kFlowStaticPair));
    }

    if (preservePhase && oldClip == clip && clip->keyframeCount > 1) {
        uint32_t tgtKf = std::min<uint32_t>(savedKf, clip->keyframeCount - 1u);
        for (uint32_t k = 1; k <= tgtKf; ++k) {
            if (k + 1 < clip->keyframeCount) {
                const bool needK = (!activeCpuEntry || k >= activeCpuEntry->kfs.size() || !activeCpuEntry->kfs[k].hasRgba);
                if (needK && !decodeKeyframeIntoSlot(k)) break;
                if (!decodeKeyframeIntoSlot(k + 1)) break;
                const PakKeyframeDisk* m = pak->keyframe(clip->firstKeyframeIdx + k);
                computeOpticalFlowForPair(k, k + 1, m && (m->flowFlags & kFlowStaticPair));
            }
            currKf = k;
        }
        if (activeCpuEntry && tgtKf < activeCpuEntry->kfs.size() && !activeCpuEntry->kfs[tgtKf].hasRgba) {
            decodeKeyframeIntoSlot(tgtKf);
        }
        clipTimeSec = std::clamp(savedTimeSec, 0.0, static_cast<double>(clip->durationSec));
    }

    {
        std::lock_guard<std::mutex> lk(statsMtx);
        stats.clipId = clip->id;
        stats.clipIndex = clip->index;
        stats.generation = gen;
        stats.source = source;
        stats.phase = "playing";
        stats.durationSec = clip->durationSec;
        stats.totalKeyframes = clip->keyframeCount;
        stats.currentKeyframe = currKf;
        stats.decodingOk = true;
        stats.gpuAdapter = gpuAdapterName;
        stats.renderThreadTid = GetCurrentThreadId();
    }
    if (!preservePhase && callbacks.onClipEvent) callbacks.onClipEvent(clip->id, gen, source, false);
    return true;
}

void D3DEngine::Impl::updateHintSurface(const std::string& textUtf8, float alphaFade) {
    if (!d2dDcRt || !dwriteFactory || !textFormat || !ulwScreenDc) return;
    if (textUtf8.empty() || alphaFade <= 0.01f) {
        if (hintVisible) {
            hintVisible = false;
            hintClearedDirty = true;
            lastStaticClip = nullptr;
        }
        return;
    }

    int cw = std::max(120, ulwW > 0 ? ulwW : currSwapW);
    int ch = std::max(80, ulwH > 0 ? ulwH : currSwapH);
    uint32_t targetW = static_cast<uint32_t>(std::clamp(cw - 16, 120, 320));
    uint32_t targetH = 34u;
    if (!hintDibBmp || hintSurfW != targetW || hintSurfH != targetH) {
        if (!hintMemDc) hintMemDc = CreateCompatibleDC(ulwScreenDc);
        if (hintDibBmp) {
            SelectObject(hintMemDc, hintOldBmp);
            DeleteObject(hintDibBmp);
            hintDibBmp = nullptr;
            hintBits = nullptr;
        }
        BITMAPINFO hbi{};
        hbi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        hbi.bmiHeader.biWidth = static_cast<LONG>(targetW);
        hbi.bmiHeader.biHeight = -static_cast<LONG>(targetH);
        hbi.bmiHeader.biPlanes = 1;
        hbi.bmiHeader.biBitCount = 32;
        hbi.bmiHeader.biCompression = BI_RGB;
        void* hb = nullptr;
        hintDibBmp = CreateDIBSection(ulwScreenDc, &hbi, DIB_RGB_COLORS, &hb, nullptr, 0);
        if (!hintDibBmp || !hb || !hintMemDc) return;
        hintOldBmp = SelectObject(hintMemDc, hintDibBmp);
        hintBits = static_cast<uint32_t*>(hb);
        hintSurfW = targetW;
        hintSurfH = targetH;
    }

    RECT bindRc{0, 0, static_cast<LONG>(targetW), static_cast<LONG>(targetH)};
    if (SUCCEEDED(d2dDcRt->BindDC(hintMemDc, &bindRc))) {
        d2dDcRt->BeginDraw();
        d2dDcRt->Clear(D2D1::ColorF(0, 0, 0, 0));

        std::wstring wtxt = Utf8ToWide(textUtf8);
        ComPtr<IDWriteTextLayout> layout;
        dwriteFactory->CreateTextLayout(wtxt.c_str(), static_cast<UINT32>(wtxt.size()),
                                        textFormat.Get(), static_cast<float>(targetW - 20),
                                        static_cast<float>(targetH), layout.ReleaseAndGetAddressOf());
        float pillW = static_cast<float>(targetW);
        if (layout) {
            DWRITE_TEXT_METRICS tm{};
            if (SUCCEEDED(layout->GetMetrics(&tm))) {
                pillW = std::clamp(tm.width + 26.0f, 64.0f, static_cast<float>(targetW));
            }
        }
        float left = (static_cast<float>(targetW) - pillW) * 0.5f;
        D2D1_ROUNDED_RECT rr{{left, 2.0f, left + pillW, static_cast<float>(targetH - 2)}, 14.0f, 14.0f};
        ComPtr<ID2D1SolidColorBrush> bgBrush, bdBrush, fgBrush;
        d2dDcRt->CreateSolidColorBrush(D2D1::ColorF(0.08f, 0.09f, 0.12f, 0.84f * alphaFade), bgBrush.ReleaseAndGetAddressOf());
        d2dDcRt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.18f * alphaFade), bdBrush.ReleaseAndGetAddressOf());
        d2dDcRt->CreateSolidColorBrush(D2D1::ColorF(0.97f, 0.98f, 1.0f, alphaFade), fgBrush.ReleaseAndGetAddressOf());
        if (bgBrush && bdBrush && fgBrush) {
            d2dDcRt->FillRoundedRectangle(rr, bgBrush.Get());
            d2dDcRt->DrawRoundedRectangle(rr, bdBrush.Get(), 1.0f);
            D2D1_RECT_F tr{left, 0.0f, left + pillW, static_cast<float>(targetH)};
            d2dDcRt->DrawText(wtxt.c_str(), static_cast<UINT32>(wtxt.size()), textFormat.Get(), tr, fgBrush.Get());
        }
        d2dDcRt->EndDraw();
    }
    hintVisible = true;
    hintClearedDirty = true;
    lastStaticClip = nullptr;
}

bool D3DEngine::Impl::composeActiveClipIntoUlw(
    bool /*advancing*/, bool allowCacheBuild, RECT& drawRectWin, uint32_t& outK0,
    float& outTPhase, int& outRx0, int& outRy0, int& outRw, int& outRh,
    bool& outIsPairStatic, double /*userRate*/, bool redMotion) {
    if (!activeClip || !hwnd || !ulwBits) return false;
    if (allowCacheBuild && (!activeCpuEntry || activeCpuEntry->clip != activeClip || activeCpuEntry->winW != ulwW || activeCpuEntry->winH != ulwH)) {
        activeCpuEntry = findOrCreateCpuCache(activeClip, ulwW, ulwH);
        if (!activeCpuEntry || currKf >= activeCpuEntry->kfs.size() || !activeCpuEntry->kfs[currKf].hasRgba) {
            openClipOnRenderThread(activeClip, activeGen, activeSource, false, true);
        }
    }
    if (displayDirty.exchange(false)) {
        refreshHz = queryWindowRefreshHz();
    }

    uint32_t k0 = currKf;
    uint32_t k1 = std::min<uint32_t>(currKf + 1u, activeClip->keyframeCount > 0 ? activeClip->keyframeCount - 1u : 0u);
    const PakKeyframeDisk* m0 = pak->keyframe(activeClip->firstKeyframeIdx + k0);
    const PakKeyframeDisk* m1 = pak->keyframe(activeClip->firstKeyframeIdx + k1);
    float t0 = m0 ? m0->timestampSec : 0.0f;
    float t1 = m1 ? m1->timestampSec : t0;
    float span = std::max(0.0001f, t1 - t0);
    float tPhase = (k1 > k0) ? std::clamp(static_cast<float>((clipTimeSec - t0) / span), 0.0f, 1.0f) : 0.0f;
    if (redMotion) tPhase = (tPhase < 0.5f) ? 0.0f : 1.0f;

    if (!activeCpuEntry || activeCpuEntry->clip != activeClip || activeCpuEntry->winW != ulwW || activeCpuEntry->winH != ulwH ||
        k0 >= activeCpuEntry->kfs.size() || !activeCpuEntry->kfs[k0].hasRgba) {
        return false;
    }
    const CpuKfData& ck0 = activeCpuEntry->kfs[k0];
    const CpuKfData& ck1 = (k1 < activeCpuEntry->kfs.size() && activeCpuEntry->kfs[k1].hasRgba) ? activeCpuEntry->kfs[k1] : ck0;

    int rx0 = activeCpuEntry->rx0, ry0 = activeCpuEntry->ry0;
    int rw = activeCpuEntry->rw, rh = activeCpuEntry->rh;
    int tw = activeCpuEntry->tw;
    int th = activeCpuEntry->th;
    bool isPairStatic = redMotion || (m0 && (m0->flowFlags & kFlowStaticPair) != 0u) ||
                        (ck0.hasFlow && ck0.dirtyRel.right <= ck0.dirtyRel.left);

    bool pairOrClipChanged = (!hasRenderedOnce || prevDrawnClip != activeClip || prevDrawnGen != activeGen || prevDrawnKf != k0);
    bool haveHintNow = (hintVisible && hintBits && hintSurfW > 0 && hintSurfH > 0);
    RECT curHintRect{0, 0, 0, 0};
    if (haveHintNow) {
        int hx0 = std::max(0, (ulwW - static_cast<int>(hintSurfW)) / 2);
        int hy0 = std::max(6, ulwH - static_cast<int>(hintSurfH) - 10);
        int hx1 = std::min(ulwW, hx0 + static_cast<int>(hintSurfW));
        int hy1 = std::min(ulwH, hy0 + static_cast<int>(hintSurfH));
        curHintRect = RECT{hx0, hy0, hx1, hy1};
    }

    drawRectWin = RECT{};
    if (!hasRenderedOnce) {
        memset(ulwBits, 0, static_cast<size_t>(ulwW) * ulwH * 4);
        drawRectWin = RECT{0, 0, ulwW, ulwH};
    } else if (morphActive && morphWinW == ulwW && morphWinH == ulwH && !morphFullCanvas.empty()) {
        drawRectWin = RECT{
            std::min(rx0, static_cast<int>(morphUnionWin.left)),
            std::min(ry0, static_cast<int>(morphUnionWin.top)),
            std::max(rx0 + rw, static_cast<int>(morphUnionWin.right)),
            std::max(ry0 + rh, static_cast<int>(morphUnionWin.bottom))
        };
    } else if (morphNeedClearUnion || prevDrawnClip != activeClip) {
        drawRectWin = RECT{
            std::min(rx0, static_cast<int>(morphUnionWin.left)),
            std::min(ry0, static_cast<int>(morphUnionWin.top)),
            std::max(rx0 + rw, static_cast<int>(morphUnionWin.right)),
            std::max(ry0 + rh, static_cast<int>(morphUnionWin.bottom))
        };
    } else {
        RECT rel = (ck0.hasFlow && ck0.dirtyRel.right > ck0.dirtyRel.left) ? ck0.dirtyRel : RECT{0, 0, rw, rh};
        drawRectWin = RECT{rx0 + rel.left, ry0 + rel.top, rx0 + rel.right, ry0 + rel.bottom};
        if (pairOrClipChanged) {
            if (prevPairDirtyWin.right > prevPairDirtyWin.left && prevPairDirtyWin.bottom > prevPairDirtyWin.top) {
                drawRectWin.left = std::min(drawRectWin.left, prevPairDirtyWin.left);
                drawRectWin.top = std::min(drawRectWin.top, prevPairDirtyWin.top);
                drawRectWin.right = std::max(drawRectWin.right, prevPairDirtyWin.right);
                drawRectWin.bottom = std::max(drawRectWin.bottom, prevPairDirtyWin.bottom);
            }
            if (isPairStatic) {
                drawRectWin = RECT{rx0, ry0, rx0 + rw, ry0 + rh};
            }
        }
    }

    if (haveHintNow && curHintRect.right > curHintRect.left) {
        drawRectWin.left = std::min(drawRectWin.left, curHintRect.left);
        drawRectWin.top = std::min(drawRectWin.top, curHintRect.top);
        drawRectWin.right = std::max(drawRectWin.right, curHintRect.right);
        drawRectWin.bottom = std::max(drawRectWin.bottom, curHintRect.bottom);
    }
    if ((haveHintNow || hintClearedDirty) && lastHintRectWin.right > lastHintRectWin.left) {
        drawRectWin.left = std::min(drawRectWin.left, lastHintRectWin.left);
        drawRectWin.top = std::min(drawRectWin.top, lastHintRectWin.top);
        drawRectWin.right = std::max(drawRectWin.right, lastHintRectWin.right);
        drawRectWin.bottom = std::max(drawRectWin.bottom, lastHintRectWin.bottom);
    }

    drawRectWin.left = std::clamp<LONG>(drawRectWin.left, 0L, static_cast<LONG>(ulwW));
    drawRectWin.top = std::clamp<LONG>(drawRectWin.top, 0L, static_cast<LONG>(ulwH));
    drawRectWin.right = std::clamp<LONG>(drawRectWin.right, drawRectWin.left, static_cast<LONG>(ulwW));
    drawRectWin.bottom = std::clamp<LONG>(drawRectWin.bottom, drawRectWin.top, static_cast<LONG>(ulwH));

    int t256 = static_cast<int>(std::clamp(std::lround(tPhase * 256.0f), 0L, 256L));
    bool avx2Ok = cpuSupportsAvx2();
    const uint32_t* p0 = ck0.bgra.data();
    const uint32_t* p1 = ck1.bgra.data();
    const int16_t* flowPtr = (!isPairStatic && ck0.hasFlow && !ck0.tileFlow.empty()) ? ck0.tileFlow.data() : nullptr;

    for (int y = drawRectWin.top; y < drawRectWin.bottom; ++y) {
        uint32_t* dstRow = ulwBits + y * ulwW;
        if (y < ry0 || y >= ry0 + rh) {
            memset(dstRow + drawRectWin.left, 0, static_cast<size_t>(drawRectWin.right - drawRectWin.left) * 4);
        } else {
            if (drawRectWin.left < rx0) {
                memset(dstRow + drawRectWin.left, 0, static_cast<size_t>(std::min(rx0, static_cast<int>(drawRectWin.right)) - drawRectWin.left) * 4);
            }
            if (drawRectWin.right > rx0 + rw) {
                int clrStart = std::max(rx0 + rw, static_cast<int>(drawRectWin.left));
                memset(dstRow + clrStart, 0, static_cast<size_t>(drawRectWin.right - clrStart) * 4);
            }
        }
    }

    int rWinX0 = std::max(rx0, static_cast<int>(drawRectWin.left));
    int rWinY0 = std::max(ry0, static_cast<int>(drawRectWin.top));
    int rWinX1 = std::min(rx0 + rw, static_cast<int>(drawRectWin.right));
    int rWinY1 = std::min(ry0 + rh, static_cast<int>(drawRectWin.bottom));
    if (rWinX1 > rWinX0 && rWinY1 > rWinY0) {
        int relX0 = ((rWinX0 - rx0) & ~7);
        int relX1 = std::min(rw, ((rWinX1 - rx0 + 7) & ~7));
        bool forceAllTiles = pairOrClipChanged || morphActive || morphNeedClearUnion ||
                             haveHintNow || hintClearedDirty || ck0.tileDirty.empty();
        for (int wy = rWinY0; wy < rWinY1; ++wy) {
            int y = wy - ry0;
            const uint8_t* trow = (!ck0.tileDirty.empty()) ? (ck0.tileDirty.data() + (y >> 2) * tw) : nullptr;
            uint32_t* dst = ulwBits + wy * ulwW + rx0;
            if (isPairStatic || t256 == 0) {
                memcpy(dst + relX0, p0 + y * rw + relX0, static_cast<size_t>(relX1 - relX0) * 4);
            } else if (t256 >= 256) {
                memcpy(dst + relX0, p1 + y * rw + relX0, static_cast<size_t>(relX1 - relX0) * 4);
            } else if (avx2Ok) {
                renderTileFlowAvx2Row(p0, p1, flowPtr, tw, th, trow, dst, y, rw, rh, relX0, relX1, t256, isPairStatic, forceAllTiles);
            } else {
                renderTileFlowScalarRow(p0, p1, flowPtr, tw, th, trow, dst, y, rw, rh, relX0, relX1, t256, isPairStatic, forceAllTiles);
            }
        }
        drawRectWin.left = std::min(drawRectWin.left, static_cast<LONG>(rx0 + relX0));
        drawRectWin.right = std::max(drawRectWin.right, static_cast<LONG>(rx0 + relX1));
    }

    if (morphActive && morphWinW == ulwW && morphWinH == ulwH && !morphFullCanvas.empty()) {
        float mNorm = static_cast<float>(std::clamp(morphElapsedSec / std::max(0.001, morphDurationSec), 0.0, 1.0));
        float smoothM = mNorm * mNorm * (3.0f - 2.0f * mNorm);
        int m256 = static_cast<int>(std::clamp(std::lround(smoothM * 256.0f), 0L, 256L));
        for (int y = drawRectWin.top; y < drawRectWin.bottom; ++y) {
            const uint32_t* mp = morphFullCanvas.data() + y * ulwW;
            uint32_t* dp = ulwBits + y * ulwW;
            for (int x = drawRectWin.left; x < drawRectWin.right; ++x) {
                dp[x] = blendScalarPremult(mp[x], dp[x], m256);
            }
        }
    }

    if (haveHintNow) {
        int hx0 = curHintRect.left, hy0 = curHintRect.top, hx1 = curHintRect.right, hy1 = curHintRect.bottom;
        for (int y = hy0; y < hy1; ++y) {
            const uint32_t* hs = hintBits + (y - hy0) * hintSurfW;
            uint32_t* dst = ulwBits + y * ulwW;
            for (int x = hx0; x < hx1; ++x) {
                uint32_t src = hs[x - hx0];
                uint32_t sa = src >> 24;
                if (sa == 255) {
                    dst[x] = src;
                } else if (sa > 0) {
                    uint32_t inv = 255u - sa;
                    uint32_t d = dst[x];
                    uint32_t b = std::min<uint32_t>(255u, (src & 0xFFu) + (((d & 0xFFu) * inv + 127u) / 255u));
                    uint32_t g = std::min<uint32_t>(255u, ((src >> 8) & 0xFFu) + ((((d >> 8) & 0xFFu) * inv + 127u) / 255u));
                    uint32_t r = std::min<uint32_t>(255u, ((src >> 16) & 0xFFu) + ((((d >> 16) & 0xFFu) * inv + 127u) / 255u));
                    uint32_t a = std::min<uint32_t>(255u, sa + ((((d >> 24) & 0xFFu) * inv + 127u) / 255u));
                    dst[x] = (a << 24) | (r << 16) | (g << 8) | b;
                }
            }
        }
        lastHintRectWin = curHintRect;
    } else if (hintClearedDirty) {
        lastHintRectWin = RECT{0, 0, 0, 0};
    }
    if (!morphActive) {
        morphNeedClearUnion = false;
        if (!morphFullCanvas.empty()) std::vector<uint32_t>().swap(morphFullCanvas);
    }
    hintClearedDirty = false;

    outK0 = k0;
    outTPhase = tPhase;
    outRx0 = rx0;
    outRy0 = ry0;
    outRw = rw;
    outRh = rh;
    outIsPairStatic = isPairStatic;
    prevDrawnT256 = t256;
    return true;
}

void D3DEngine::Impl::renderAndPostGeomCommit(
    uint64_t capturedSeq, int capW, int capH, bool capHasPos, int capX, int capY,
    int capOpPct, bool capLocked, double userRate, bool redMotion) {
    if (!hwnd) return;
    const bool sizeChanged = (capW != ulwW || capH != ulwH || !ulwBits);
    if (sizeChanged && !showingResizePreview && hasRenderedOnce && ulwBits && ulwW > 0 && ulwH > 0) {
        sharpSourceW = ulwW;
        sharpSourceH = ulwH;
        sharpSourceClip = activeClip;
        sharpSourceBgra.assign(ulwBits, ulwBits + static_cast<size_t>(ulwW) * ulwH);
    }
    if (!ensureUlwDibSize(capW, capH)) return;

    uint32_t k0 = currKf;
    float tPhase = 0.0f;
    int rx0 = 0, ry0 = 0, rw = ulwW, rh = ulwH;
    bool isPairStatic = true;

    if (capOpPct <= 0) {
        memset(ulwBits, 0, static_cast<size_t>(capW) * capH * 4);
        if (sizeChanged) {
            showingResizePreview = true;
            sharpReopenPending = true;
        }
        lastStaticClip = nullptr;
    } else if (capLocked) {
        if (sizeChanged && !sharpSourceBgra.empty() && sharpSourceW > 0 && sharpSourceH > 0) {
            resampleBgraPremult(sharpSourceBgra.data(), sharpSourceW, sharpSourceH, ulwBits, capW, capH);
            showingResizePreview = true;
            sharpReopenPending = true;
            hasRenderedOnce = true;
        } else if (sizeChanged) {
            memset(ulwBits, 0, static_cast<size_t>(capW) * capH * 4);
        }
        needsFullDrawOnUnlock = true;
    } else if (sizeChanged && sharpSourceClip == activeClip && !sharpSourceBgra.empty() && sharpSourceW > 0 && sharpSourceH > 0) {
        resampleBgraPremult(sharpSourceBgra.data(), sharpSourceW, sharpSourceH, ulwBits, capW, capH);
        showingResizePreview = true;
        sharpReopenPending = true;
        hasRenderedOnce = true;
        lastStaticClip = nullptr;
    } else if (!activeCpuEntry || activeCpuEntry->clip != activeClip || activeCpuEntry->winW != capW || activeCpuEntry->winH != capH) {
        RECT dummy{};
        if (composeActiveClipIntoUlw(false, true, dummy, k0, tPhase, rx0, ry0, rw, rh, isPairStatic, userRate, redMotion)) {
            showingResizePreview = false;
            sharpReopenPending = false;
            hasRenderedOnce = true;
        } else {
            memset(ulwBits, 0, static_cast<size_t>(capW) * capH * 4);
        }
    } else {
        RECT dummy{};
        composeActiveClipIntoUlw(false, false, dummy, k0, tPhase, rx0, ry0, rw, rh, isPairStatic, userRate, redMotion);
        showingResizePreview = false;
        sharpReopenPending = false;
        hasRenderedOnce = true;
    }

    UiCommitFrame frame;
    frame.seq = capturedSeq;
    frame.widthPx = capW;
    frame.heightPx = capH;
    frame.hasPos = capHasPos;
    frame.dstX = capX;
    frame.dstY = capY;
    frame.opacityPct = capOpPct;
    frame.bgra.assign(ulwBits, ulwBits + static_cast<size_t>(capW) * capH);

    {
        std::lock_guard<std::mutex> lk(stateMtx);
        if (targetGeomSeq != capturedSeq) {
            ++staleResizeAborts;
            return;
        }
        awaitingUiCommitSeq = capturedSeq;
    }
    {
        std::lock_guard<std::mutex> ulk(uiCommitMtx);
        pendingUiCommit = std::move(frame);
        hasPendingUiCommit = true;
    }

    bool posted = (callbacks.onResizeFrameReady && callbacks.onResizeFrameReady(capturedSeq));
    if (!posted) {
        {
            std::lock_guard<std::mutex> ulk(uiCommitMtx);
            if (pendingUiCommit.seq == capturedSeq) hasPendingUiCommit = false;
        }
        std::lock_guard<std::mutex> lk(stateMtx);
        if (awaitingUiCommitSeq == capturedSeq) awaitingUiCommitSeq = 0;
        if (!IsWindow(hwnd)) appliedGeomSeq = std::max(appliedGeomSeq, capturedSeq);
    }
}

void D3DEngine::Impl::renderFrameAndPresent(bool advancing) {
    if (!activeClip || !hwnd) return;

    int opPct = 100;
    double userRate = 1.0;
    bool redMotion = false, cInside = false;
    float cU = 0.5f, cV = 0.5f;
    int probeW = 0, probeH = 0;
    uint64_t curTargetSeq = 0, curAppliedSeq = 0, curAwaitSeq = 0;
    int curTargetW = ulwW, curTargetH = ulwH;
    {
        std::lock_guard<std::mutex> lk(stateMtx);
        curTargetSeq = targetGeomSeq;
        curAppliedSeq = appliedGeomSeq;
        curAwaitSeq = awaitingUiCommitSeq;
        curTargetW = targetWidthPx;
        curTargetH = targetHeightPx;
        opPct = opacityPct;
        userRate = playbackRate;
        redMotion = reducedMotion;
        cInside = cursorInside;
        cU = cursorCanvasU;
        cV = cursorCanvasV;
        probeW = cursorProbeW;
        probeH = cursorProbeH;
    }

    // Never issue a background ULW while a UI-thread geometry commit is pending or dimensions disagree!
    if (curTargetSeq != curAppliedSeq || curAwaitSeq != 0 || curTargetW != ulwW || curTargetH != ulwH) {
        return;
    }

    double drawT0Us = NowMonotonicMs() * 1000.0;
    RECT drawRectWin{};
    uint32_t k0 = currKf;
    float tPhase = 0.0f;
    int rx0 = 0, ry0 = 0, rw = ulwW, rh = ulwH;
    bool isPairStatic = false;
    if (!composeActiveClipIntoUlw(advancing, true, drawRectWin, k0, tPhase, rx0, ry0, rw, rh, isPairStatic, userRate, redMotion)) {
        return;
    }

    if (cInside && probeW == ulwW && probeH == ulwH) {
        int px = std::clamp(static_cast<int>(std::lround(cU * ulwW)), 0, ulwW - 1);
        int py = std::clamp(static_cast<int>(std::lround(cV * ulwH)), 0, ulwH - 1);
        uint8_t aByte = static_cast<uint8_t>((ulwBits[py * ulwW + px] >> 24) & 0xFFu);
        if (aByte != lastHoverAlpha) {
            lastHoverAlpha = aByte;
            if (callbacks.onHoverAlphaReady) callbacks.onHoverAlphaReady(lastHoverAlpha);
        }
    }

    double presentT0Us = NowMonotonicMs() * 1000.0;
    double drawUs = std::max(0.0, presentT0Us - drawT0Us);
    ewmaDrawUs = (ewmaDrawUs <= 0.0) ? drawUs : (ewmaDrawUs * 0.92 + drawUs * 0.08);

    BYTE constAlpha = static_cast<BYTE>(std::clamp((opPct * 255 + 50) / 100, 0, 255));
    BLENDFUNCTION bf{AC_SRC_OVER, 0, constAlpha, AC_SRC_ALPHA};
    POINT ptSrc{0, 0};
    SIZE winSz{ulwW, ulwH};
    UPDATELAYEREDWINDOWINFO ulwi{};
    ulwi.cbSize = sizeof(ulwi);
    ulwi.hdcDst = ulwScreenDc;
    ulwi.pptDst = nullptr;  // Never touches window position during normal frames!
    ulwi.psize = &winSz;
    ulwi.hdcSrc = ulwMemDc;
    ulwi.pptSrc = &ptSrc;
    ulwi.pblend = &bf;
    ulwi.dwFlags = ULW_ALPHA;
    ulwi.prcDirty = (drawRectWin.right > drawRectWin.left && drawRectWin.bottom > drawRectWin.top &&
                     !(drawRectWin.left == 0 && drawRectWin.top == 0 && drawRectWin.right == ulwW && drawRectWin.bottom == ulwH))
                    ? &drawRectWin : nullptr;
    BOOL ulwOk = UpdateLayeredWindowIndirect(hwnd, &ulwi);
    double presUs = std::max(0.0, NowMonotonicMs() * 1000.0 - presentT0Us);
    ewmaPresentUs = (ewmaPresentUs <= 0.0) ? presUs : (ewmaPresentUs * 0.92 + presUs * 0.08);

    if (!ulwOk) {
        if (callbacks.onEdgeLog) {
            Json d = Json::object();
            d["err"] = static_cast<int64_t>(GetLastError());
            d["w"] = ulwW;
            d["h"] = ulwH;
            callbacks.onEdgeLog("ulw-present-failed", d);
        }
        return;
    }

    hasRenderedOnce = true;
    showingResizePreview = false;
    prevDrawnClip = activeClip;
    prevDrawnGen = activeGen;
    prevDrawnKf = k0;
    lastDrawnOpPct = opPct;
    if (activeCpuEntry && !isPairStatic && k0 < activeCpuEntry->kfs.size() && activeCpuEntry->kfs[k0].hasFlow &&
        activeCpuEntry->kfs[k0].dirtyRel.right > activeCpuEntry->kfs[k0].dirtyRel.left) {
        prevPairDirtyWin = RECT{rx0 + activeCpuEntry->kfs[k0].dirtyRel.left, ry0 + activeCpuEntry->kfs[k0].dirtyRel.top,
                                rx0 + activeCpuEntry->kfs[k0].dirtyRel.right, ry0 + activeCpuEntry->kfs[k0].dirtyRel.bottom};
    } else {
        prevPairDirtyWin = RECT{0, 0, 0, 0};
    }

    bool isStaticFrame = isPairStatic && !morphActive;
    if (isStaticFrame && advancing) {
        lastStaticClip = activeClip;
        lastStaticGen = activeGen;
        lastStaticKf = k0;
        lastStaticOp = opPct;
        lastStaticW = ulwW;
        lastStaticH = ulwH;
    } else {
        lastStaticClip = nullptr;
    }

    VisualBounds vb = pak->interpolateBounds(*activeClip, static_cast<uint16_t>(k0), tPhase);
    uint64_t tSeqSnap = 0, aSeqSnap = 0, abortSnap = 0;
    {
        std::lock_guard<std::mutex> lk(stateMtx);
        tSeqSnap = targetGeomSeq;
        aSeqSnap = appliedGeomSeq;
        abortSnap = staleResizeAborts;
    }
    {
        std::lock_guard<std::mutex> lk(statsMtx);
        stats.currentKeyframe = currKf;
        stats.interpT = tPhase;
        stats.visualBounds = vb;
        stats.hoverAlpha = lastHoverAlpha;
        stats.refreshHz = refreshHz;
        stats.deviceLostCount = deviceLostCount;
        stats.effectiveRate = userRate * activeClip->clipCorrectionRate;
        stats.hwDecodeFrames = hwDecodeFrames;
        stats.swFallbackFrames = swFallbackFrames;
        stats.avgDecodeUs = ewmaDecodeUs;
        stats.avgFlowUs = ewmaFlowUs;
        stats.avgDrawUs = ewmaDrawUs;
        stats.avgPresentUs = ewmaPresentUs;
        stats.avgWaitUs = ewmaWaitUs;
        stats.dirtyW = static_cast<int>(std::max<LONG>(0L, drawRectWin.right - drawRectWin.left));
        stats.dirtyH = static_cast<int>(std::max<LONG>(0L, drawRectWin.bottom - drawRectWin.top));
        stats.roiW = rw;
        stats.roiH = rh;
        stats.staticSkips = staticSkips;
        stats.targetGeomSeq = tSeqSnap;
        stats.appliedGeomSeq = aSeqSnap;
        stats.staleResizeAborts = abortSnap;
        stats.ulwWidth = ulwW;
        stats.ulwHeight = ulwH;
        if (advancing) ++stats.presentedFrames;
    }
}

void D3DEngine::Impl::renderLoop() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    std::string err;
    if (!initGraphics(err)) {
        if (callbacks.onEdgeLog) {
            Json d = Json::object();
            d["error"] = err;
            callbacks.onEdgeLog("d3d-init-failed", d);
        }
        return;
    }

    lastTickSec = NowMonotonicSec();
    bool renderedWhilePaused = false;
    uint64_t calmVBlankPhase = 0;

    while (!stopFlag.load()) {
        bool isPaused = false, isLocked = false, redMotion = false;
        int opPct = 100;
        double userRate = 1.0;
        uint64_t curTargetSeq = 0, curAppliedSeq = 0, curAwaitSeq = 0;
        int curW = 440, curH = 248;
        bool curHasPos = false;
        int curDstX = 0, curDstY = 0;
        int64_t lastChangeMs = 0;
        ClipRequest reqCopy;
        HintRequest hintCopy;
        {
            std::lock_guard<std::mutex> lk(stateMtx);
            isPaused = paused;
            isLocked = sessionLocked;
            redMotion = reducedMotion;
            opPct = opacityPct;
            userRate = playbackRate;
            curTargetSeq = targetGeomSeq;
            curAppliedSeq = appliedGeomSeq;
            curAwaitSeq = awaitingUiCommitSeq;
            curW = targetWidthPx;
            curH = targetHeightPx;
            curHasPos = pendingPosValid;
            curDstX = pendingPosX;
            curDstY = pendingPosY;
            lastChangeMs = lastTargetChangeMs;
            if (nextReq.pending) {
                reqCopy = std::move(nextReq);
                nextReq.pending = false;
            }
            if (hintReq.dirty) {
                hintCopy = hintReq;
                hintReq.dirty = false;
                activeHintEndMs = hintCopy.endMs;
            }
        }

        // Recover automatically on DXGI_ERROR_DEVICE_REMOVED / RESET
        if (device && FAILED(device->GetDeviceRemovedReason())) {
            ++deviceLostCount;
            if (callbacks.onEdgeLog) {
                Json d = Json::object();
                d["deviceLostCount"] = static_cast<int64_t>(deviceLostCount);
                callbacks.onEdgeLog("d3d-device-reset", d);
            }
            const ClipInfo* savedClip = activeClip;
            int savedGen = activeGen;
            std::string savedSrc = activeSource;
            releaseGraphics();
            std::string recErr;
            if (initGraphics(recErr)) {
                if (savedClip) {
                    openClipOnRenderThread(savedClip, savedGen, savedSrc, false, true);
                }
            } else {
                break;
            }
        }

        if (reqCopy.pending && pak) {
            const ClipInfo* target = pak->findClip(reqCopy.clipId);
            if (target) {
                showingResizePreview = false;
                sharpReopenPending = false;
                openClipOnRenderThread(target, reqCopy.generation, reqCopy.source, !reqCopy.manualRestart);
                renderedWhilePaused = false;
                lastTickSec = NowMonotonicSec();
            }
        } else if (!activeClip && pak && !pak->clips().empty()) {
            const ClipInfo* fallback = pak->findClip("待机呼吸休闲");
            if (!fallback) fallback = &pak->clips()[0];
            openClipOnRenderThread(fallback, 1, "automatic", false);
        }

        const bool geomDirty = (curTargetSeq != curAppliedSeq || curW != ulwW || curH != ulwH);
        if (curAwaitSeq != 0 && curAwaitSeq != curAppliedSeq) {
            WaitForSingleObject(wakeEvent, 30);
            lastTickSec = NowMonotonicSec();
            continue;
        }
        if (geomDirty) {
            renderAndPostGeomCommit(curTargetSeq, curW, curH, curHasPos, curDstX, curDstY, opPct, isLocked, userRate, redMotion);
            renderedWhilePaused = false;
            lastTickSec = NowMonotonicSec();
            continue;
        }

        int64_t nowMs = static_cast<int64_t>(NowMonotonicMs());
        if (sharpReopenPending && !isLocked && opPct > 0) {
            int64_t sinceChange = nowMs - lastChangeMs;
            if (sinceChange < 120) {
                DWORD remMs = static_cast<DWORD>(std::clamp<int64_t>(120 - sinceChange, 5, 35));
                WaitForSingleObject(wakeEvent, remMs);
                lastTickSec = NowMonotonicSec();
                continue;
            }
            sharpReopenPending = false;
            showingResizePreview = false;
            if (activeClip && (!activeCpuEntry || activeCpuEntry->winW != ulwW || activeCpuEntry->winH != ulwH)) {
                openClipOnRenderThread(activeClip, activeGen, activeSource, false, true);
            }
            hasRenderedOnce = false;
            renderedWhilePaused = false;
            lastStaticClip = nullptr;
            renderFrameAndPresent(false);
            lastTickSec = NowMonotonicSec();
            continue;
        }
        if (!isLocked && opPct > 0 && needsFullDrawOnUnlock) {
            needsFullDrawOnUnlock = false;
            renderedWhilePaused = false;
            lastStaticClip = nullptr;
            hasRenderedOnce = false;
        }
        if (hintCopy.dirty) {
            if (!hintCopy.textUtf8.empty() && activeHintEndMs > nowMs) {
                updateHintSurface(hintCopy.textUtf8, 1.0f);
            } else {
                updateHintSurface("", 0.0f);
                activeHintEndMs = 0;
            }
        } else if (hintVisible && activeHintEndMs > 0 && nowMs >= activeHintEndMs) {
            updateHintSurface("", 0.0f);
            activeHintEndMs = 0;
        }

        if (isLocked || opPct <= 0) {
            if (opPct <= 0 && (!renderedWhilePaused || lastDrawnOpPct != opPct)) {
                renderFrameAndPresent(false);
                renderedWhilePaused = true;
            }
            WaitForSingleObject(wakeEvent, INFINITE);
            lastTickSec = NowMonotonicSec();
            continue;
        }

        if (isPaused) {
            if (!renderedWhilePaused || reqCopy.pending || hintClearedDirty || lastDrawnOpPct != opPct || sharpReopenPending) {
                renderFrameAndPresent(false);
                renderedWhilePaused = true;
            }
            DWORD pausedWait = (hintVisible && activeHintEndMs > nowMs)
                ? static_cast<DWORD>(std::clamp<int64_t>(activeHintEndMs - nowMs, 20, 60000))
                : INFINITE;
            WaitForSingleObject(wakeEvent, pausedWait);
            lastTickSec = NowMonotonicSec();
            continue;
        }
        renderedWhilePaused = false;

        const PakKeyframeDisk* curMetaWait = (activeClip && currKf < activeClip->keyframeCount)
            ? pak->keyframe(activeClip->firstKeyframeIdx + currKf) : nullptr;
        bool cacheStatic = (activeCpuEntry && currKf < activeCpuEntry->kfs.size() &&
                            activeCpuEntry->kfs[currKf].hasFlow &&
                            activeCpuEntry->kfs[currKf].dirtyRel.right <= activeCpuEntry->kfs[currKf].dirtyRel.left);
        bool staticReadySkip = (!sharpReopenPending && activeClip && !morphActive && !hintClearedDirty &&
                                ((curMetaWait && (curMetaWait->flowFlags & kFlowStaticPair) != 0u) || cacheStatic) &&
                                lastStaticClip == activeClip && lastStaticGen == activeGen &&
                                lastStaticKf == currKf && lastStaticOp == opPct &&
                                lastStaticW == curW && lastStaticH == curH);

        double wt0Us = NowMonotonicMs() * 1000.0;
        if (staticReadySkip) {
            uint32_t nxtKf = std::min<uint32_t>(currKf + 1u, activeClip->keyframeCount > 0 ? activeClip->keyframeCount - 1u : 0u);
            const PakKeyframeDisk* nxtM = pak->keyframe(activeClip->firstKeyframeIdx + nxtKf);
            double effR = std::clamp(userRate, 0.5, 2.0) * std::clamp(static_cast<double>(activeClip->clipCorrectionRate), 0.5, 3.0);
            double nextSec = (nxtM && nxtKf > currKf) ? static_cast<double>(nxtM->timestampSec) : activeClip->durationSec;
            DWORD msWait = static_cast<DWORD>(std::clamp(((nextSec - clipTimeSec) / std::max(0.1, effR)) * 1000.0, 2.0, 120.0));
            WaitForSingleObject(wakeEvent, msWait);
            double wUs = std::max(0.0, NowMonotonicMs() * 1000.0 - wt0Us);
            ewmaWaitUs = (ewmaWaitUs <= 0.0) ? wUs : (ewmaWaitUs * 0.92 + wUs * 0.08);
            if (stopFlag.load()) break;
            ++staticSkips;

            double nowSec = NowMonotonicSec();
            double dt = std::clamp(nowSec - lastTickSec, 0.0, 0.15);
            lastTickSec = nowSec;
            clipTimeSec += dt * effR;
            uint32_t kfCount = activeClip->keyframeCount;
            bool needDraw = hintClearedDirty;
            while (currKf + 1 < kfCount) {
                const PakKeyframeDisk* nxt = pak->keyframe(activeClip->firstKeyframeIdx + currKf + 1);
                if (!nxt || clipTimeSec < static_cast<double>(nxt->timestampSec)) break;
                ++currKf;
                needDraw = true;
                if (currKf + 1 < kfCount) {
                    if (!decodeKeyframeIntoSlot(currKf)) break;
                    if (!decodeKeyframeIntoSlot(currKf + 1)) break;
                    const PakKeyframeDisk* curMeta = pak->keyframe(activeClip->firstKeyframeIdx + currKf);
                    computeOpticalFlowForPair(currKf, currKf + 1, curMeta && (curMeta->flowFlags & kFlowStaticPair));
                }
            }
            if (clipTimeSec >= activeClip->durationSec || (kfCount > 1 && currKf + 1 >= kfCount)) {
                if (activeCpuEntry && !activeCpuEntry->allCached && currKf + 1 < kfCount) {
                    while (currKf + 1 < kfCount) {
                        if (!decodeKeyframeIntoSlot(currKf) || !decodeKeyframeIntoSlot(currKf + 1)) break;
                        const PakKeyframeDisk* curMeta = pak->keyframe(activeClip->firstKeyframeIdx + currKf);
                        computeOpticalFlowForPair(currKf, currKf + 1, curMeta && (curMeta->flowFlags & kFlowStaticPair));
                        ++currKf;
                    }
                }
                ++clipLoopCount;
                if (callbacks.onClipEvent) callbacks.onClipEvent(activeClip->id, activeGen, activeSource, true);
                bool hasNewReq = false;
                { std::lock_guard<std::mutex> lk(stateMtx); hasNewReq = nextReq.pending; }
                if (!hasNewReq) openClipOnRenderThread(activeClip, activeGen, activeSource, true);
                needDraw = true;
            }
            if (needDraw) renderFrameAndPresent(true);
            continue;
        }

        if (auto waitClockFn = getDCompWaitForCompositorClock()) {
            waitClockFn(1, &wakeEvent, 250);
        } else {
            DWORD fallMs = static_cast<DWORD>(std::clamp(1000.0 / std::max(24.0, refreshHz), 2.0, 42.0));
            WaitForSingleObject(wakeEvent, fallMs);
        }
        double wUs = std::max(0.0, NowMonotonicMs() * 1000.0 - wt0Us);
        ewmaWaitUs = (ewmaWaitUs <= 0.0) ? wUs : (ewmaWaitUs * 0.92 + wUs * 0.08);
        if (stopFlag.load()) break;

        double nowSec = NowMonotonicSec();
        double minFramePeriod = 0.90 / std::max(60.0, refreshHz);
        bool wokenForGeom = false;
        {
            std::lock_guard<std::mutex> lk(stateMtx);
            wokenForGeom = (targetGeomSeq != appliedGeomSeq || targetWidthPx != ulwW || targetHeightPx != ulwH);
        }
        if (hasRenderedOnce && prevDrawnClip == activeClip && !morphActive && !hintClearedDirty &&
            !wokenForGeom && !sharpReopenPending && (nowSec - lastTickSec) < minFramePeriod) {
            continue;
        }
        double dt = std::clamp(nowSec - lastTickSec, 0.0, 0.12);
        lastTickSec = nowSec;
        uint32_t oldKfWait = currKf;
        bool clipRestarted = false;

        if (activeClip) {
            double effRate = std::clamp(userRate, 0.5, 2.0) * std::clamp(static_cast<double>(activeClip->clipCorrectionRate), 0.5, 3.0);
            clipTimeSec += dt * effRate;
            if (morphActive) {
                morphElapsedSec += dt;
                if (morphElapsedSec >= morphDurationSec) morphActive = false;
            }

            // Advance across keyframe milestones & step decode 1 ahead
            uint32_t kfCount = activeClip->keyframeCount;
            if (kfCount > 1) {
                while (currKf + 1 < kfCount) {
                    const PakKeyframeDisk* nxt = pak->keyframe(activeClip->firstKeyframeIdx + currKf + 1);
                    if (!nxt || clipTimeSec < static_cast<double>(nxt->timestampSec)) break;
                    ++currKf;
                    if (currKf + 1 < kfCount) {
                        if (!decodeKeyframeIntoSlot(currKf)) break;
                        if (!decodeKeyframeIntoSlot(currKf + 1)) break;
                        const PakKeyframeDisk* curMeta = pak->keyframe(activeClip->firstKeyframeIdx + currKf);
                        computeOpticalFlowForPair(currKf, currKf + 1, curMeta && (curMeta->flowFlags & kFlowStaticPair));
                    }
                }
                if (clipTimeSec >= activeClip->durationSec || currKf + 1 >= kfCount) {
                    if (activeCpuEntry && !activeCpuEntry->allCached && currKf + 1 < kfCount) {
                        while (currKf + 1 < kfCount) {
                            if (!decodeKeyframeIntoSlot(currKf) || !decodeKeyframeIntoSlot(currKf + 1)) break;
                            const PakKeyframeDisk* curMeta = pak->keyframe(activeClip->firstKeyframeIdx + currKf);
                            computeOpticalFlowForPair(currKf, currKf + 1, curMeta && (curMeta->flowFlags & kFlowStaticPair));
                            ++currKf;
                        }
                    }
                    ++clipLoopCount;
                    if (callbacks.onClipEvent) {
                        callbacks.onClipEvent(activeClip->id, activeGen, activeSource, true);
                    }
                    // Check if a next clip arrived synchronously; otherwise seamlessly loop current clip!
                    bool hasNewReq = false;
                    {
                        std::lock_guard<std::mutex> lk(stateMtx);
                        hasNewReq = nextReq.pending;
                    }
                    if (!hasNewReq) {
                        openClipOnRenderThread(activeClip, activeGen, activeSource, true);
                        clipRestarted = true;
                    }
                }
            } else if (clipTimeSec >= activeClip->durationSec) {
                ++clipLoopCount;
                if (callbacks.onClipEvent) {
                    callbacks.onClipEvent(activeClip->id, activeGen, activeSource, true);
                }
                bool hasNewReq = false;
                {
                    std::lock_guard<std::mutex> lk(stateMtx);
                    hasNewReq = nextReq.pending;
                }
                if (!hasNewReq) {
                    openClipOnRenderThread(activeClip, activeGen, activeSource, true);
                    clipRestarted = true;
                }
            }
        }

        if (activeClip && activeCpuEntry && activeCpuEntry->allCached && !clipRestarted &&
            !sharpReopenPending && currKf == oldKfWait && !morphActive && !hintVisible && !hintClearedDirty &&
            prevDrawnClip == activeClip) {
            const PakKeyframeDisk* curM = (currKf < activeClip->keyframeCount)
                ? pak->keyframe(activeClip->firstKeyframeIdx + currKf) : nullptr;
            int dPct = (currKf < activeCpuEntry->kfs.size()) ? activeCpuEntry->kfs[currKf].dirtyTilePct : 100;
            bool isMicroSceneCut = (curM && (curM->flowFlags & kFlowSceneCutFuse) != 0);
            if (!isMicroSceneCut && dPct <= 45) {
                int calmDiv = 1;
                if (dPct <= 25) {
                    calmDiv = (refreshHz >= 175.0) ? 4 : ((refreshHz >= 90.0) ? 3 : 2);
                } else {
                    calmDiv = (refreshHz >= 175.0) ? 3 : ((refreshHz >= 90.0) ? 2 : 1);
                }
                if (calmDiv > 1 && ((++calmVBlankPhase) % static_cast<uint64_t>(calmDiv)) != 0ULL) {
                    ++staticSkips;
                    continue;
                }
            }
        }

        renderFrameAndPresent(true);
    }

    releaseGraphics();
}

D3DEngine::~D3DEngine() {
    stop();
}

bool D3DEngine::start(HWND hwnd, const PakArchive* pak, RenderCallbacks cb, std::string& errOut) {
    stop();
    if (!hwnd || !pak) {
        errOut = "invalid hwnd or pak";
        return false;
    }
    impl_ = new Impl();
    impl_->hwnd = hwnd;
    impl_->pak = pak;
    impl_->callbacks = std::move(cb);
    RECT rcInit{};
    if (GetWindowRect(hwnd, &rcInit)) {
        impl_->targetWidthPx = std::max<int>(64, rcInit.right - rcInit.left);
        impl_->targetHeightPx = std::max<int>(48, rcInit.bottom - rcInit.top);
    }
    impl_->targetGeomSeq = 1;
    impl_->appliedGeomSeq = 1;
    impl_->wakeEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    impl_->renderThread = std::thread([this]() { impl_->renderLoop(); });
    return true;
}

void D3DEngine::stop() {
    if (!impl_) return;
    impl_->stopFlag.store(true);
    if (impl_->wakeEvent) SetEvent(impl_->wakeEvent);
    if (impl_->renderThread.joinable()) impl_->renderThread.join();
    if (impl_->wakeEvent) CloseHandle(impl_->wakeEvent);
    delete impl_;
    impl_ = nullptr;
}

void D3DEngine::setWindowCanvasSize(int widthPx, int heightPx, float dpiScale) {
    setWindowCanvasTarget(widthPx, heightPx, dpiScale, false, 0, 0);
}

void D3DEngine::setWindowCanvasTarget(int widthPx, int heightPx, float dpiScale, bool hasTargetPos, int dstX, int dstY) {
    if (!impl_) return;
    int w = std::max(64, widthPx);
    int h = std::max(48, heightPx);
    {
        std::lock_guard<std::mutex> lk(impl_->stateMtx);
        bool changed = (w != impl_->targetWidthPx || h != impl_->targetHeightPx ||
                        (hasTargetPos && (!impl_->pendingPosValid || dstX != impl_->pendingPosX || dstY != impl_->pendingPosY)));
        impl_->dpiScale = dpiScale;
        if (changed) {
            ++impl_->targetGeomSeq;
            impl_->targetWidthPx = w;
            impl_->targetHeightPx = h;
            impl_->pendingPosValid = hasTargetPos;
            impl_->pendingPosX = dstX;
            impl_->pendingPosY = dstY;
            impl_->lastTargetChangeMs = static_cast<int64_t>(NowMonotonicMs());
            impl_->uiCommitFailStreak = 0;
        }
    }
    SetEvent(impl_->wakeEvent);
}

void D3DEngine::cancelPendingResizePosition() {
    if (!impl_) return;
    bool wake = false;
    {
        std::lock_guard<std::mutex> lk(impl_->stateMtx);
        if (impl_->pendingPosValid) {
            impl_->pendingPosValid = false;
            ++impl_->targetGeomSeq;
            wake = true;
        }
    }
    if (wake) SetEvent(impl_->wakeEvent);
}

bool D3DEngine::takePendingUiCommit(uint64_t seq, UiCommitFrame& outFrame) {
    if (!impl_) return false;
    std::lock_guard<std::mutex> ulk(impl_->uiCommitMtx);
    if (!impl_->hasPendingUiCommit || impl_->pendingUiCommit.seq != seq) return false;
    outFrame = std::move(impl_->pendingUiCommit);
    impl_->hasPendingUiCommit = false;
    return true;
}

void D3DEngine::ackUiGeomCommit(uint64_t seq, bool applied) {
    if (!impl_) return;
    {
        std::lock_guard<std::mutex> lk(impl_->stateMtx);
        if (seq >= impl_->appliedGeomSeq) {
            if (applied) {
                impl_->appliedGeomSeq = seq;
                impl_->uiCommitFailStreak = 0;
            } else {
                ++impl_->uiCommitFailStreak;
                if (!IsWindow(impl_->hwnd) || impl_->uiCommitFailStreak >= 3) {
                    impl_->appliedGeomSeq = std::max(impl_->appliedGeomSeq, seq);
                }
            }
        }
        if (impl_->awaitingUiCommitSeq == seq) impl_->awaitingUiCommitSeq = 0;
    }
    SetEvent(impl_->wakeEvent);
}

void D3DEngine::setOpacity(int opacityPct) {
    if (!impl_) return;
    {
        std::lock_guard<std::mutex> lk(impl_->stateMtx);
        impl_->opacityPct = std::clamp(opacityPct, 0, 100);
    }
    SetEvent(impl_->wakeEvent);
}

void D3DEngine::setPlaybackRate(double rate) {
    if (!impl_) return;
    std::lock_guard<std::mutex> lk(impl_->stateMtx);
    impl_->playbackRate = std::clamp(rate, 0.5, 2.0);
}

void D3DEngine::setPaused(bool paused) {
    if (!impl_) return;
    {
        std::lock_guard<std::mutex> lk(impl_->stateMtx);
        impl_->paused = paused;
    }
    SetEvent(impl_->wakeEvent);
}

void D3DEngine::setSessionLocked(bool locked) {
    if (!impl_) return;
    {
        std::lock_guard<std::mutex> lk(impl_->stateMtx);
        impl_->sessionLocked = locked;
    }
    SetEvent(impl_->wakeEvent);
}

void D3DEngine::setReducedMotion(bool reduced) {
    if (!impl_) return;
    std::lock_guard<std::mutex> lk(impl_->stateMtx);
    impl_->reducedMotion = reduced;
}

void D3DEngine::setCursorProbeNorm(bool inside, float canvasU, float canvasV, int probeW, int probeH) {
    if (!impl_) return;
    std::lock_guard<std::mutex> lk(impl_->stateMtx);
    impl_->cursorInside = inside;
    impl_->cursorCanvasU = canvasU;
    impl_->cursorCanvasV = canvasV;
    impl_->cursorProbeW = probeW;
    impl_->cursorProbeH = probeH;
}

void D3DEngine::showHint(const std::string& textUtf8, int durationMs) {
    if (!impl_) return;
    {
        std::lock_guard<std::mutex> lk(impl_->stateMtx);
        impl_->hintReq.dirty = true;
        impl_->hintReq.textUtf8 = textUtf8;
        impl_->hintReq.endMs = static_cast<int64_t>(NowMonotonicMs()) + std::max(200, durationMs);
    }
    SetEvent(impl_->wakeEvent);
}

void D3DEngine::requestClip(const std::string& clipId, const std::string& source, int generation, bool manualRestart) {
    if (!impl_) return;
    {
        std::lock_guard<std::mutex> lk(impl_->stateMtx);
        impl_->nextReq.pending = true;
        impl_->nextReq.clipId = clipId;
        impl_->nextReq.source = source;
        impl_->nextReq.generation = generation;
        impl_->nextReq.manualRestart = manualRestart;
    }
    SetEvent(impl_->wakeEvent);
}

void D3DEngine::refreshDisplayTopology() {
    if (!impl_) return;
    impl_->displayDirty.store(true);
    SetEvent(impl_->wakeEvent);
}

RenderStatsSnapshot D3DEngine::snapshotStats() const {
    if (!impl_) return RenderStatsSnapshot{};
    RenderStatsSnapshot out;
    {
        std::lock_guard<std::mutex> lk(impl_->statsMtx);
        out = impl_->stats;
    }
    {
        std::lock_guard<std::mutex> slk(impl_->stateMtx);
        out.targetGeomSeq = impl_->targetGeomSeq;
        out.appliedGeomSeq = impl_->appliedGeomSeq;
        out.staleResizeAborts = impl_->staleResizeAborts;
    }
    return out;
}

namespace {

bool writeRgbaBmpFile(const std::wstring& path, uint32_t w, uint32_t h, const uint8_t* bgraTopDown) {
    if (w == 0 || h == 0 || !bgraTopDown) return false;
#pragma pack(push, 1)
    struct BmpHdr {
        uint16_t bfType = 0x4D42;
        uint32_t bfSize = 0;
        uint16_t bfReserved1 = 0;
        uint16_t bfReserved2 = 0;
        uint32_t bfOffBits = 54;
        uint32_t biSize = 40;
        int32_t biWidth = 0;
        int32_t biHeight = 0;
        uint16_t biPlanes = 1;
        uint16_t biBitCount = 32;
        uint32_t biCompression = 0;
        uint32_t biSizeImage = 0;
        int32_t biXPelsPerMeter = 2835;
        int32_t biYPelsPerMeter = 2835;
        uint32_t biClrUsed = 0;
        uint32_t biClrImportant = 0;
    } hdr{};
#pragma pack(pop)
    uint32_t imgBytes = w * h * 4;
    hdr.bfSize = 54 + imgBytes;
    hdr.biWidth = static_cast<int32_t>(w);
    hdr.biHeight = -static_cast<int32_t>(h);  // top-down
    hdr.biSizeImage = imgBytes;

    std::string out(54 + imgBytes, '\0');
    memcpy(out.data(), &hdr, 54);
    memcpy(out.data() + 54, bgraTopDown, imgBytes);
    return WriteFileAtomic(path, out.data(), out.size());
}

void compositePremultOver(uint8_t* dstBgra, const uint8_t* srcPreMultBgra, uint32_t count, uint8_t bgR, uint8_t bgG, uint8_t bgB) {
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t b = srcPreMultBgra[i * 4 + 0];
        const uint8_t g = srcPreMultBgra[i * 4 + 1];
        const uint8_t r = srcPreMultBgra[i * 4 + 2];
        const uint8_t a = srcPreMultBgra[i * 4 + 3];
        uint32_t invA = 255u - a;
        dstBgra[i * 4 + 0] = static_cast<uint8_t>(std::min<uint32_t>(255u, b + (bgB * invA + 127u) / 255u));
        dstBgra[i * 4 + 1] = static_cast<uint8_t>(std::min<uint32_t>(255u, g + (bgG * invA + 127u) / 255u));
        dstBgra[i * 4 + 2] = static_cast<uint8_t>(std::min<uint32_t>(255u, r + (bgR * invA + 127u) / 255u));
        dstBgra[i * 4 + 3] = 255u;
    }
}

}  // namespace

bool D3DEngine::renderClipSamplesToDisk(
    const PakArchive& pak, const std::string& clipId, const std::wstring& outDir,
    int outW, int outH, std::string& errOut, int targetKfOverride) {
    auto recordErr = [&](const std::string& msg) -> bool {
        errOut = msg;
        std::wstring ep = outDir + L"\\verify_error.txt";
        HANDLE hf = CreateFileW(ep.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hf != INVALID_HANDLE_VALUE) {
            DWORD w = 0;
            WriteFile(hf, msg.data(), static_cast<DWORD>(msg.size()), &w, nullptr);
            CloseHandle(hf);
        }
        return false;
    };
    const ClipInfo* clip = pak.findClip(clipId);
    if (!clip) return recordErr("clip not found: " + clipId);
    EnsureDirectoryTree(outDir);

    Impl eng;
    eng.pak = &pak;
    std::string cbErr;
    eng.callbacks.onClipFailed = [&](const std::string&, const std::string& e) { cbErr = e; };
    if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) return recordErr("MFStartup failed");
    eng.mfStarted = true;
    static const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, 2, D3D11_SDK_VERSION,
                                 eng.device.ReleaseAndGetAddressOf(), nullptr, eng.ctx.ReleaseAndGetAddressOf()))) {
        eng.releaseGraphics();
        return recordErr("D3D11CreateDevice failed");
    }
    ComPtr<ID3D10Multithread> mt;
    if (SUCCEEDED(eng.device.As(&mt)) && mt) mt->SetMultithreadProtected(TRUE);
    if (SUCCEEDED(MFCreateDXGIDeviceManager(&eng.mfResetToken, eng.dxgiMgr.ReleaseAndGetAddressOf())) && eng.dxgiMgr) {
        eng.dxgiMgr->ResetDevice(eng.device.Get(), eng.mfResetToken);
    }

    auto makeCb = [&](UINT sz, ComPtr<ID3D11Buffer>& out) {
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = ((sz + 15u) / 16u) * 16u;
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        return SUCCEEDED(eng.device->CreateBuffer(&bd, nullptr, out.ReleaseAndGetAddressOf()));
    };
    if (FAILED(eng.device->CreateComputeShader(g_CS_UnpackFrame, sizeof(g_CS_UnpackFrame), nullptr, eng.csUnpack.ReleaseAndGetAddressOf())) ||
        FAILED(eng.device->CreateComputeShader(g_CS_DownsampleGuide, sizeof(g_CS_DownsampleGuide), nullptr, eng.csDownsample.ReleaseAndGetAddressOf())) ||
        FAILED(eng.device->CreateComputeShader(g_CS_FlowPyramidLevel, sizeof(g_CS_FlowPyramidLevel), nullptr, eng.csFlowLevel.ReleaseAndGetAddressOf())) ||
        FAILED(eng.device->CreateComputeShader(g_CS_FlowBilateralFilter, sizeof(g_CS_FlowBilateralFilter), nullptr, eng.csFlowSmooth.ReleaseAndGetAddressOf())) ||
        FAILED(eng.device->CreateVertexShader(g_VS_FullscreenQuad, sizeof(g_VS_FullscreenQuad), nullptr, eng.vsQuad.ReleaseAndGetAddressOf())) ||
        FAILED(eng.device->CreatePixelShader(g_PS_InterpolateComposite, sizeof(g_PS_InterpolateComposite), nullptr, eng.psComposite.ReleaseAndGetAddressOf())) ||
        !makeCb(sizeof(CbUnpackData), eng.cbUnpack) || !makeCb(sizeof(CbDownsampleData), eng.cbDown) ||
        !makeCb(sizeof(CbFlowData), eng.cbFlow) || !makeCb(sizeof(CbCompositeData), eng.cbComp)) {
        eng.releaseGraphics();
        return recordErr("shader/cb init failed");
    }

    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    eng.device->CreateSamplerState(&sd, eng.sampLinear.ReleaseAndGetAddressOf());
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    eng.device->CreateSamplerState(&sd, eng.sampPoint.ReleaseAndGetAddressOf());

    D3D11_BLEND_DESC bld{};
    bld.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    eng.device->CreateBlendState(&bld, eng.blendOpaquePreMult.ReleaseAndGetAddressOf());

    eng.targetWidthPx = outW;
    eng.targetHeightPx = outH;
    if (!eng.openClipOnRenderThread(clip, 1, "verify", false)) {
        eng.releaseGraphics();
        return recordErr(cbErr.empty() ? "openClipOnRenderThread failed" : ("openClipOnRenderThread failed: " + cbErr));
    }

    // Advance to target keyframe (or ~25% into the clip) using the exact production AVX2/Flow path!
    uint32_t targetKf = 0u;
    if (clip->keyframeCount >= 2u) {
        if (targetKfOverride >= 0) {
            targetKf = std::min<uint32_t>(static_cast<uint32_t>(targetKfOverride), clip->keyframeCount - 2u);
        } else {
            targetKf = (clip->keyframeCount > 4) ? std::min<uint32_t>(clip->keyframeCount - 2u, clip->keyframeCount / 4u) : 0u;
        }
    }
    for (uint32_t k = 1; k <= targetKf; ++k) {
        if (!eng.decodeKeyframeIntoSlot(k)) break;
        if (!eng.decodeKeyframeIntoSlot(k + 1u)) break;
        const PakKeyframeDisk* cm = pak.keyframe(clip->firstKeyframeIdx + k);
        eng.computeOpticalFlowForPair(k, k + 1u, cm && (cm->flowFlags & kFlowStaticPair));
        eng.currKf = k;
    }

    uint32_t k0 = eng.currKf;
    uint32_t k1 = std::min<uint32_t>(k0 + 1u, clip->keyframeCount > 0 ? clip->keyframeCount - 1u : 0u);
    if (!eng.activeCpuEntry || k0 >= eng.activeCpuEntry->kfs.size() || !eng.activeCpuEntry->kfs[k0].hasRgba) {
        eng.releaseGraphics();
        errOut = "verified keyframe cache missing";
        return false;
    }
    const auto& ck0 = eng.activeCpuEntry->kfs[k0];
    const auto& ck1 = (k1 < eng.activeCpuEntry->kfs.size() && eng.activeCpuEntry->kfs[k1].hasRgba)
        ? eng.activeCpuEntry->kfs[k1] : ck0;
    const PakKeyframeDisk* m0 = pak.keyframe(clip->firstKeyframeIdx + k0);
    int rx0 = eng.activeCpuEntry->rx0, ry0 = eng.activeCpuEntry->ry0;
    int rw = eng.activeCpuEntry->rw, rh = eng.activeCpuEntry->rh;
    int tw = eng.activeCpuEntry->tw, th = eng.activeCpuEntry->th;
    bool isPairStatic = (m0 && (m0->flowFlags & kFlowStaticPair) != 0u);
    const int16_t* flowPtr = (!isPairStatic && ck0.hasFlow && !ck0.tileFlow.empty()) ? ck0.tileFlow.data() : nullptr;
    bool avx2Ok = cpuSupportsAvx2();

    static const float ts[4] = {0.0f, 0.25f, 0.50f, 0.75f};
    std::vector<uint32_t> simCanvas(static_cast<size_t>(outW) * outH, 0);
    std::vector<uint8_t> compBuf(static_cast<size_t>(outW) * outH * 4);
    std::wstring baseW = outDir + L"\\" + Utf8ToWide(clipId);
    for (int ti = 0; ti < 4; ++ti) {
        std::fill(simCanvas.begin(), simCanvas.end(), 0u);
        int t256 = static_cast<int>(std::lround(ts[ti] * 256.0f));
        for (int y = 0; y < rh; ++y) {
            const uint8_t* trow = (!ck0.tileDirty.empty()) ? (ck0.tileDirty.data() + (y >> 2) * tw) : nullptr;
            uint32_t* dst = simCanvas.data() + (ry0 + y) * outW + rx0;
            if (isPairStatic || t256 == 0) {
                memcpy(dst, ck0.bgra.data() + y * rw, static_cast<size_t>(rw) * 4);
            } else if (avx2Ok) {
                renderTileFlowAvx2Row(ck0.bgra.data(), ck1.bgra.data(), flowPtr, tw, th, trow, dst, y, rw, rh, 0, rw, t256, isPairStatic, true);
            } else {
                renderTileFlowScalarRow(ck0.bgra.data(), ck1.bgra.data(), flowPtr, tw, th, trow, dst, y, rw, rh, 0, rw, t256, isPairStatic, true);
            }
        }
        const uint8_t* rawBytes = reinterpret_cast<const uint8_t*>(simCanvas.data());
        wchar_t tag[32]{};
        swprintf_s(tag, L"_t%02d", static_cast<int>(ts[ti] * 100.0f));
        writeRgbaBmpFile(baseW + tag + L"_raw.bmp", outW, outH, rawBytes);
        if (ti == 0 || ti == 2) {
            compositePremultOver(compBuf.data(), rawBytes, static_cast<uint32_t>(outW * outH), 20, 24, 32);
            writeRgbaBmpFile(baseW + tag + L"_dark.bmp", outW, outH, compBuf.data());
            compositePremultOver(compBuf.data(), rawBytes, static_cast<uint32_t>(outW * outH), 245, 247, 250);
            writeRgbaBmpFile(baseW + tag + L"_light.bmp", outW, outH, compBuf.data());
        }
    }

    eng.releaseGraphics();
    return true;
}

}  // namespace ff
