// FatFishPet GPU Animation Pipeline Shaders (SM 5.0, precompiled via fxc.exe)
// Entrypoints:
//   CS_UnpackFrame
//   CS_DownsampleGuide
//   CS_FlowPyramidLevel
//   CS_FlowBilateralFilter
//   CS_HitSample
//   VS_FullscreenQuad
//   PS_InterpolateComposite

SamplerState sampLinear : register(s0);
SamplerState sampPoint  : register(s1);

// ---------------------------------------------------------------------------
// 1. CS_UnpackFrame: NVDEC P010 RGB + NV12 1:1/legacy Alpha -> Premultiplied RGBA16F + Guide0 (Luma, Alpha)
// ---------------------------------------------------------------------------
cbuffer CbUnpack : register(b0) {
    uint u_rgbW;
    uint u_rgbH;
    uint u_alphaW;
    uint u_alphaH;
    uint u_texRgbW;
    uint u_texRgbH;
    uint u_texAlphaW;
    uint u_texAlphaH;
    float u_is10BitRgb;
    float u_is10BitAlpha;
    float u_pad1;
    float u_pad2;
};

Texture2D<float>  texRgbY    : register(t0);
Texture2D<float2> texRgbUV   : register(t1);
Texture2D<float>  texAlphaY  : register(t2);
RWTexture2D<float4> rwFrameOut : register(u0);
RWTexture2D<float2> rwGuideOut : register(u1);

[numthreads(8, 8, 1)]
void CS_UnpackFrame(uint3 tid : SV_DispatchThreadID) {
    if (tid.x >= u_rgbW || tid.y >= u_rgbH) return;

    // Strict active-aperture sampling (avoids NVDEC 16px alignment garbage borders)
    bool sameResAlpha = (u_alphaW == u_rgbW && u_alphaH == u_rgbH);
    float rawY;
    float2 rawUV;
    float2 uvRgb = (float2(tid.xy) + 0.5) / float2(max(u_texRgbW, 1u), max(u_texRgbH, 1u));
    float2 uvRgbMax = float2(float(u_rgbW) - 0.5, float(u_rgbH) - 0.5) / float2(max(u_texRgbW, 1u), max(u_texRgbH, 1u));
    uvRgb = clamp(uvRgb, float2(0.0, 0.0), uvRgbMax);
    if (sameResAlpha) {
        int2 rCoord = int2(min(tid.x, max(u_texRgbW, 1u) - 1u), min(tid.y, max(u_texRgbH, 1u) - 1u));
        rawY = texRgbY.Load(int3(rCoord, 0));
    } else {
        rawY = texRgbY.SampleLevel(sampLinear, uvRgb, 0);
    }
    float2 uvChromaMax = float2(max(1.0, float(u_rgbW) - 1.0), max(1.0, float(u_rgbH) - 1.0)) / float2(max(u_texRgbW, 1u), max(u_texRgbH, 1u));
    float2 uvChroma = clamp(uvRgb, float2(0.0, 0.0), uvChromaMax);
    rawUV = texRgbUV.SampleLevel(sampLinear, uvChroma, 0);

    // BT.709 TV range (10-bit P010 MSB-aligned in R16_UNORM or 8-bit NV12)
    float yOff = (u_is10BitRgb > 0.5) ? (4096.0 / 65535.0) : (16.0 / 255.0);
    float uvCenter = (u_is10BitRgb > 0.5) ? (32768.0 / 65535.0) : (128.0 / 255.0);
    float yScale = (u_is10BitRgb > 0.5) ? (65535.0 / 56064.0) : (255.0 / 219.0);
    float uvScale = (u_is10BitRgb > 0.5) ? (65535.0 / 57344.0) : (255.0 / 224.0);

    float y = saturate((rawY - yOff) * yScale);
    float u = (rawUV.x - uvCenter) * uvScale;
    float v = (rawUV.y - uvCenter) * uvScale;

    float3 rgb;
    rgb.r = y + 1.5748 * v;
    rgb.g = y - 0.187324 * u - 0.468124 * v;
    rgb.b = y + 1.8556 * u;
    rgb = saturate(rgb);

    // Alpha track: 8-bit NV12 (1:1 exact Load when matching RGB size, clamped bilinear for legacy half-res)
    float rawA;
    if (sameResAlpha) {
        int2 aCoord = int2(min(tid.x, max(u_texAlphaW, 1u) - 1u), min(tid.y, max(u_texAlphaH, 1u) - 1u));
        rawA = texAlphaY.Load(int3(aCoord, 0));
    } else {
        float2 normPos = (float2(tid.xy) + 0.5) / float2(max(u_rgbW, 1u), max(u_rgbH, 1u));
        float2 uvAlp = normPos * float2(float(u_alphaW) / float(max(u_texAlphaW, 1u)),
                                        float(u_alphaH) / float(max(u_texAlphaH, 1u)));
        float2 uvAlpMax = float2(float(u_alphaW) - 0.5, float(u_alphaH) - 0.5) / float2(max(u_texAlphaW, 1u), max(u_texAlphaH, 1u));
        uvAlp = clamp(uvAlp, float2(0.0, 0.0), uvAlpMax);
        rawA = texAlphaY.SampleLevel(sampLinear, uvAlp, 0);
    }
    float aOff = (u_is10BitAlpha > 0.5) ? (4096.0 / 65535.0) : (16.0 / 255.0);
    float aScale = (u_is10BitAlpha > 0.5) ? (65535.0 / 56064.0) : (255.0 / 219.0);
    float rawAlpha = saturate((rawA - aOff) * aScale);
    float alpha = (rawAlpha <= (6.0 / 255.0))
        ? 0.0
        : ((rawAlpha > 0.992) ? 1.0 : rawAlpha * smoothstep(6.0 / 255.0, 19.0 / 255.0, rawAlpha));

    // Division-free premultiplied #587090 un-matting aligned with source linear premultiply
    float scaleA = (rawAlpha > 1e-5) ? (alpha / rawAlpha) : 0.0;
    const float3 midBlue = float3(88.0 / 255.0, 112.0 / 255.0, 144.0 / 255.0);
    float3 pm = clamp(rgb - midBlue * (1.0 - rawAlpha), 0.0, rawAlpha) * scaleA;
    pm = min(pm, alpha);

    float luma = dot(pm, float3(0.2126, 0.7152, 0.0722));
    rwFrameOut[tid.xy] = float4(pm, alpha);
    rwGuideOut[tid.xy] = float2(luma, alpha);
}

// ---------------------------------------------------------------------------
// 2. CS_DownsampleGuide: 2x box downsample of (luma, alpha) pyramid
// ---------------------------------------------------------------------------
cbuffer CbDownsample : register(b0) {
    uint d_srcW;
    uint d_srcH;
    uint d_dstW;
    uint d_dstH;
};

Texture2D<float2> srcGuide : register(t0);
RWTexture2D<float2> dstGuide : register(u0);

[numthreads(8, 8, 1)]
void CS_DownsampleGuide(uint3 tid : SV_DispatchThreadID) {
    if (tid.x >= d_dstW || tid.y >= d_dstH) return;
    float2 uv = (float2(tid.xy) + 0.5) / float2(max(d_dstW, 1u), max(d_dstH, 1u));
    dstGuide[tid.xy] = srcGuide.SampleLevel(sampLinear, uv, 0);
}

// ---------------------------------------------------------------------------
// 3. CS_FlowPyramidLevel: Coarse-to-Fine Alpha-Weighted Census + Lucas-Kanade
//    Stores normalized UV displacements: (u01, v01, u10, v10)
// ---------------------------------------------------------------------------
cbuffer CbFlow : register(b0) {
    uint f_w;
    uint f_h;
    uint f_hasCoarse;
    uint f_searchRad;
    float f_maxFlowUv;
    float f_pad0;
    float f_pad1;
    float f_pad2;
};

Texture2D<float2> g0Tex      : register(t0);
Texture2D<float2> g1Tex      : register(t1);
Texture2D<float4> coarseFlow : register(t2);
RWTexture2D<float4> rwFlowOut : register(u0);

float evalPatchCost(Texture2D<float2> refT, Texture2D<float2> tgtT, float2 uv, float2 disp, float2 texel) {
    float cost = 0.0;
    float wsum = 0.001;
    [unroll]
    for (int dy = -1; dy <= 1; ++dy) {
        [unroll]
        for (int dx = -1; dx <= 1; ++dx) {
            float2 off = float2(dx, dy) * texel;
            float2 s0 = refT.SampleLevel(sampLinear, uv + off, 0);
            float2 s1 = tgtT.SampleLevel(sampLinear, uv + off + disp, 0);
            float w = max(s0.y, s1.y) + 0.05;
            float dl = abs(s0.x - s1.x);
            float da = abs(s0.y - s1.y);
            cost += w * (dl * 0.65 + da * 0.55);
            wsum += w;
        }
    }
    return cost / wsum;
}

float2 refineOneWayLK(Texture2D<float2> refT, Texture2D<float2> tgtT, float2 uv, float2 initDisp, float2 texel, int searchRad) {
    float2 bestDisp = initDisp;
    float bestCost = evalPatchCost(refT, tgtT, uv, bestDisp, texel);

    if (searchRad > 0) {
        for (int oy = -searchRad; oy <= searchRad; ++oy) {
            for (int ox = -searchRad; ox <= searchRad; ++ox) {
                if (ox == 0 && oy == 0) continue;
                float2 cand = initDisp + float2(ox, oy) * texel;
                float c = evalPatchCost(refT, tgtT, uv, cand, texel);
                if (c < bestCost * 0.995) {
                    bestCost = c;
                    bestDisp = cand;
                }
            }
        }
    }

    // Also test zero-flow candidate only on refined finer levels to prevent killing fast edges at coarse level 3
    if (f_hasCoarse != 0u) {
        float zeroCost = evalPatchCost(refT, tgtT, uv, float2(0.0, 0.0), texel);
        if (zeroCost <= bestCost * 0.95) {
            bestCost = zeroCost;
            bestDisp = float2(0.0, 0.0);
        }
    }

    // 2 iterations of weighted subpixel Lucas-Kanade refinement
    [unroll]
    for (int iter = 0; iter < 2; ++iter) {
        float A00 = 0.0025, A01 = 0.0, A11 = 0.0025;
        float b0 = 0.0, b1 = 0.0;
        [unroll]
        for (int dy = -1; dy <= 1; ++dy) {
            [unroll]
            for (int dx = -1; dx <= 1; ++dx) {
                float2 off = float2(dx, dy) * texel;
                float2 p0 = uv + off;
                float2 p1 = p0 + bestDisp;
                float2 s0 = refT.SampleLevel(sampLinear, p0, 0);
                float2 s1 = tgtT.SampleLevel(sampLinear, p1, 0);
                float w = max(s0.y, s1.y) + 0.06;

                float2 sxp = tgtT.SampleLevel(sampLinear, p1 + float2(texel.x, 0), 0);
                float2 sxm = tgtT.SampleLevel(sampLinear, p1 - float2(texel.x, 0), 0);
                float2 syp = tgtT.SampleLevel(sampLinear, p1 + float2(0, texel.y), 0);
                float2 sym = tgtT.SampleLevel(sampLinear, p1 - float2(0, texel.y), 0);

                float2 gradL = float2(sxp.x - sxm.x, syp.x - sym.x) * 0.5;
                float2 gradA = float2(sxp.y - sxm.y, syp.y - sym.y) * 0.5;
                float2 g = gradL * 0.65 + gradA * 0.55;
                float dt = (s0.x - s1.x) * 0.65 + (s0.y - s1.y) * 0.55;

                A00 += w * g.x * g.x;
                A01 += w * g.x * g.y;
                A11 += w * g.y * g.y;
                b0  += w * g.x * dt;
                b1  += w * g.y * dt;
            }
        }
        float det = A00 * A11 - A01 * A01;
        if (abs(det) > 1e-6) {
            float2 deltaPx = float2(A11 * b0 - A01 * b1, A00 * b1 - A01 * b0) / det;
            deltaPx = clamp(deltaPx, float2(-1.5, -1.5), float2(1.5, 1.5));
            float2 nextDisp = bestDisp + deltaPx * texel;
            if (evalPatchCost(refT, tgtT, uv, nextDisp, texel) <= bestCost) {
                bestDisp = nextDisp;
            }
        }
    }

    float mag = length(bestDisp);
    if (mag > f_maxFlowUv && mag > 1e-6) {
        bestDisp *= (f_maxFlowUv / mag);
    }
    return bestDisp;
}

[numthreads(8, 8, 1)]
void CS_FlowPyramidLevel(uint3 tid : SV_DispatchThreadID) {
    if (tid.x >= f_w || tid.y >= f_h) return;
    float2 texel = 1.0 / float2(max(f_w, 1u), max(f_h, 1u));
    float2 uv = (float2(tid.xy) + 0.5) * texel;

    float2 init01 = float2(0.0, 0.0);
    float2 init10 = float2(0.0, 0.0);
    if (f_hasCoarse != 0u) {
        // Test center + 4 coarse cardinal neighbors so sharp silhouette edges inherit clean object/bg motion instead of half-blended velocity
        float2 cTexel = texel * 2.0;
        float4 c0 = coarseFlow.SampleLevel(sampPoint, uv, 0);
        init01 = c0.xy;
        init10 = c0.zw;
        float bestC01 = evalPatchCost(g0Tex, g1Tex, uv, init01, texel);
        float bestC10 = evalPatchCost(g1Tex, g0Tex, uv, init10, texel);
        static const float2 kOffs[4] = {float2(-1, 0), float2(1, 0), float2(0, -1), float2(0, 1)};
        [unroll]
        for (int i = 0; i < 4; ++i) {
            float4 cn = coarseFlow.SampleLevel(sampPoint, uv + kOffs[i] * cTexel, 0);
            float cA = evalPatchCost(g0Tex, g1Tex, uv, cn.xy, texel);
            if (cA < bestC01 * 0.98) {
                bestC01 = cA;
                init01 = cn.xy;
            }
            float cB = evalPatchCost(g1Tex, g0Tex, uv, cn.zw, texel);
            if (cB < bestC10 * 0.98) {
                bestC10 = cB;
                init10 = cn.zw;
            }
        }
    }
    int rad = int(f_searchRad);

    float2 f01 = refineOneWayLK(g0Tex, g1Tex, uv, init01, texel, rad);
    float2 f10 = refineOneWayLK(g1Tex, g0Tex, uv, init10, texel, rad);
    rwFlowOut[tid.xy] = float4(f01, f10);
}

// ---------------------------------------------------------------------------
// 4. CS_FlowBilateralFilter: Edge-preserving smooth to prevent silhouette bleeding
// ---------------------------------------------------------------------------
Texture2D<float4> rawFlowTex : register(t3);
RWTexture2D<float4> smoothFlowOut : register(u0);

[numthreads(8, 8, 1)]
void CS_FlowBilateralFilter(uint3 tid : SV_DispatchThreadID) {
    if (tid.x >= f_w || tid.y >= f_h) return;
    float2 texel = 1.0 / float2(max(f_w, 1u), max(f_h, 1u));
    float2 uv = (float2(tid.xy) + 0.5) * texel;
    float4 cFlow = rawFlowTex[tid.xy];
    float2 c0 = g0Tex.SampleLevel(sampPoint, uv, 0);
    float2 c1 = g1Tex.SampleLevel(sampPoint, uv, 0);

    float2 acc01 = float2(0.0, 0.0);
    float2 acc10 = float2(0.0, 0.0);
    float wSum01 = 0.0001;
    float wSum10 = 0.0001;
    [unroll]
    for (int dy = -1; dy <= 1; ++dy) {
        [unroll]
        for (int dx = -1; dx <= 1; ++dx) {
            int2 q = clamp(int2(tid.xy) + int2(dx, dy), int2(0, 0), int2(int(f_w) - 1, int(f_h) - 1));
            float2 quv = (float2(q) + 0.5) * texel;
            float4 nFlow = rawFlowTex[q];
            float2 n0 = g0Tex.SampleLevel(sampPoint, quv, 0);
            float2 n1 = g1Tex.SampleLevel(sampPoint, quv, 0);
            float centerBoost = (dx == 0 && dy == 0) ? 1.5 : 1.0;
            float edge01 = abs(c0.x - n0.x) * 14.0 + abs(c0.y - n0.y) * 18.0;
            float edge10 = abs(c1.x - n1.x) * 14.0 + abs(c1.y - n1.y) * 18.0;
            float w01 = exp(-edge01) * centerBoost;
            float w10 = exp(-edge10) * centerBoost;
            acc01 += nFlow.xy * w01;
            acc10 += nFlow.zw * w10;
            wSum01 += w01;
            wSum10 += w10;
        }
    }
    smoothFlowOut[tid.xy] = float4(acc01 / wSum01, acc10 / wSum10);
}

// ---------------------------------------------------------------------------
// 5. CS_HitSample: 1-thread GPU alpha probe at cursor normalized ROI UV
// ---------------------------------------------------------------------------
cbuffer CbHit : register(b0) {
    float h_u;
    float h_v;
    float h_t;
    float h_inside;
};

Texture2D<float4> hitFrame0 : register(t0);
Texture2D<float4> hitFrame1 : register(t1);
RWStructuredBuffer<uint> rwHitAlpha : register(u0);

[numthreads(1, 1, 1)]
void CS_HitSample(uint3 tid : SV_DispatchThreadID) {
    if (h_inside < 0.5 || h_u < 0.0 || h_u > 1.0 || h_v < 0.0 || h_v > 1.0) {
        rwHitAlpha[0] = 0u;
        return;
    }
    float a0 = hitFrame0.SampleLevel(sampLinear, float2(h_u, h_v), 0).a;
    float a1 = hitFrame1.SampleLevel(sampLinear, float2(h_u, h_v), 0).a;
    float a = lerp(a0, a1, saturate(h_t));
    rwHitAlpha[0] = uint(clamp(round(a * 255.0), 0.0, 255.0));
}

// ---------------------------------------------------------------------------
// 6. VS_FullscreenQuad + PS_InterpolateComposite: Arbitrary-t Bidirectional
//    Quadratic-Curvature Optical Flow + Morph + CAS + Premultiplied Alpha
// ---------------------------------------------------------------------------
cbuffer CbComposite : register(b0) {
    float c_t;
    float c_opacity;
    uint  c_flowFlags;       // 1=staticPair, 2=hasRigidBox, 4=sceneCutFuse
    float c_morphT;
    float4 c_rigidBox;       // (x0, y0, x1, y1) in ROI UV
    float4 c_roiInCanvas;    // (x0, y0, w, h) in 1280x720 normalized canvas [0..1]
    float4 c_prevRoiInCanvas; // for cross-clip morph source frame
    float2 c_invFrameDim;    // 1 / float2(rgbW, rgbH)
    float  c_morphActive;
    float  c_sharpStrength;
};

Texture2D<float4> texFrame0    : register(t0);
Texture2D<float4> texFrame1    : register(t1);
Texture2D<float4> texFlowCurr  : register(t2);
Texture2D<float4> texFlowPrev  : register(t3);
Texture2D<float4> texMorphPrev : register(t4);

struct VsOut {
    float4 pos : SV_Position;
    float2 canvasUv : TEXCOORD0;
};

VsOut VS_FullscreenQuad(uint vid : SV_VertexID) {
    VsOut o;
    float2 uv = float2((vid << 1) & 2, vid & 2);
    o.pos = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
    o.canvasUv = uv;
    return o;
}

float4 samplePreMultSafe(Texture2D<float4> tex, float2 uv) {
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) return float4(0, 0, 0, 0);
    float4 c = tex.SampleLevel(sampLinear, clamp(uv, 0.0, 1.0), 0);
    return float4(clamp(c.rgb, 0.0, c.a), c.a);
}

float4 evalInterpolatedRoi(float2 uv, float t) {
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) return float4(0, 0, 0, 0);

    // Fast path: static pair or scene-cut dissolve
    if ((c_flowFlags & 1u) != 0u) {
        float4 s0 = samplePreMultSafe(texFrame0, uv);
        float4 s1 = samplePreMultSafe(texFrame1, uv);
        return lerp(s0, s1, t);
    }

    float4 fl = texFlowCurr.SampleLevel(sampLinear, uv, 0);
    float4 flPrev = texFlowPrev.SampleLevel(sampLinear, uv, 0);

    float flowDamp = 1.0;
    if ((c_flowFlags & 4u) != 0u) {
        flowDamp = 0.15;
    } else if ((c_flowFlags & 2u) != 0u) {
        bool inRigid = uv.x >= c_rigidBox.x && uv.x <= c_rigidBox.z &&
                       uv.y >= c_rigidBox.y && uv.y <= c_rigidBox.w;
        if (inRigid) flowDamp = 0.18;
    }

    // Forward flow f01 (0->1) and backward flow f10 (1->0)
    float2 vMid = lerp(fl.xy, -fl.zw, t) * flowDamp;
    // Subtle quadratic curvature acceleration between previous segment and current segment
    float2 accel = clamp(fl.xy - flPrev.xy, float2(-0.02, -0.02), float2(0.02, 0.02)) * (0.25 * flowDamp);
    float curve = 0.5 * t * (1.0 - t);

    float2 uv0 = uv - t * vMid + curve * accel;
    float2 uv1 = uv + (1.0 - t) * vMid - curve * accel;

    float4 s0 = samplePreMultSafe(texFrame0, uv0);
    float4 s1 = samplePreMultSafe(texFrame1, uv1);

    // Bidirectional occlusion consistency weight
    float2 f0At0 = texFlowCurr.SampleLevel(sampLinear, clamp(uv0, 0.0, 1.0), 0).xy;
    float2 f1At1 = texFlowCurr.SampleLevel(sampLinear, clamp(uv1, 0.0, 1.0), 0).zw;
    float fbErrPx = length((f0At0 + f1At1) / max(c_invFrameDim, float2(1e-5, 1e-5)));

    float w0 = 1.0 - t;
    float w1 = t;
    if (fbErrPx > 2.0) {
        // Under occlusion disagreement, smooth toward standard fade weighted by endpoint proximity
        float disocc = saturate((fbErrPx - 2.0) / 8.0);
        float4 linBlend = lerp(samplePreMultSafe(texFrame0, uv), samplePreMultSafe(texFrame1, uv), t);
        float4 flowBlend = s0 * w0 + s1 * w1;
        return lerp(flowBlend, linBlend, disocc * 0.65);
    }

    return s0 * w0 + s1 * w1;
}

float4 PS_InterpolateComposite(VsOut inp) : SV_Target {
    float2 uv = (inp.canvasUv - c_roiInCanvas.xy) / max(c_roiInCanvas.zw, float2(1e-5, 1e-5));
    float t = saturate(c_t);
    float4 pm = evalInterpolatedRoi(uv, t);

    // Gentle edge-safe RCAS/CAS detail crispness inside opaque interior only (strict > 0.985 4-neighbor guard)
    if (c_sharpStrength > 0.001 && pm.a > 0.985 && uv.x > c_invFrameDim.x && uv.x < 1.0 - c_invFrameDim.x &&
        uv.y > c_invFrameDim.y && uv.y < 1.0 - c_invFrameDim.y) {
        float4 n = evalInterpolatedRoi(uv + float2(0, -c_invFrameDim.y), t);
        float4 s = evalInterpolatedRoi(uv + float2(0,  c_invFrameDim.y), t);
        float4 e = evalInterpolatedRoi(uv + float2( c_invFrameDim.x, 0), t);
        float4 w = evalInterpolatedRoi(uv + float2(-c_invFrameDim.x, 0), t);
        if (n.a > 0.985 && s.a > 0.985 && e.a > 0.985 && w.a > 0.985) {
            float3 minNb = min(pm.rgb, min(min(n.rgb, s.rgb), min(e.rgb, w.rgb)));
            float3 maxNb = max(pm.rgb, max(max(n.rgb, s.rgb), max(e.rgb, w.rgb)));
            float3 lap = clamp((pm.rgb * 4.0 - n.rgb - s.rgb - e.rgb - w.rgb) * (c_sharpStrength * 0.25), -0.025, 0.025);
            pm.rgb = clamp(pm.rgb + lap, minNb * 0.96, min(float3(pm.a, pm.a, pm.a), maxNb * 1.04));
        }
    }

    // Cross-clip transition morph in shared 1280x720 canvas space (clips may have different ROIs!)
    if (c_morphActive > 0.5) {
        float mT = smoothstep(0.0, 1.0, saturate(c_morphT));
        float2 prevUv = (inp.canvasUv - c_prevRoiInCanvas.xy) / max(c_prevRoiInCanvas.zw, float2(1e-5, 1e-5));
        float4 pmPrev = samplePreMultSafe(texMorphPrev, prevUv);
        pm = lerp(pmPrev, pm, mT);
    }

    pm *= saturate(c_opacity);
    return pm;
}
