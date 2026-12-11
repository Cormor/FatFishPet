#include "pet_window.h"
#include "../core/common.h"

#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <algorithm>
#include <cmath>
#include <cstring>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "shell32.lib")

namespace ff {

SIZE computeLogicalCanvasSize(int sizePx, UINT dpi) {
    int clampedSize = std::clamp(sizePx, 96, 2048);
    UINT effDpi = (dpi == 0) ? 96u : dpi;
    int w = std::max(96, MulDiv(clampedSize, static_cast<int>(effDpi), 96));
    int h = std::max(54, MulDiv(w, 720, 1280));
    return SIZE{w, h};
}

POINT computeAnchoredRawOrigin(
    ResizeSessionAnchor& anchor, int curX, int curY, int curW, int curH,
    int newW, int newH, bool anchorVisualCenter) {
    if (!anchorVisualCenter) {
        return POINT{curX, curY};
    }
    if (!anchor.active) {
        anchor.centerX = static_cast<double>(curX) + kCanonicalStageCenterX * static_cast<double>(std::max(1, curW));
        anchor.centerY = static_cast<double>(curY) + kCanonicalStageCenterY * static_cast<double>(std::max(1, curH));
        anchor.active = true;
    }
    int rawX = static_cast<int>(std::llround(anchor.centerX - kCanonicalStageCenterX * static_cast<double>(newW)));
    int rawY = static_cast<int>(std::llround(anchor.centerY - kCanonicalStageCenterY * static_cast<double>(newH)));
    return POINT{rawX, rawY};
}

POINT computeWorkAreaClampedOrigin(int rawX, int rawY, int w, int h, const VisualBounds& vb, const RECT& wa) {
    float lFrac = vb.valid ? vb.left : 0.25f;
    float tFrac = vb.valid ? vb.top : 0.12f;
    float rFrac = vb.valid ? vb.right : 0.75f;
    float bFrac = vb.valid ? vb.bottom : 0.94f;

    int visL = static_cast<int>(std::round(lFrac * w));
    int visT = static_cast<int>(std::round(tFrac * h));
    int visR = static_cast<int>(std::round(rFrac * w));
    int visB = static_cast<int>(std::round(bFrac * h));

    int x = rawX;
    int y = rawY;
    if (x + visR > wa.right) x = wa.right - visR;
    if (x + visL < wa.left) x = wa.left - visL;
    if (y + visB > wa.bottom) y = wa.bottom - visB;
    if (y + visT < wa.top) y = wa.top - visT;
    return POINT{x, y};
}

namespace {

constexpr wchar_t kPetWndClass[] = L"FatFishPetHostWnd";
constexpr wchar_t kMutexName[] = L"Local\\FatFishPet.SingleInstance";

constexpr UINT_PTR kTimerHousekeeping = 101;
constexpr UINT_PTR kTimerZOrderRepair = 102;
constexpr UINT_PTR kTimerSaveDebounce = 103;
constexpr UINT_PTR kTimerHoverDecay = 104;
constexpr UINT_PTR kTimerSingleClick = 105;

bool queryPrefersReducedMotion() {
    BOOL clientAnim = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &clientAnim, 0)) {
        return clientAnim == FALSE;
    }
    return false;
}

RECT getWorkAreaForPointOrDefault(bool hasPt, POINT pt, HWND hwnd) {
    HMONITOR mon = nullptr;
    if (hasPt) mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    else if (hwnd) mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    if (!mon) mon = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (mon && GetMonitorInfoW(mon, &mi)) return mi.rcWork;
    RECT rc{0, 0, 1920, 1040};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &rc, 0);
    return rc;
}

bool setClipboardUtf8(HWND hwnd, const std::string& utf8) {
    std::wstring w = Utf8ToWide(utf8);
    if (!OpenClipboard(hwnd)) return false;
    EmptyClipboard();
    size_t bytes = (w.size() + 1) * sizeof(wchar_t);
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (hg) {
        void* p = GlobalLock(hg);
        if (p) {
            memcpy(p, w.c_str(), bytes);
            GlobalUnlock(hg);
            SetClipboardData(CF_UNICODETEXT, hg);
        } else {
            GlobalFree(hg);
        }
    }
    CloseClipboard();
    return hg != nullptr;
}

std::wstring getLocalAppDataSubdir(const wchar_t* sub) {
    wchar_t* path = nullptr;
    std::wstring res;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path)) && path) {
        res = std::wstring(path) + L"\\" + sub;
        CoTaskMemFree(path);
    } else {
        wchar_t env[MAX_PATH]{};
        DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", env, MAX_PATH);
        if (n > 0 && n < MAX_PATH) res = std::wstring(env) + L"\\" + sub;
    }
    return res;
}

}  // namespace

PetApplication::~PetApplication() {
    shutdownAll();
}

int PetApplication::run(HINSTANCE hInst, bool openSettingsOnStart) {
    hInst_ = hInst;
    startEpochMs_ = NowEpochMs();

    singleInstanceMutex_ = CreateMutexW(nullptr, TRUE, kMutexName);
    if (singleInstanceMutex_ && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(kPetWndClass, nullptr);
        if (existing) {
            PostMessageW(existing, WM_APP_OPEN_SETTINGS, 0, 0);
        }
        CloseHandle(singleInstanceMutex_);
        singleInstanceMutex_ = nullptr;
        return 0;
    }

    if (!initAll()) {
        shutdownAll();
        return 1;
    }

    if (openSettingsOnStart) {
        PostMessageW(hwnd_, WM_APP_OPEN_SETTINGS, 0, 0);
    }

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    shutdownAll();
    return static_cast<int>(msg.wParam);
}

bool PetApplication::initAll() {
    repoRoot_ = GetRepoRootDirectory();
    pakPath_ = repoRoot_ + L"\\assets\\fatfish.pak";
    rulesPath_ = repoRoot_ + L"\\behavior-rules.json";
    startupVbsPath_ = repoRoot_ + L"\\Start.vbs";
    webViewUserDataDir_ = getLocalAppDataSubdir(L"FatFishPet\\WebView2");

    config_.init(repoRoot_);
    {
        std::lock_guard<std::mutex> lk(coreMtx_);
        settings_ = config_.loadSettings();
        // Keep OS HKCU Run entry in sync with settings.launchOnStartup
        config_.syncStartupRegistry(settings_.launchOnStartup, startupVbsPath_);
    }

    std::string pakErr;
    if (!pak_.load(pakPath_, pakErr)) {
        Json d = Json::object();
        d["path"] = WideToUtf8(pakPath_);
        d["error"] = pakErr;
        config_.logEdge("pak-load-failed", d);
        MessageBoxW(nullptr, (L"无法加载大肥鱼动画包:\n" + pakPath_ + L"\n" + Utf8ToWide(pakErr)).c_str(),
                    L"大肥鱼启动失败", MB_OK | MB_ICONERROR);
        return false;
    }

    if (!behavior_.loadRules(rulesPath_, pak_)) {
        config_.logEdge("behavior-rules-fallback", Json::object());
    }

    appIconBig_ = LoadIconW(hInst_, MAKEINTRESOURCEW(1));
    appIconSmall_ = reinterpret_cast<HICON>(LoadImageW(hInst_, MAKEINTRESOURCEW(1), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
    taskbarCreatedMsg_ = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = hInst_;
    wc.lpszClassName = kPetWndClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = appIconBig_;
    wc.hIconSm = appIconSmall_;
    if (!RegisterClassExW(&wc)) return false;

    reducedMotion_ = queryPrefersReducedMotion();

    // Compute initial dimensions & center/saved placement
    UINT dpi = 96;
    HDC hdc = GetDC(nullptr);
    if (hdc) {
        dpi = static_cast<UINT>(GetDeviceCaps(hdc, LOGPIXELSX));
        ReleaseDC(nullptr, hdc);
    }
    if (dpi == 0) dpi = 96;
    int initW = std::max(96, MulDiv(settings_.size, dpi, 96));
    int initH = std::max(54, MulDiv(initW, 720, 1280));
    bool hasPos = (settings_.hasX && settings_.hasY);
    RECT wa = getWorkAreaForPointOrDefault(hasPos, POINT{settings_.x, settings_.y}, nullptr);
    int initX = hasPos ? settings_.x : (wa.right - initW - MulDiv(36, dpi, 96));
    int initY = hasPos ? settings_.y : (wa.bottom - initH - MulDiv(24, dpi, 96));

    // WS_EX_LAYERED + UpdateLayeredWindowIndirect for sub-0.1% CPU VBlank compositing + WS_EX_TOPMOST desktop pet layer
    hwnd_ = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST,
        kPetWndClass,
        L"大肥鱼",
        WS_POPUP | WS_VISIBLE,
        initX, initY, initW, initH,
        nullptr, nullptr, hInst_, this);
    if (!hwnd_) return false;

    UINT winDpiInit = GetDpiForWindow(hwnd_);
    if (winDpiInit != 0 && winDpiInit != dpi) {
        SIZE initSz = computeLogicalCanvasSize(settings_.size, winDpiInit);
        if (initSz.cx != initW || initSz.cy != initH) {
            SetWindowPos(hwnd_, nullptr, initX, initY, initSz.cx, initSz.cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            initW = initSz.cx;
            initH = initSz.cy;
        }
    }
    updateAuthRect(initX, initY, initW, initH);
    clampWindowToWorkArea(!hasPos);

    // Register Raw Input Mouse for zero-timer hover transparency + gentle behavior presence
    RAWINPUTDEVICE rid{};
    rid.usUsagePage = 0x01;
    rid.usUsage = 0x02;
    rid.dwFlags = RIDEV_INPUTSINK;
    rid.hwndTarget = hwnd_;
    RegisterRawInputDevices(&rid, 1, sizeof(rid));

    // Tray icon
    trayMenu_.attachTray(hwnd_, appIconSmall_ ? appIconSmall_ : appIconBig_, L"大肥鱼 · 右键喂鱼，双击找回");

    // Start D3D11 + DirectComposition + NVDEC render engine
    RenderCallbacks rcb;
    rcb.onClipEvent = [this](const std::string& clipId, int gen, const std::string& source, bool isLoopEnd) {
        {
            std::lock_guard<std::mutex> lk(asyncMtx_);
            pendingClipEvents_.push_back(PendingClipEvent{clipId, gen, source, isLoopEnd});
        }
        if (hwnd_) PostMessageW(hwnd_, WM_APP_RENDER_CLIP_EVENT, 0, 0);
    };
    rcb.onClipFailed = [this](const std::string& clipId, const std::string& err) {
        {
            std::lock_guard<std::mutex> lk(asyncMtx_);
            pendingClipFailures_.push_back({clipId, err});
        }
        if (hwnd_) PostMessageW(hwnd_, WM_APP_RENDER_CLIP_FAILED, 0, 0);
    };
    rcb.onHoverAlphaReady = [this](uint8_t alphaByte) {
        if (hwnd_) PostMessageW(hwnd_, WM_APP_HOVER_ALPHA, static_cast<WPARAM>(alphaByte), 0);
    };
    rcb.onResizeFrameReady = [this](uint64_t seq) -> bool {
        return hwnd_ && PostMessageW(hwnd_, WM_APP_COMMIT_RESIZE_FRAME, static_cast<WPARAM>(seq), 0) != FALSE;
    };
    rcb.onEdgeLog = [this](const std::string& ev, const Json& details) {
        config_.logEdge(ev, details);
    };

    std::string rerr;
    if (!renderer_.start(hwnd_, &pak_, std::move(rcb), rerr)) {
        config_.logEdge("renderer-start-failed", Json::object());
        return false;
    }

    UINT winDpi = GetDpiForWindow(hwnd_);
    if (winDpi == 0) winDpi = dpi;
    RECT rcNow{};
    GetWindowRect(hwnd_, &rcNow);
    updateAuthRect(rcNow.left, rcNow.top, rcNow.right - rcNow.left, rcNow.bottom - rcNow.top);
    renderer_.setWindowCanvasTarget(rcNow.right - rcNow.left, rcNow.bottom - rcNow.top, static_cast<float>(winDpi) / 96.0f, false, rcNow.left, rcNow.top);
    renderer_.setPlaybackRate(settings_.playbackRate);
    renderer_.setReducedMotion(reducedMotion_);
    applyOpacityAndAudioPause();
    applyClickThroughEffective();

    // Start behavior -> first clip
    pumpNextBehaviorClip(true);

    // Attach event-driven Windows system signals (Zero 0x800B polling!)
    SignalHostCallbacks scb;
    scb.onZOrderCandidate = [this]() { scheduleZOrderCheck(150); };
    scb.onForeground = [this](uint32_t pid, const std::string& procLower, bool isShell, bool petFg, bool full) {
        {
            std::lock_guard<std::mutex> lk(coreMtx_);
            behavior_.onForegroundCandidate(pid, procLower, isShell, petFg, full);
        }
        chatgptObs_.onForegroundProcess(pid, procLower, GetForegroundWindow());
        if (!full) scheduleZOrderCheck(180);
    };
    scb.onClipboard = [this](uint32_t seq) {
        std::lock_guard<std::mutex> lk(coreMtx_);
        behavior_.onClipboardUpdate(seq);
    };
    scb.onPower = [this](bool hasAc, bool acOnline, bool hasBat, double pct) {
        std::lock_guard<std::mutex> lk(coreMtx_);
        behavior_.onPowerUpdate(hasAc, acOnline, hasBat, pct);
    };
    scb.onSessionLock = [this](bool locked) {
        isLocked_ = locked;
        renderer_.setSessionLocked(locked);
        if (!locked) scheduleZOrderCheck(250);
    };
    scb.onLoadSample = [this](const SystemSignals& sig) {
        std::lock_guard<std::mutex> lk(coreMtx_);
        behavior_.onSystemLoadSample(sig);
    };
    scb.onInputIdle = [this](uint32_t idleMs) {
        std::lock_guard<std::mutex> lk(coreMtx_);
        behavior_.onKeyboardOrInputIdleMs(idleMs);
    };
    scb.onDisplayOrTopologyChanged = [this]() {
        scheduleZOrderCheck(250);
    };
    sysMonitor_.attachWindow(hwnd_, GetCurrentProcessId(), std::move(scb));

    // WASAPI audio monitor (only when audioEnabled)
    if (settings_.audioEnabled) {
        audioMeter_.start([](void* ctx, bool active, double peak, bool jump, bool devChg, const std::string& st) {
            auto* self = static_cast<PetApplication*>(ctx);
            {
                std::lock_guard<std::mutex> lk(self->asyncMtx_);
                self->pendingAudio_.dirty = true;
                self->pendingAudio_.available = (st.find("未") == std::string::npos && st.find("失败") == std::string::npos);
                self->pendingAudio_.active = active;
                self->pendingAudio_.peak = peak;
                self->pendingAudio_.suddenJump |= jump;
                self->pendingAudio_.deviceChanged |= devChg;
                self->pendingAudio_.status = st;
            }
            if (self->hwnd_) PostMessageW(self->hwnd_, WM_APP_AUDIO_UPDATE, 0, 0);
        }, this);
    } else {
        audioStatus_ = "已关闭";
    }

    // Lazy ChatGPT UIA observer
    chatgptObs_.start([](void* ctx, const ChatGptState& st) {
        auto* self = static_cast<PetApplication*>(ctx);
        {
            std::lock_guard<std::mutex> lk(self->asyncMtx_);
            self->pendingChatGpt_ = st;
            self->pendingChatGptDirty_ = true;
        }
        if (self->hwnd_) PostMessageW(self->hwnd_, WM_APP_CHATGPT_UPDATE, 0, 0);
    }, this);

    // Localhost HTTP integration API
    std::string httpErr;
    if (!httpServer_.start(static_cast<uint16_t>(settings_.port), settings_.token,
        [this](const std::string& m, const std::string& p, const Json* body) { return handleHttp(m, p, body); },
        httpErr)) {
        // Fallback ephemeral loopback port if 47839 was occupied, and persist bound port
        std::string fallbackErr;
        if (httpServer_.start(0, settings_.token,
            [this](const std::string& m, const std::string& p, const Json* body) { return handleHttp(m, p, body); },
            fallbackErr)) {
            int origPort = settings_.port;
            int boundPort = static_cast<int>(httpServer_.port());
            {
                std::lock_guard<std::mutex> lk(coreMtx_);
                settings_.port = boundPort;
            }
            config_.saveSettings(getSettingsCopy());
            Json d = Json::object();
            d["requestedPort"] = static_cast<int64_t>(origPort);
            d["boundPort"] = static_cast<int64_t>(boundPort);
            config_.logEdge("http-port-fallback", d);
        } else {
            Json d = Json::object();
            d["error"] = httpErr;
            config_.logEdge("http-start-failed", d);
        }
    }

    // Low-frequency housekeeping timer (10 seconds = 0.1 Hz!)
    SetTimer(hwnd_, kTimerHousekeeping, 10000, nullptr);
    scheduleZOrderCheck(400);
    return true;
}

void PetApplication::shutdownAll() {
    if (hwnd_) {
        KillTimer(hwnd_, kTimerHousekeeping);
        KillTimer(hwnd_, kTimerZOrderRepair);
        KillTimer(hwnd_, kTimerSaveDebounce);
        KillTimer(hwnd_, kTimerHoverDecay);
        KillTimer(hwnd_, kTimerSingleClick);
    }
    flushSettingsSaveNow();
    httpServer_.stop();
    chatgptObs_.stop();
    audioMeter_.stop();
    sysMonitor_.detach();
    settingsHost_.closeNow();
    renderer_.stop();
    releaseUiCommitDib();
    trayMenu_.detachTray();
    if (hwnd_ && IsWindow(hwnd_)) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    if (singleInstanceMutex_) {
        CloseHandle(singleInstanceMutex_);
        singleInstanceMutex_ = nullptr;
    }
}

void PetApplication::showHintText(const std::string& utf8Text, int ms) {
    renderer_.showHint(utf8Text, ms);
}

void PetApplication::startClip(const std::string& clipId, const std::string& source, const std::string& reason, bool manualRestart) {
    std::lock_guard<std::mutex> lk(coreMtx_);
    ++generationCounter_;
    currClip_.id = clipId;
    currClip_.generation = generationCounter_;
    currClip_.source = source;
    currClip_.phase = "loading";
    currClip_.reportedAtMs = NowEpochMs();
    behavior_.onClipStarted(clipId);
    renderer_.requestClip(clipId, source, generationCounter_, manualRestart);

    if (!reason.empty() && source == "manual") {
        Json d = Json::object();
        d["clip"] = clipId;
        d["reason"] = reason;
        config_.recordIdleRing("manual-clip", d);
    }
}

void PetApplication::pumpNextBehaviorClip(bool allowInterrupt) {
    QueuedRequest req;
    std::string curId;
    {
        std::lock_guard<std::mutex> lk(coreMtx_);
        curId = currClip_.id;
        // Complete current clip cleanly before dequeueing, otherwise consumeNextClip would discard queued_.
        if (!allowInterrupt && !curId.empty()) return;
        req = behavior_.consumeNextClip(pak_, reducedMotion_, curId);
    }
    if (!req.valid) return;
    bool isManual = (req.source == "manual" || req.source == "action" || req.source == "drag" || req.source == "fall");
    startClip(req.id, req.source, req.reason, isManual);
}

void PetApplication::applyClickThroughEffective() {
    if (!hwnd_) return;
    bool effective = settings_.clickThrough || (lastHoverAlpha_ <= 32);
    if (effective == effectiveClickThrough_) return;
    effectiveClickThrough_ = effective;
    LONG_PTR ex = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
    LONG_PTR next = effective ? (ex | WS_EX_TRANSPARENT) : (ex & ~WS_EX_TRANSPARENT);
    if (next != ex) {
        SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, next);
    }
}

void PetApplication::applyOpacityAndAudioPause() {
    renderer_.setOpacity(settings_.opacity);
    bool hideAudio = (settings_.opacity <= 0);
    {
        std::lock_guard<std::mutex> lk(coreMtx_);
        behavior_.setPaused(hideAudio);
    }
    renderer_.setPaused(hideAudio);
    updateTrayTooltip();
}

void PetApplication::updateAuthRect(int x, int y, int w, int h) {
    authX_ = x;
    authY_ = y;
    authW_ = std::max(96, w);
    authH_ = std::max(54, h);
    authRectValid_ = true;
}

void PetApplication::syncAuthRectFromHwnd() {
    if (!hwnd_) return;
    RECT rc{};
    if (GetWindowRect(hwnd_, &rc)) {
        updateAuthRect(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top);
    }
}

bool PetApplication::ensureUiCommitDibSize(int w, int h) {
    w = std::max(64, w);
    h = std::max(48, h);
    if (uiCommitDibBmp_ && w == uiCommitW_ && h == uiCommitH_) return true;

    if (!uiCommitScreenDc_) uiCommitScreenDc_ = GetDC(nullptr);
    if (!uiCommitMemDc_ && uiCommitScreenDc_) uiCommitMemDc_ = CreateCompatibleDC(uiCommitScreenDc_);
    if (!uiCommitScreenDc_ || !uiCommitMemDc_) return false;

    if (uiCommitDibBmp_) {
        SelectObject(uiCommitMemDc_, uiCommitOldBmp_);
        DeleteObject(uiCommitDibBmp_);
        uiCommitDibBmp_ = nullptr;
        uiCommitBits_ = nullptr;
    }

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* rawBits = nullptr;
    uiCommitDibBmp_ = CreateDIBSection(uiCommitScreenDc_, &bi, DIB_RGB_COLORS, &rawBits, nullptr, 0);
    if (!uiCommitDibBmp_ || !rawBits) return false;
    uiCommitOldBmp_ = SelectObject(uiCommitMemDc_, uiCommitDibBmp_);
    uiCommitBits_ = static_cast<uint32_t*>(rawBits);
    uiCommitW_ = w;
    uiCommitH_ = h;
    return true;
}

void PetApplication::releaseUiCommitDib() {
    if (uiCommitDibBmp_) {
        SelectObject(uiCommitMemDc_, uiCommitOldBmp_);
        DeleteObject(uiCommitDibBmp_);
        uiCommitDibBmp_ = nullptr;
        uiCommitBits_ = nullptr;
    }
    if (uiCommitMemDc_) { DeleteDC(uiCommitMemDc_); uiCommitMemDc_ = nullptr; }
    if (uiCommitScreenDc_) { ReleaseDC(nullptr, uiCommitScreenDc_); uiCommitScreenDc_ = nullptr; }
    uiCommitW_ = 0;
    uiCommitH_ = 0;
}

bool PetApplication::commitResizeFrameOnUiThread(uint64_t seq) {
    UiCommitFrame frame;
    if (!renderer_.takePendingUiCommit(seq, frame)) {
        renderer_.ackUiGeomCommit(seq, false);
        return false;
    }
    if (!hwnd_ || !IsWindow(hwnd_) || frame.bgra.size() < static_cast<size_t>(frame.widthPx) * frame.heightPx) {
        renderer_.ackUiGeomCommit(seq, false);
        return false;
    }
    if (!ensureUiCommitDibSize(frame.widthPx, frame.heightPx)) {
        renderer_.ackUiGeomCommit(seq, false);
        return false;
    }

    memcpy(uiCommitBits_, frame.bgra.data(), static_cast<size_t>(frame.widthPx) * frame.heightPx * 4);

    RECT curRc{};
    GetWindowRect(hwnd_, &curRc);
    POINT ptDst{curRc.left, curRc.top};
    if (frame.hasPos && !dragging_) {
        ptDst = POINT{frame.dstX, frame.dstY};
    }

    BYTE constAlpha = static_cast<BYTE>(std::clamp((frame.opacityPct * 255 + 50) / 100, 0, 255));
    BLENDFUNCTION bf{AC_SRC_OVER, 0, constAlpha, AC_SRC_ALPHA};
    POINT ptSrc{0, 0};
    SIZE winSz{frame.widthPx, frame.heightPx};
    UPDATELAYEREDWINDOWINFO ulwi{};
    ulwi.cbSize = sizeof(ulwi);
    ulwi.hdcDst = uiCommitScreenDc_;
    ulwi.pptDst = &ptDst;
    ulwi.psize = &winSz;
    ulwi.hdcSrc = uiCommitMemDc_;
    ulwi.pptSrc = &ptSrc;
    ulwi.pblend = &bf;
    ulwi.dwFlags = ULW_ALPHA;

    BOOL ok = UpdateLayeredWindowIndirect(hwnd_, &ulwi);
    if (!ok) {
        Json d = Json::object();
        d["err"] = static_cast<int64_t>(GetLastError());
        d["w"] = frame.widthPx;
        d["h"] = frame.heightPx;
        config_.logEdge("ulw-ui-commit-failed", d);
        renderer_.ackUiGeomCommit(seq, false);
        return false;
    }

    if (!dragging_) {
        updateAuthRect(ptDst.x, ptDst.y, frame.widthPx, frame.heightPx);
    } else {
        updateAuthRect(curRc.left, curRc.top, frame.widthPx, frame.heightPx);
    }
    renderer_.ackUiGeomCommit(seq, true);
    return true;
}

void PetApplication::applyWindowSizeAndPosition(bool anchorVisualCenter, bool clampToWork, UINT explicitDpi) {
    if (!hwnd_) return;
    UINT dpi = explicitDpi ? explicitDpi : GetDpiForWindow(hwnd_);
    if (dpi == 0) dpi = 96;

    RECT rcFallback{};
    GetWindowRect(hwnd_, &rcFallback);
    int oldX = authRectValid_ ? authX_ : rcFallback.left;
    int oldY = authRectValid_ ? authY_ : rcFallback.top;
    int oldW = authRectValid_ ? authW_ : std::max(1L, rcFallback.right - rcFallback.left);
    int oldH = authRectValid_ ? authH_ : std::max(1L, rcFallback.bottom - rcFallback.top);

    SIZE newSz = computeLogicalCanvasSize(settings_.size, dpi);
    int newW = newSz.cx;
    int newH = newSz.cy;

    POINT rawPt = computeAnchoredRawOrigin(resizeAnchor_, oldX, oldY, oldW, oldH, newW, newH, anchorVisualCenter);
    int targetX = rawPt.x;
    int targetY = rawPt.y;

    RenderStatsSnapshot snap = renderer_.snapshotStats();
    VisualBounds vb = snap.visualBounds;
    if (!vb.valid) {
        std::lock_guard<std::mutex> lk(coreMtx_);
        vb = settings_.visualBounds;
    }

    if (clampToWork) {
        POINT center{
            rawPt.x + static_cast<int>(std::llround(kCanonicalStageCenterX * newW)),
            rawPt.y + static_cast<int>(std::llround(kCanonicalStageCenterY * newH))
        };
        RECT wa = getWorkAreaForPointOrDefault(true, center, hwnd_);
        POINT clamped = computeWorkAreaClampedOrigin(rawPt.x, rawPt.y, newW, newH, vb, wa);
        targetX = clamped.x;
        targetY = clamped.y;
    }

    updateAuthRect(targetX, targetY, newW, newH);
    {
        std::lock_guard<std::mutex> lk(coreMtx_);
        settings_.hasX = true;
        settings_.hasY = true;
        settings_.x = targetX;
        settings_.y = targetY;
        if (vb.valid) {
            settings_.visualBounds = vb;
        }
    }
    if (!verifyMode_) scheduleSettingsSave(250);

    // Atomic geometry transfer: RenderThread builds pixel buffer & posts WM_APP_COMMIT_RESIZE_FRAME to UI thread.
    renderer_.setWindowCanvasTarget(newW, newH, static_cast<float>(dpi) / 96.0f, true, targetX, targetY);
}

void PetApplication::clampWindowToWorkArea(bool savePos) {
    if (!hwnd_) return;
    renderer_.cancelPendingResizePosition();

    RECT rc{};
    if (!GetWindowRect(hwnd_, &rc)) return;
    int hwndW = std::max(1L, rc.right - rc.left);
    int hwndH = std::max(1L, rc.bottom - rc.top);
    int curX = authRectValid_ ? authX_ : rc.left;
    int curY = authRectValid_ ? authY_ : rc.top;
    int w = authRectValid_ ? authW_ : hwndW;
    int h = authRectValid_ ? authH_ : hwndH;

    RenderStatsSnapshot snap = renderer_.snapshotStats();
    VisualBounds vb = snap.visualBounds;
    if (!vb.valid) {
        std::lock_guard<std::mutex> lk(coreMtx_);
        vb = settings_.visualBounds;
    }
    float lFrac = vb.valid ? vb.left : 0.25f;
    float tFrac = vb.valid ? vb.top : 0.12f;
    float rFrac = vb.valid ? vb.right : 0.75f;
    float bFrac = vb.valid ? vb.bottom : 0.94f;

    int visL = static_cast<int>(std::round(lFrac * w));
    int visT = static_cast<int>(std::round(tFrac * h));
    int visR = static_cast<int>(std::round(rFrac * w));
    int visB = static_cast<int>(std::round(bFrac * h));

    POINT center{curX + (visL + visR) / 2, curY + (visT + visB) / 2};
    RECT wa = getWorkAreaForPointOrDefault(true, center, hwnd_);
    POINT clamped = computeWorkAreaClampedOrigin(curX, curY, w, h, vb, wa);

    updateAuthRect(clamped.x, clamped.y, w, h);

    if (w == hwndW && h == hwndH) {
        if (clamped.x != rc.left || clamped.y != rc.top) {
            SetWindowPos(hwnd_, nullptr, clamped.x, clamped.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
    } else {
        UINT dpi = GetDpiForWindow(hwnd_);
        if (dpi == 0) dpi = 96;
        renderer_.setWindowCanvasTarget(w, h, static_cast<float>(dpi) / 96.0f, true, clamped.x, clamped.y);
    }

    if (savePos) {
        {
            std::lock_guard<std::mutex> lk(coreMtx_);
            settings_.hasX = true;
            settings_.hasY = true;
            settings_.x = clamped.x;
            settings_.y = clamped.y;
            if (vb.valid) {
                settings_.visualBounds = vb;
            }
        }
        if (!verifyMode_) scheduleSettingsSave(250);
    }
}

std::string PetApplication::checkZOrderNow() const {
    if (!hwnd_ || !IsWindowVisible(hwnd_) || IsIconic(hwnd_)) return "hidden";
    if ((GetWindowLongPtrW(hwnd_, GWL_EXSTYLE) & WS_EX_TOPMOST) == 0) return "topmost-lost";

    RECT petRc{};
    if (!GetWindowRect(hwnd_, &petRc)) return "hidden";
    DWORD selfPid = GetCurrentProcessId();

    HWND cand = GetWindow(hwnd_, GW_HWNDPREV);
    for (int i = 0; cand && cand != hwnd_ && i < 4096; ++i) {
        DWORD pid = 0;
        GetWindowThreadProcessId(cand, &pid);
        if (pid != selfPid && IsWindowVisible(cand) && !IsIconic(cand) &&
            (GetWindowLongPtrW(cand, GWL_EXSTYLE) & WS_EX_TOPMOST) == 0) {
            RECT other{}, inter{};
            if (GetWindowRect(cand, &other) && IntersectRect(&inter, &petRc, &other)) {
                DWORD cloak = 0;
                if (FAILED(DwmGetWindowAttribute(cand, DWMWA_CLOAKED, &cloak, sizeof(cloak))) || cloak == 0) {
                    return "ordinary-window-above";
                }
            }
        }
        cand = GetWindow(cand, GW_HWNDPREV);
    }
    return cand == nullptr ? "ok" : "unknown";
}

void PetApplication::scheduleZOrderCheck(DWORD delayMs) {
    if (!hwnd_) return;
    SetTimer(hwnd_, kTimerZOrderRepair, delayMs, nullptr);
}

void PetApplication::runZOrderCheckAndRepair(const char* trigger) {
    std::string state = checkZOrderNow();
    {
        std::lock_guard<std::mutex> lk(coreMtx_);
        zOrderState_ = state;
    }
    if (state != "topmost-lost" && state != "ordinary-window-above") return;
    if (isLocked_) return;

    int64_t nowMs = static_cast<int64_t>(NowMonotonicMs());
    if ((nowMs - lastZOrderFixMs_) < 300) return;

    // 2-step HWND_BOTTOM -> HWND_TOPMOST Z-order reinsertion without focus theft
    SetWindowPos(hwnd_, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    lastZOrderFixMs_ = nowMs;
    std::string afterState = checkZOrderNow();
    {
        std::lock_guard<std::mutex> lk(coreMtx_);
        ++zOrderFixCount_;
        zOrderState_ = afterState;
    }

    Json d = Json::object();
    d["before"] = state;
    d["after"] = afterState;
    d["trigger"] = trigger ? trigger : "event";
    config_.recordIdleRing("zorder-repair", d);
}

void PetApplication::scheduleSettingsSave(DWORD delayMs) {
    if (!hwnd_ || verifyMode_) return;
    SetTimer(hwnd_, kTimerSaveDebounce, delayMs, nullptr);
}

void PetApplication::flushSettingsSaveNow() {
    if (verifyMode_) return;
    AppSettings copy = getSettingsCopy();
    config_.saveSettings(copy);
}

AppSettings PetApplication::getSettingsCopy() const {
    std::lock_guard<std::mutex> lk(coreMtx_);
    return settings_;
}

AppSettings PetApplication::applySettingsPatch(const Json& patch) {
    bool sizeChanged = false;
    bool rateChanged = false;
    bool opChanged = false;
    bool throughChanged = false;
    bool audioChanged = false;
    bool startupChanged = false;
    AppSettings next;

    {
        std::lock_guard<std::mutex> lk(coreMtx_);
        if (const Json& v = patch.get("size"); v.isNumber()) {
            int nv = std::clamp(static_cast<int>(std::llround(v.asNum(settings_.size))), 96, 2048);
            if (nv != settings_.size) { settings_.size = nv; sizeChanged = true; }
        }
        if (const Json& v = patch.get("opacity"); v.isNumber()) {
            int nv = std::clamp(static_cast<int>(std::llround(v.asNum(settings_.opacity))), 0, 100);
            if (nv != settings_.opacity) { settings_.opacity = nv; opChanged = true; }
        }
        if (const Json& v = patch.get("playbackRate"); v.isNumber()) {
            double nv = std::clamp(v.asNum(settings_.playbackRate), 0.5, 2.0);
            nv = std::round(nv * 20.0) / 20.0;
            if (std::abs(nv - settings_.playbackRate) > 1e-6) { settings_.playbackRate = nv; rateChanged = true; }
        }
        if (const Json& v = patch.get("clickThrough"); v.isBool()) {
            bool nv = v.asBool(settings_.clickThrough);
            if (nv != settings_.clickThrough) { settings_.clickThrough = nv; throughChanged = true; }
        }
        if (const Json& v = patch.get("audioEnabled"); v.isBool()) {
            bool nv = v.asBool(settings_.audioEnabled);
            if (nv != settings_.audioEnabled) { settings_.audioEnabled = nv; audioChanged = true; }
        }
        if (const Json& v = patch.get("launchOnStartup"); v.isBool()) {
            bool nv = v.asBool(settings_.launchOnStartup);
            if (nv != settings_.launchOnStartup) { settings_.launchOnStartup = nv; startupChanged = true; }
        }
        next = settings_;
    }

    if (sizeChanged) applyWindowSizeAndPosition(true, true);
    if (rateChanged) renderer_.setPlaybackRate(next.playbackRate);
    if (opChanged) applyOpacityAndAudioPause();
    if (throughChanged) applyClickThroughEffective();
    if (startupChanged) config_.syncStartupRegistry(next.launchOnStartup, startupVbsPath_);
    if (audioChanged) {
        if (next.audioEnabled) {
            audioMeter_.start([](void* ctx, bool active, double peak, bool jump, bool devChg, const std::string& st) {
                auto* self = static_cast<PetApplication*>(ctx);
                {
                    std::lock_guard<std::mutex> lk(self->asyncMtx_);
                    self->pendingAudio_.dirty = true;
                    self->pendingAudio_.available = (st.find("未") == std::string::npos && st.find("失败") == std::string::npos);
                    self->pendingAudio_.active = active;
                    self->pendingAudio_.peak = peak;
                    self->pendingAudio_.suddenJump |= jump;
                    self->pendingAudio_.deviceChanged |= devChg;
                    self->pendingAudio_.status = st;
                }
                if (self->hwnd_) PostMessageW(self->hwnd_, WM_APP_AUDIO_UPDATE, 0, 0);
            }, this);
        } else {
            audioMeter_.stop();
            {
                std::lock_guard<std::mutex> lk(coreMtx_);
                audioAvailable_ = false;
                audioActive_ = false;
                audioStatus_ = "已关闭";
                behavior_.setAudioActive(false, 0.0);
            }
        }
    }

    scheduleSettingsSave(250);
    settingsHost_.notifyRemoteChanged(next);
    return next;
}

AppSettings PetApplication::recoverDisplayAndControls() {
    resizeAnchor_.active = false;
    renderer_.cancelPendingResizePosition();
    {
        std::lock_guard<std::mutex> lk(coreMtx_);
        settings_.opacity = 100;
        settings_.clickThrough = false;
        behavior_.setPaused(false);
    }
    lastHoverAlpha_ = 255;
    applyOpacityAndAudioPause();
    applyClickThroughEffective();
    renderer_.setPaused(false);
    if (hwnd_ && !verifyMode_) ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    clampWindowToWorkArea(true);
    if (!verifyMode_) runZOrderCheckAndRepair("recover");
    AppSettings next = getSettingsCopy();
    flushSettingsSaveNow();
    if (!verifyMode_) settingsHost_.notifyRemoteChanged(next);
    showHintText("已恢复显示和操作", 1600);
    return next;
}

void PetApplication::updateTrayTooltip() {
    AppSettings s = getSettingsCopy();
    std::wstring tip = L"大肥鱼 · 右键喂鱼，双击找回";
    if (s.opacity <= 0) tip = L"大肥鱼 (隐藏 0%) · 双击托盘恢复";
    else if (s.clickThrough) tip = L"大肥鱼 (穿透中) · 右键可关闭";
    trayMenu_.updateTrayTooltip(tip);
}

HttpResponse PetApplication::handleHttp(const std::string& method, const std::string& path, const Json* bodyOrNull) {
    int64_t nowMs = NowEpochMs();
    if (method == "GET" && path == "/health") {
        RenderStatsSnapshot rstats = renderer_.snapshotStats();
        AppSettings s = getSettingsCopy();
        RECT wrc{};
        if (hwnd_) GetWindowRect(hwnd_, &wrc);
        Json root = Json::object();
        root["ok"] = true;
        root["app"] = "FatFishPet";
        root["pid"] = static_cast<int64_t>(GetCurrentProcessId());
        root["version"] = "1.0.1-native";
        root["backend"] = "native-gpu-burst-avx2-ulw";
        root["dataDir"] = WideToUtf8(config_.dataDir());
        root["uptimeSec"] = static_cast<double>(NowEpochMs() - startEpochMs_) / 1000.0;

        {
            std::lock_guard<std::mutex> lk(coreMtx_);
            root["state"] = behavior_.currentState(nowMs);
            root["stateSource"] = behavior_.currentStateSource(nowMs);
            root["agentThinking"] = behavior_.isAgentThinking(nowMs);
            root["audioStatus"] = audioStatus_;

            const QueuedRequest& qr = behavior_.queued();
            if (qr.valid) {
                Json qj = Json::object();
                qj["id"] = qr.id;
                qj["source"] = qr.source;
                qj["reason"] = qr.reason;
                qj["sequence"] = static_cast<int64_t>(qr.sequence);
                root["queued"] = std::move(qj);
            } else {
                root["queued"] = nullptr;
            }

            const ChatGptState cg = behavior_.chatgpt();
            Json cgj = Json::object();
            cgj["available"] = cg.available;
            cgj["state"] = cg.state;
            cgj["source"] = cg.source;
            cgj["reason"] = cg.reason;
            if (!cg.stats.isNull()) cgj["stats"] = cg.stats;
            root["chatgpt"] = std::move(cgj);

            root["behavior"] = behavior_.describeBehavior(nowMs);
            root["zOrder"] = zOrderState_;
            root["zOrderFixCount"] = zOrderFixCount_;
            root["audio"] = Json::object();
            root["audio"]["available"] = audioAvailable_;
            root["audio"]["active"] = audioActive_;
            root["audio"]["status"] = audioStatus_;
        }

        root["audioEnabled"] = s.audioEnabled;
        root["size"] = static_cast<int64_t>(s.size);
        root["requestedSize"] = static_cast<int64_t>(s.size);
        root["opacity"] = static_cast<int64_t>(s.opacity);
        root["playbackRate"] = s.playbackRate;
        root["clickThrough"] = s.clickThrough;
        root["alwaysOnTop"] = (hwnd_ && (GetWindowLongPtrW(hwnd_, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0);
        root["topmostLevel"] = "screen-saver";

        Json ws = Json::object();
        ws["size"] = static_cast<int64_t>(s.size);
        ws["opacity"] = static_cast<int64_t>(s.opacity);
        ws["playbackRate"] = s.playbackRate;
        ws["clickThrough"] = s.clickThrough;
        ws["audioEnabled"] = s.audioEnabled;
        ws["launchOnStartup"] = s.launchOnStartup;
        ws["x"] = static_cast<int64_t>(wrc.left);
        ws["y"] = static_cast<int64_t>(wrc.top);
        ws["width"] = static_cast<int64_t>(wrc.right - wrc.left);
        ws["height"] = static_cast<int64_t>(wrc.bottom - wrc.top);
        root["settings"] = ws;

        Json cs = Json::object();
        cs["id"] = rstats.clipId;
        cs["generation"] = static_cast<int64_t>(rstats.generation);
        cs["source"] = rstats.source;
        cs["phase"] = rstats.phase;
        cs["durationSec"] = rstats.durationSec;
        cs["effectiveRate"] = rstats.effectiveRate;
        cs["currentKeyframe"] = static_cast<int64_t>(rstats.currentKeyframe);
        cs["totalKeyframes"] = static_cast<int64_t>(rstats.totalKeyframes);
        cs["interpT"] = rstats.interpT;
        cs["presentedFrames"] = static_cast<int64_t>(rstats.presentedFrames);
        cs["refreshHz"] = rstats.refreshHz;
        cs["deviceLostCount"] = static_cast<int64_t>(rstats.deviceLostCount);
        cs["hwDecodeFrames"] = static_cast<int64_t>(rstats.hwDecodeFrames);
        cs["swFallbackFrames"] = static_cast<int64_t>(rstats.swFallbackFrames);
        cs["avgDecodeUs"] = rstats.avgDecodeUs;
        cs["avgFlowUs"] = rstats.avgFlowUs;
        cs["avgDrawUs"] = rstats.avgDrawUs;
        cs["avgPresentUs"] = rstats.avgPresentUs;
        cs["avgWaitUs"] = rstats.avgWaitUs;
        cs["dirtyW"] = rstats.dirtyW;
        cs["dirtyH"] = rstats.dirtyH;
        cs["roiW"] = rstats.roiW;
        cs["roiH"] = rstats.roiH;
        cs["staticSkips"] = static_cast<int64_t>(rstats.staticSkips);
        cs["renderThreadTid"] = static_cast<int64_t>(rstats.renderThreadTid);
        cs["gpuAdapter"] = rstats.gpuAdapter;
        root["clip"] = cs;
        root["currentClip"] = cs;

        root["recentEvents"] = config_.recentIdleEvents();
        return HttpResponse{200, root.dump()};
    }

    if (method == "GET" && path == "/state") {
        Json st;
        {
            std::lock_guard<std::mutex> lk(coreMtx_);
            st = behavior_.describeBehavior(nowMs);
        }
        st["ok"] = true;
        st["clipId"] = renderer_.snapshotStats().clipId;
        return HttpResponse{200, st.dump()};
    }

    if (method == "POST" && path == "/state" && bodyOrNull) {
        std::string st = bodyOrNull->get("state").asStr();
        const Json& lv = bodyOrNull->get("level");
        bool hasLv = lv.isNumber();
        double level = hasLv ? lv.asNum(0.0) : 0.0;
        int ttl = bodyOrNull->get("ttlMs").asInt(7000);
        bool demo = bodyOrNull->get("demo").asBool(false);
        std::string curSt;
        {
            std::lock_guard<std::mutex> lk(coreMtx_);
            behavior_.setExternalState(st, hasLv, level, ttl, demo);
            curSt = behavior_.currentState(NowEpochMs());
        }
        {
            std::lock_guard<std::mutex> lk(asyncMtx_);
            pendingHttpActions_.push_back("__pump__");
        }
        if (hwnd_) PostMessageW(hwnd_, WM_APP_HTTP_ACTION, 0, 0);
        Json ok = Json::object();
        ok["ok"] = true;
        ok["state"] = curSt;
        return HttpResponse{200, ok.dump()};
    }

    if (method == "POST" && path == "/action" && bodyOrNull) {
        std::string action = bodyOrNull->get("action").asStr();
        if (action == "clip") {
            std::string cid = bodyOrNull->get("clipId").asStr();
            if (!cid.empty()) action = "clip:" + cid;
        }
        std::string hint;
        if (action == "settings" || action == "recover") {
            {
                std::lock_guard<std::mutex> lk(asyncMtx_);
                pendingHttpActions_.push_back(action);
            }
            if (hwnd_) PostMessageW(hwnd_, WM_APP_HTTP_ACTION, 0, 0);
            Json ok = Json::object();
            ok["ok"] = true;
            ok["action"] = action;
            return HttpResponse{200, ok.dump()};
        }
        bool actOk = false;
        {
            std::lock_guard<std::mutex> lk(coreMtx_);
            actOk = behavior_.performAction(action, pak_, hint);
        }
        if (!actOk) {
            return HttpResponse{400, R"({"ok":false,"error":"unknown action"})"};
        }
        {
            std::lock_guard<std::mutex> lk(asyncMtx_);
            pendingHttpActions_.push_back(hint.empty() ? "__pump__" : ("__hint__:" + hint));
        }
        if (hwnd_) PostMessageW(hwnd_, WM_APP_HTTP_ACTION, 0, 0);
        Json ok = Json::object();
        ok["ok"] = true;
        ok["hint"] = hint;
        return HttpResponse{200, ok.dump()};
    }

    return HttpResponse{404, R"({"ok":false,"error":"not found"})"};
}

LRESULT CALLBACK PetApplication::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    PetApplication* self = reinterpret_cast<PetApplication*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<PetApplication*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
    return self->handleMessage(hwnd, msg, wParam, lParam);
}

LRESULT PetApplication::handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (taskbarCreatedMsg_ != 0 && msg == taskbarCreatedMsg_) {
        trayMenu_.attachTray(hwnd, appIconSmall_ ? appIconSmall_ : appIconBig_, L"大肥鱼 · 右键喂鱼，双击找回");
        updateTrayTooltip();
        return 0;
    }

    if (sysMonitor_.handleWindowMessage(msg, wParam, lParam)) {
        return 0;
    }

    switch (msg) {
        case WM_INPUT: {
            UINT sz = 0;
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, nullptr, &sz, sizeof(RAWINPUTHEADER)) == 0 && sz > 0 && sz <= 256) {
                BYTE buf[256]{};
                if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, buf, &sz, sizeof(RAWINPUTHEADER)) == sz) {
                    auto* ri = reinterpret_cast<const RAWINPUT*>(buf);
                    if (ri->header.dwType == RIM_TYPEMOUSE) {
                        if ((ri->data.mouse.usButtonFlags & RI_MOUSE_LEFT_BUTTON_UP) != 0 && lbuttonDown_) {
                            PostMessageW(hwnd, WM_LBUTTONUP, 0, 0);
                        }
                        POINT pt{};
                        if (GetCursorPos(&pt)) {
                            int64_t nowMs = static_cast<int64_t>(NowMonotonicMs());
                            UINT dpi = GetDpiForWindow(hwnd);
                            if (dpi == 0) dpi = 96;
                            if ((nowMs - lastHoverSignalMs_) >= 32) {
                                lastHoverSignalMs_ = nowMs;
                                std::lock_guard<std::mutex> lk(coreMtx_);
                                behavior_.onPointerActivity(MulDiv(pt.x, 96, dpi), MulDiv(pt.y, 96, dpi), dragging_);
                            }

                            RECT wrc{};
                            if (GetWindowRect(hwnd, &wrc)) {
                                bool inside = (pt.x >= wrc.left && pt.x < wrc.right && pt.y >= wrc.top && pt.y < wrc.bottom);
                                hoverInsideWindow_ = inside;
                                if (inside && !settings_.clickThrough && !dragging_) {
                                    int rcW = static_cast<int>(std::max(1L, wrc.right - wrc.left));
                                    int rcH = static_cast<int>(std::max(1L, wrc.bottom - wrc.top));
                                    float u = static_cast<float>(pt.x - wrc.left) / static_cast<float>(rcW);
                                    float v = static_cast<float>(pt.y - wrc.top) / static_cast<float>(rcH);
                                    renderer_.setCursorProbeNorm(true, u, v, rcW, rcH);
                                    SetTimer(hwnd, kTimerHoverDecay, 120, nullptr);
                                } else if (!inside) {
                                    renderer_.setCursorProbeNorm(false, 0.5f, 0.5f, 0, 0);
                                    if (!settings_.clickThrough && lastHoverAlpha_ != 0) {
                                        lastHoverAlpha_ = 0;
                                        applyClickThroughEffective();
                                    }
                                }
                            }
                        }
                    }
                }
            }
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }

        case WM_APP_HOVER_ALPHA: {
            lastHoverAlpha_ = static_cast<uint8_t>(wParam & 0xFFu);
            if (!dragging_) applyClickThroughEffective();
            return 0;
        }

        case WM_LBUTTONDOWN: {
            if (!settings_.clickThrough) {
                lbuttonDown_ = true;
                dragging_ = false;
                lbuttonDownTimeMs_ = static_cast<int64_t>(NowMonotonicMs());
                dragStartDpi_ = GetDpiForWindow(hwnd);
                if (dragStartDpi_ == 0) dragStartDpi_ = 96;
                GetCursorPos(&dragDownScreen_);
                dragLastScreen_ = dragDownScreen_;
                RECT wrc{};
                GetWindowRect(hwnd, &wrc);
                dragStartWin_ = POINT{wrc.left, wrc.top};
                SetCapture(hwnd);
            }
            return 0;
        }

        case WM_MOUSEMOVE: {
            if (lbuttonDown_ && !settings_.clickThrough) {
                POINT pt{};
                if (GetCursorPos(&pt)) {
                    UINT dpi = GetDpiForWindow(hwnd);
                    if (dpi == 0) dpi = 96;
                    int totDx = pt.x - dragDownScreen_.x;
                    int totDy = pt.y - dragDownScreen_.y;
                    if (!dragging_) {
                        double distDip = std::hypot(totDx * 96.0 / dpi, totDy * 96.0 / dpi);
                        if (distDip >= 6.0) {
                            dragging_ = true;
                            pendingSingleClick_ = false;
                            KillTimer(hwnd, kTimerSingleClick);
                            resizeAnchor_.active = false;
                            renderer_.cancelPendingResizePosition();
                            RECT curWrc{};
                            if (GetWindowRect(hwnd, &curWrc)) {
                                dragStartWin_ = POINT{curWrc.left, curWrc.top};
                                dragDownScreen_ = pt;
                                totDx = 0;
                                totDy = 0;
                                updateAuthRect(curWrc.left, curWrc.top, curWrc.right - curWrc.left, curWrc.bottom - curWrc.top);
                            }
                        }
                    }
                    if (dragging_) {
                        int nx = dragStartWin_.x + totDx;
                        int ny = dragStartWin_.y + totDy;
                        // SWP_NOSIZE prevents DPI transition drift across mixed-DPI monitors!
                        SetWindowPos(hwnd, nullptr, nx, ny, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                        RECT postRc{};
                        if (GetWindowRect(hwnd, &postRc)) {
                            updateAuthRect(postRc.left, postRc.top, postRc.right - postRc.left, postRc.bottom - postRc.top);
                        }
                        dragLastScreen_ = pt;
                    }
                }
            }
            return 0;
        }

        case WM_CAPTURECHANGED: {
            if (reinterpret_cast<HWND>(lParam) != hwnd && (lbuttonDown_ || dragging_)) {
                bool wasDrag = dragging_;
                lbuttonDown_ = false;
                dragging_ = false;
                if (wasDrag) {
                    resizeAnchor_.active = false;
                    syncAuthRectFromHwnd();
                    UINT dropDpi = GetDpiForWindow(hwnd);
                    if (dropDpi != 0 && dropDpi != dragStartDpi_) {
                        applyWindowSizeAndPosition(true, true, dropDpi);
                        resizeAnchor_.active = false;
                    } else {
                        clampWindowToWorkArea(true);
                    }
                }
            }
            return 0;
        }

        case WM_LBUTTONUP: {
            if (lbuttonDown_) {
                bool wasDrag = dragging_;
                int64_t holdMs = static_cast<int64_t>(NowMonotonicMs()) - lbuttonDownTimeMs_;
                lbuttonDown_ = false;
                dragging_ = false;
                if (GetCapture() == hwnd) ReleaseCapture();
                if (wasDrag) {
                    resizeAnchor_.active = false;
                    syncAuthRectFromHwnd();
                    POINT ptEnd{};
                    GetCursorPos(&ptEnd);
                    RECT wrcBefore{}, wrcAfter{};
                    GetWindowRect(hwnd, &wrcBefore);
                    UINT dropDpi = GetDpiForWindow(hwnd);
                    if (dropDpi != 0 && dropDpi != dragStartDpi_) {
                        applyWindowSizeAndPosition(true, true, dropDpi);
                        resizeAnchor_.active = false;
                    } else {
                        clampWindowToWorkArea(true);
                    }
                    int netDx = (authRectValid_ ? authX_ : wrcBefore.left) - dragStartWin_.x;
                    int netDy = (authRectValid_ ? authY_ : wrcBefore.top) - dragStartWin_.y;
                    if (netDx == 0 && netDy == 0) {
                        GetWindowRect(hwnd, &wrcAfter);
                        netDx = wrcAfter.left - dragStartWin_.x;
                        netDy = wrcAfter.top - dragStartWin_.y;
                    }
                    if (netDx == 0 && netDy == 0) {
                        netDx = ptEnd.x - dragDownScreen_.x;
                        netDy = ptEnd.y - dragDownScreen_.y;
                    }
                    {
                        std::lock_guard<std::mutex> lk(coreMtx_);
                        behavior_.onDragMovedPx(netDx, netDy);
                    }
                    pumpNextBehaviorClip(false);
                } else if (holdMs < 600) {
                    POINT ptUp{};
                    GetCursorPos(&ptUp);
                    UINT dpi = GetDpiForWindow(hwnd);
                    if (dpi == 0) dpi = 96;
                    if (pendingSingleClick_ &&
                        std::hypot((ptUp.x - pendingClickScreen_.x) * 96.0 / dpi,
                                   (ptUp.y - pendingClickScreen_.y) * 96.0 / dpi) < 8.0) {
                        pendingSingleClick_ = false;
                        KillTimer(hwnd, kTimerSingleClick);
                        std::string hint;
                        bool ok = false;
                        {
                            std::lock_guard<std::mutex> lk(coreMtx_);
                            ok = behavior_.performAction("feed", pak_, hint);
                        }
                        if (ok) {
                            if (!hint.empty()) showHintText(hint, 1600);
                            pumpNextBehaviorClip(false);
                        }
                    } else {
                        pendingSingleClick_ = true;
                        pendingClickScreen_ = ptUp;
                        SetTimer(hwnd, kTimerSingleClick, 230, nullptr);
                    }
                }
            }
            return 0;
        }

        case WM_MOUSEWHEEL: {
            if (!settings_.clickThrough && !dragging_) {
                int64_t nowMs = static_cast<int64_t>(NowMonotonicMs());
                if ((nowMs - lastWheelMs_) >= 1200) {
                    lastWheelMs_ = nowMs;
                    std::string hint;
                    bool ok = false;
                    {
                        std::lock_guard<std::mutex> lk(coreMtx_);
                        ok = behavior_.performAction("bubbles", pak_, hint);
                    }
                    if (ok) {
                        if (!hint.empty()) showHintText(hint, 1600);
                        pumpNextBehaviorClip(false);
                    }
                }
            }
            return 0;
        }

        case WM_RBUTTONUP: {
            POINT pt{};
            GetCursorPos(&pt);
            TrayMenuCallbacks tcb;
            tcb.onPerformAction = [this](const std::string& act) {
                std::string hint;
                bool ok = false;
                {
                    std::lock_guard<std::mutex> lk(coreMtx_);
                    ok = behavior_.performAction(act, pak_, hint);
                }
                if (ok) {
                    if (!hint.empty()) showHintText(hint, 1800);
                    pumpNextBehaviorClip(false);
                }
            };
            tcb.onPlayClip = [this](const std::string& cid) {
                bool ok = false;
                {
                    std::lock_guard<std::mutex> lk(coreMtx_);
                    ok = behavior_.queueClip(cid, "manual", "menu", true);
                }
                if (ok) {
                    showHintText(cid, 1600);
                    pumpNextBehaviorClip(false);
                }
            };
            tcb.onOpenSettings = [this]() { PostMessageW(hwnd_, WM_APP_OPEN_SETTINGS, 0, 0); };
            tcb.onSetClickThrough = [this](bool en) {
                Json p = Json::object();
                p["clickThrough"] = en;
                applySettingsPatch(p);
            };
            tcb.onSetSize = [this](int sz) {
                Json p = Json::object();
                p["size"] = static_cast<int64_t>(sz);
                applySettingsPatch(p);
            };
            tcb.onSetAudioEnabled = [this](bool en) {
                Json p = Json::object();
                p["audioEnabled"] = en;
                applySettingsPatch(p);
            };
            tcb.onReconnectAudio = [this]() {
                if (!settings_.audioEnabled) return;
                audioMeter_.stop();
                audioMeter_.start([](void* ctx, bool active, double peak, bool jump, bool devChg, const std::string& st) {
                    auto* self = static_cast<PetApplication*>(ctx);
                    {
                        std::lock_guard<std::mutex> lk(self->asyncMtx_);
                        self->pendingAudio_.dirty = true;
                        self->pendingAudio_.available = (st.find("未") == std::string::npos && st.find("失败") == std::string::npos);
                        self->pendingAudio_.active = active;
                        self->pendingAudio_.peak = peak;
                        self->pendingAudio_.suddenJump |= jump;
                        self->pendingAudio_.deviceChanged |= devChg;
                        self->pendingAudio_.status = st;
                    }
                    if (self->hwnd_) PostMessageW(self->hwnd_, WM_APP_AUDIO_UPDATE, 0, 0);
                }, this);
            };
            tcb.onDemoState = [this](const std::string& st) {
                {
                    std::lock_guard<std::mutex> lk(coreMtx_);
                    behavior_.setExternalState(st, false, 0.0, 7000, true);
                }
                showHintText("状态演示: " + st, 1800);
                pumpNextBehaviorClip(false);
            };
            tcb.onRecoverDisplay = [this]() { recoverDisplayAndControls(); };
            tcb.onCopyApiConfig = [this]() {
                AppSettings s = getSettingsCopy();
                Json cfg = Json::object();
                cfg["url"] = "http://127.0.0.1:" + std::to_string(httpServer_.port() ? httpServer_.port() : static_cast<uint16_t>(s.port));
                cfg["token"] = s.token;
                cfg["authorization"] = "Bearer " + s.token;
                setClipboardUtf8(hwnd_, cfg.dump(2));
                showHintText("已复制接入配置", 1800);
            };
            tcb.onOpenIntegrationDoc = [this]() {
                std::wstring docPath = repoRoot_ + L"\\integration.md";
                ShellExecuteW(nullptr, L"open", docPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            };
            tcb.onQuit = [this]() { PostQuitMessage(0); };

            AppSettings sSnap;
            BehaviorEngine bSnap;
            CurrentClipStatus cSnap;
            bool availSnap = false;
            std::string stSnap;
            {
                std::lock_guard<std::mutex> lk(coreMtx_);
                sSnap = settings_;
                bSnap = behavior_;
                cSnap = currClip_;
                availSnap = audioAvailable_;
                stSnap = audioStatus_;
            }
            trayMenu_.showContextMenu(
                hwnd, pt, pak_, sSnap, bSnap, cSnap,
                availSnap, stSnap, httpServer_.port(), tcb);
            return 0;
        }

        case WM_APP_TRAY_CALLBACK: {
            UINT ev = LOWORD(lParam);
            if (ev == WM_LBUTTONDBLCLK) {
                recoverDisplayAndControls();
            } else if (ev == WM_RBUTTONUP || ev == WM_CONTEXTMENU || ev == NIN_SELECT || ev == WM_LBUTTONUP) {
                SendMessageW(hwnd, WM_RBUTTONUP, 0, 0);
            }
            return 0;
        }

        case WM_APP_OPEN_SETTINGS: {
            SettingsHostCallbacks sc;
            sc.getCurrentSettings = [this]() { return getSettingsCopy(); };
            sc.applyPatch = [this](const Json& p) { return applySettingsPatch(p); };
            sc.recoverDisplayAndControls = [this]() { return recoverDisplayAndControls(); };
            sc.onError = [this](const std::string& e) {
                Json d = Json::object();
                d["error"] = e;
                config_.logEdge("settings-window-error", d);
            };
            sc.onClosed = [this]() { updateTrayTooltip(); };
            settingsHost_.openOrFocus(hwnd, repoRoot_, webViewUserDataDir_, std::move(sc));
            return 0;
        }

        case WM_APP_RENDER_CLIP_EVENT: {
            std::vector<PendingClipEvent> evs;
            {
                std::lock_guard<std::mutex> lk(asyncMtx_);
                evs.swap(pendingClipEvents_);
            }
            for (const auto& ev : evs) {
                if (ev.loopEnd) {
                    {
                        std::lock_guard<std::mutex> lk(coreMtx_);
                        behavior_.tick(NowEpochMs());
                    }
                    pumpNextBehaviorClip(true);
                } else {
                    std::lock_guard<std::mutex> lk(coreMtx_);
                    if (ev.gen >= currClip_.generation) {
                        currClip_.id = ev.id;
                        currClip_.generation = ev.gen;
                        currClip_.source = ev.source;
                        currClip_.phase = "playing";
                    }
                }
            }
            return 0;
        }

        case WM_APP_COMMIT_RESIZE_FRAME: {
            commitResizeFrameOnUiThread(static_cast<uint64_t>(wParam));
            return 0;
        }

        case WM_APP_RENDER_CLIP_FAILED: {
            std::vector<std::pair<std::string, std::string>> fails;
            {
                std::lock_guard<std::mutex> lk(asyncMtx_);
                fails.swap(pendingClipFailures_);
            }
            for (const auto& f : fails) {
                {
                    std::lock_guard<std::mutex> lk(coreMtx_);
                    behavior_.onClipFailed(f.first);
                }
                Json d = Json::object();
                d["clip"] = f.first;
                d["error"] = f.second;
                config_.logEdge("clip-decode-failed", d);
            }
            pumpNextBehaviorClip(true);
            return 0;
        }

        case WM_APP_AUDIO_UPDATE: {
            PendingAudio pa;
            {
                std::lock_guard<std::mutex> lk(asyncMtx_);
                pa = pendingAudio_;
                pendingAudio_.dirty = false;
                pendingAudio_.suddenJump = false;
                pendingAudio_.deviceChanged = false;
            }
            if (pa.dirty) {
                {
                    std::lock_guard<std::mutex> lk(coreMtx_);
                    audioAvailable_ = pa.available;
                    audioActive_ = pa.active;
                    audioStatus_ = pa.status;
                    behavior_.setAudioActive(pa.active, pa.peak);
                    if (pa.suddenJump) behavior_.onSuddenAudioPeak(pa.peak);
                    behavior_.tick(NowEpochMs());
                }
                pumpNextBehaviorClip(false);
            }
            return 0;
        }

        case WM_APP_CHATGPT_UPDATE: {
            ChatGptState st;
            bool dirty = false;
            {
                std::lock_guard<std::mutex> lk(asyncMtx_);
                if (pendingChatGptDirty_) {
                    st = pendingChatGpt_;
                    dirty = true;
                    pendingChatGptDirty_ = false;
                }
            }
            if (dirty) {
                {
                    std::lock_guard<std::mutex> lk(coreMtx_);
                    behavior_.setChatGptState(st);
                    behavior_.tick(NowEpochMs());
                }
                pumpNextBehaviorClip(false);
            }
            return 0;
        }

        case WM_APP_HTTP_ACTION: {
            std::vector<std::string> acts;
            {
                std::lock_guard<std::mutex> lk(asyncMtx_);
                acts.swap(pendingHttpActions_);
            }
            for (const auto& a : acts) {
                if (a == "settings") PostMessageW(hwnd, WM_APP_OPEN_SETTINGS, 0, 0);
                else if (a == "recover") recoverDisplayAndControls();
                else if (a.rfind("__hint__:", 0) == 0) {
                    showHintText(a.substr(9), 1800);
                    pumpNextBehaviorClip(false);
                } else {
                    pumpNextBehaviorClip(false);
                }
            }
            return 0;
        }

        case WM_WINDOWPOSCHANGED: {
            const auto* wp = reinterpret_cast<const WINDOWPOS*>(lParam);
            if (wp && !(wp->flags & SWP_NOZORDER)) {
                scheduleZOrderCheck(60);
            }
            break;
        }

        case WM_DPICHANGED: {
            renderer_.refreshDisplayTopology();
            if (!dragging_) {
                UINT newDpi = static_cast<UINT>(HIWORD(wParam));
                applyWindowSizeAndPosition(true, true, newDpi);
            }
            return 0;
        }

        case WM_DISPLAYCHANGE: {
            renderer_.refreshDisplayTopology();
            if (!dragging_) {
                resizeAnchor_.active = false;
                clampWindowToWorkArea(true);
            }
            return 0;
        }

        case WM_SETTINGCHANGE: {
            reducedMotion_ = queryPrefersReducedMotion();
            renderer_.setReducedMotion(reducedMotion_);
            return 0;
        }

        case WM_TIMER: {
            if (wParam == kTimerSingleClick) {
                KillTimer(hwnd, kTimerSingleClick);
                if (pendingSingleClick_) {
                    pendingSingleClick_ = false;
                    std::string hint;
                    bool ok = false;
                    {
                        std::lock_guard<std::mutex> lk(coreMtx_);
                        const bool isSleep = (behavior_.currentState(NowEpochMs()) == "sleeping");
                        ok = behavior_.performAction(isSleep ? "wake" : "pet", pak_, hint);
                    }
                    if (ok) {
                        if (!hint.empty()) showHintText(hint, 1600);
                        pumpNextBehaviorClip(false);
                    }
                }
                return 0;
            }
            if (wParam == kTimerHousekeeping) {
                if (!isLocked_ && !dragging_) {
                    sysMonitor_.sampleLoadAndIdleNow();
                }
                {
                    std::lock_guard<std::mutex> lk(coreMtx_);
                    behavior_.tick(NowEpochMs());
                }
                pumpNextBehaviorClip(false);
                runZOrderCheckAndRepair("housekeeping");
                return 0;
            }
            if (wParam == kTimerZOrderRepair) {
                KillTimer(hwnd, kTimerZOrderRepair);
                runZOrderCheckAndRepair("window-event");
                return 0;
            }
            if (wParam == kTimerSaveDebounce) {
                KillTimer(hwnd, kTimerSaveDebounce);
                flushSettingsSaveNow();
                return 0;
            }
            if (wParam == kTimerHoverDecay) {
                KillTimer(hwnd, kTimerHoverDecay);
                POINT pt{};
                RECT wrc{};
                if (!GetCursorPos(&pt) || !GetWindowRect(hwnd, &wrc) ||
                    pt.x < wrc.left || pt.x >= wrc.right || pt.y < wrc.top || pt.y >= wrc.bottom) {
                    renderer_.setCursorProbeNorm(false, 0.5f, 0.5f);
                    if (!settings_.clickThrough && lastHoverAlpha_ != 0) {
                        lastHoverAlpha_ = 0;
                        applyClickThroughEffective();
                    }
                }
                return 0;
            }
            break;
        }

        case WM_ENDSESSION:
        case WM_CLOSE:
            flushSettingsSaveNow();
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            hwnd_ = nullptr;
            PostQuitMessage(0);
            return 0;

        default:
            break;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int PetApplication::runResizeVerification(HINSTANCE hInst, const std::wstring& outReportPath) {
    std::wstring repoRoot = GetRepoRootDirectory();
    PakArchive pak;
    std::string err;
    if (!pak.load(repoRoot + L"\\assets\\fatfish.pak", err)) {
        Json fail = Json::object();
        fail["ok"] = false;
        fail["error"] = "pak_load_failed: " + err;
        std::string s = fail.dump(2);
        WriteFileAtomic(outReportPath, s.data(), s.size());
        return 2;
    }

    PetApplication app;
    app.hInst_ = hInst;
    app.verifyMode_ = true;
    app.settings_ = AppSettings{};
    app.settings_.size = 426;
    app.settings_.opacity = 100;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = PetApplication::wndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"FatFishPetVerifyResizeWnd";
    RegisterClassExW(&wc);

    HDC hdc = GetDC(nullptr);
    UINT dpi = hdc ? static_cast<UINT>(GetDeviceCaps(hdc, LOGPIXELSX)) : 96u;
    if (hdc) ReleaseDC(nullptr, hdc);
    if (dpi == 0) dpi = 96;

    SIZE initSz = computeLogicalCanvasSize(426, dpi);
    RECT wa = getWorkAreaForPointOrDefault(false, POINT{0, 0}, nullptr);
    int initX = wa.left + std::max<int>(0, ((static_cast<int>(wa.right - wa.left) - initSz.cx) / 2));
    int initY = wa.top + std::max<int>(0, ((static_cast<int>(wa.bottom - wa.top) - initSz.cy) / 2));

    // Isolated WS_POPUP: WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, NEVER WS_VISIBLE!
    app.hwnd_ = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        wc.lpszClassName,
        L"FatFishResizeVerify",
        WS_POPUP,
        initX, initY, initSz.cx, initSz.cy,
        nullptr, nullptr, hInst, &app);
    if (!app.hwnd_) {
        UnregisterClassW(wc.lpszClassName, hInst);
        return 3;
    }
    app.updateAuthRect(initX, initY, initSz.cx, initSz.cy);

    RenderCallbacks rcb;
    rcb.onResizeFrameReady = [&app](uint64_t seq) -> bool {
        return app.hwnd_ && PostMessageW(app.hwnd_, WM_APP_COMMIT_RESIZE_FRAME, static_cast<WPARAM>(seq), 0) != FALSE;
    };
    if (!app.renderer_.start(app.hwnd_, &pak, std::move(rcb), err)) {
        DestroyWindow(app.hwnd_);
        UnregisterClassW(wc.lpszClassName, hInst);
        return 4;
    }
    app.renderer_.setWindowCanvasTarget(initSz.cx, initSz.cy, static_cast<float>(dpi) / 96.0f, false, initX, initY);
    app.renderer_.requestClip("原地左转奔跑", "manual", 1, true);

    auto pumpForMs = [&](int ms, auto&& sampleFn) {
        double endMs = NowMonotonicMs() + ms;
        MSG msg{};
        while (NowMonotonicMs() < endMs) {
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            sampleFn();
            Sleep(1);
        }
    };
    auto waitSettled = [&](int maxMs) {
        double endMs = NowMonotonicMs() + maxMs;
        MSG msg{};
        while (NowMonotonicMs() < endMs) {
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            RenderStatsSnapshot st = app.renderer_.snapshotStats();
            RECT rc{};
            GetWindowRect(app.hwnd_, &rc);
            if (st.targetGeomSeq > 0 && st.appliedGeomSeq == st.targetGeomSeq &&
                (rc.right - rc.left) == app.authW_ && (rc.bottom - rc.top) == app.authH_) {
                return true;
            }
            Sleep(2);
        }
        return false;
    };

    pumpForMs(250, []() {});
    double origCenterX = static_cast<double>(initX) + kCanonicalStageCenterX * initSz.cx;
    double origCenterY = static_cast<double>(initY) + kCanonicalStageCenterY * initSz.cy;

    struct TupleRect { int x, y, w, h; uint64_t seq; };
    std::mutex histMtx;
    std::vector<TupleRect> history;
    history.push_back(TupleRect{initX, initY, initSz.cx, initSz.cy, 1});

    std::atomic<bool> zeroTorn{true};
    std::string tornDetail;
    std::atomic<int> samples{0};
    std::atomic<bool> stopSampler{false};

    auto recordAuthSnapshot = [&]() {
        RenderStatsSnapshot st = app.renderer_.snapshotStats();
        std::lock_guard<std::mutex> hlk(histMtx);
        history.push_back(TupleRect{app.authX_, app.authY_, app.authW_, app.authH_, st.targetGeomSeq});
    };
    auto sampleCheck = [&]() {
        RECT rc{};
        if (!GetWindowRect(app.hwnd_, &rc)) return;
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;
        samples.fetch_add(1);
        std::lock_guard<std::mutex> hlk(histMtx);
        bool matched = false;
        for (const auto& t : history) {
            if (t.x == rc.left && t.y == rc.top && t.w == w && t.h == h) {
                matched = true;
                break;
            }
        }
        if (!matched) {
            zeroTorn.store(false);
            if (tornDetail.empty()) {
                tornDetail = "torn(" + std::to_string(rc.left) + "," + std::to_string(rc.top) + "," + std::to_string(w) + "," + std::to_string(h) + ")";
            }
        }
    };

    std::thread bgSampler([&]() {
        while (!stopSampler.load()) {
            sampleCheck();
            Sleep(1);
        }
    });

    // Test 1: High-frequency burst across wide size range with concurrent GetWindowRect sampling
    const int burstSizes[] = {520, 610, 700, 880, 1100, 920, 640, 490, 320, 380, 560, 780, 960, 620, 460, 340, 426};
    for (int sz : burstSizes) {
        {
            std::lock_guard<std::mutex> lk(app.coreMtx_);
            app.settings_.size = sz;
        }
        app.applyWindowSizeAndPosition(true, true, dpi);
        recordAuthSnapshot();
        pumpForMs(8, sampleCheck);
    }
    bool burstSettled = waitSettled(2000);
    // Test 1b: 0ms back-to-back rapid flood to stress staleResizeAborts & ABA
    const int floodSizes[] = {550, 680, 820, 980, 740, 510, 630, 790, 426};
    for (int sz : floodSizes) {
        {
            std::lock_guard<std::mutex> lk(app.coreMtx_);
            app.settings_.size = sz;
        }
        app.applyWindowSizeAndPosition(true, true, dpi);
        recordAuthSnapshot();
    }
    bool floodSettled = waitSettled(2000);
    stopSampler.store(true);
    if (bgSampler.joinable()) bgSampler.join();
    sampleCheck();
    RenderStatsSnapshot stBurst = app.renderer_.snapshotStats();
    RECT rcAfterBurst{};
    GetWindowRect(app.hwnd_, &rcAfterBurst);
    int burstDriftX = std::abs(rcAfterBurst.left - initX);
    int burstDriftY = std::abs(rcAfterBurst.top - initY);
    bool burstPass = burstSettled && floodSettled && zeroTorn.load() && samples.load() >= 15 &&
                     burstDriftX <= 1 && burstDriftY <= 1 && (rcAfterBurst.right - rcAfterBurst.left) == initSz.cx;

    // Test 2: Extreme sizes 96 -> 440 -> 2048 -> 440 -> 96
    bool extremePass = true;
    const int extSizes[] = {96, 440, 2048, 440, 96};
    for (int sz : extSizes) {
        {
            std::lock_guard<std::mutex> lk(app.coreMtx_);
            app.settings_.size = sz;
        }
        app.applyWindowSizeAndPosition(true, true, dpi);
        SIZE expSz = computeLogicalCanvasSize(sz, dpi);
        bool okS = waitSettled(2500);
        RECT rcS{};
        GetWindowRect(app.hwnd_, &rcS);
        if (!okS || (rcS.right - rcS.left) != expSz.cx || (rcS.bottom - rcS.top) != expSz.cy) {
            extremePass = false;
        }
    }
    // Return to 426 cleanly
    {
        std::lock_guard<std::mutex> lk(app.coreMtx_);
        app.settings_.size = 426;
    }
    app.applyWindowSizeAndPosition(true, true, dpi);
    waitSettled(2000);

    // Test 3: Opacity == 0% resize & recover
    {
        std::lock_guard<std::mutex> lk(app.coreMtx_);
        app.settings_.opacity = 0;
    }
    app.applyOpacityAndAudioPause();
    pumpForMs(60, []() {});
    {
        std::lock_guard<std::mutex> lk(app.coreMtx_);
        app.settings_.size = 720;
    }
    app.applyWindowSizeAndPosition(true, true, dpi);
    bool zeroOpSettled = waitSettled(2000);
    RECT rcZero{};
    GetWindowRect(app.hwnd_, &rcZero);
    SIZE exp720 = computeLogicalCanvasSize(720, dpi);
    bool zeroOpPass = zeroOpSettled && (rcZero.right - rcZero.left) == exp720.cx && (rcZero.bottom - rcZero.top) == exp720.cy;
    app.recoverDisplayAndControls();
    waitSettled(2000);

    // Test 4: Bottom-right edge clamp rebound + micro-jitter (<6 DIP) vs real drag (>=6 DIP) + recoverDisplayAndControls reset
    app.resizeAnchor_.active = false;
    {
        std::lock_guard<std::mutex> lk(app.coreMtx_);
        app.settings_.size = 426;
    }
    SIZE sz426 = computeLogicalCanvasSize(426, dpi);
    int edgeX = wa.right - static_cast<int>(std::round(0.76 * sz426.cx));
    int edgeY = wa.bottom - static_cast<int>(std::round(0.95 * sz426.cy));
    SetWindowPos(app.hwnd_, nullptr, edgeX, edgeY, sz426.cx, sz426.cy, SWP_NOZORDER | SWP_NOACTIVATE);
    app.updateAuthRect(edgeX, edgeY, sz426.cx, sz426.cy);
    app.renderer_.setWindowCanvasTarget(sz426.cx, sz426.cy, static_cast<float>(dpi) / 96.0f, true, edgeX, edgeY);
    waitSettled(1500);

    {
        std::lock_guard<std::mutex> lk(app.coreMtx_);
        app.settings_.size = 800;
    }
    app.applyWindowSizeAndPosition(true, true, dpi);
    waitSettled(2000);
    RECT rc800{};
    GetWindowRect(app.hwnd_, &rc800);
    bool clampedPushedLeftTop = (rc800.left < edgeX && rc800.top < edgeY);

    // Micro-jitter (< 6 DIP): does NOT reset resizeAnchor_, so shrink rebounds to original (edgeX, edgeY).
    bool microAnchorStillActive = app.resizeAnchor_.active;
    {
        std::lock_guard<std::mutex> lk(app.coreMtx_);
        app.settings_.size = 426;
    }
    app.applyWindowSizeAndPosition(true, true, dpi);
    waitSettled(2000);
    RECT rcRebound{};
    GetWindowRect(app.hwnd_, &rcRebound);
    bool reboundPass = clampedPushedLeftTop && microAnchorStillActive &&
                       std::abs(rcRebound.left - edgeX) <= 1 && std::abs(rcRebound.top - edgeY) <= 1;

    // Real drag transition (>= 6 DIP): resets resizeAnchor_ & cancels pending pos; subsequent resize anchors at dragged location
    int draggedX = edgeX - 80;
    int draggedY = edgeY - 60;
    app.resizeAnchor_.active = false;
    app.renderer_.cancelPendingResizePosition();
    SetWindowPos(app.hwnd_, nullptr, draggedX, draggedY, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    app.updateAuthRect(draggedX, draggedY, sz426.cx, sz426.cy);
    {
        std::lock_guard<std::mutex> lk(app.coreMtx_);
        app.settings_.size = 560;
    }
    app.applyWindowSizeAndPosition(true, true, dpi);
    waitSettled(2000);
    {
        std::lock_guard<std::mutex> lk(app.coreMtx_);
        app.settings_.size = 426;
    }
    app.applyWindowSizeAndPosition(true, true, dpi);
    waitSettled(2000);
    RECT rcAfterDrag{};
    GetWindowRect(app.hwnd_, &rcAfterDrag);
    bool dragResetPass = std::abs(rcAfterDrag.left - draggedX) <= 1 && std::abs(rcAfterDrag.top - draggedY) <= 1;

    // Recover reset test: edge-clamped 800 -> recoverDisplayAndControls() -> 426 centers on clamped 800 instead of pre-recover anchor
    app.resizeAnchor_.active = false;
    SetWindowPos(app.hwnd_, nullptr, edgeX, edgeY, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    app.updateAuthRect(edgeX, edgeY, sz426.cx, sz426.cy);
    {
        std::lock_guard<std::mutex> lk(app.coreMtx_);
        app.settings_.size = 800;
    }
    app.applyWindowSizeAndPosition(true, true, dpi);
    waitSettled(2000);
    RECT rcPreRecover{};
    GetWindowRect(app.hwnd_, &rcPreRecover);
    app.recoverDisplayAndControls();
    waitSettled(2000);
    {
        std::lock_guard<std::mutex> lk(app.coreMtx_);
        app.settings_.size = 426;
    }
    app.applyWindowSizeAndPosition(true, true, dpi);
    waitSettled(2000);
    RECT rcPostRecover{};
    GetWindowRect(app.hwnd_, &rcPostRecover);
    double expPostRecCx = static_cast<double>(rcPreRecover.left) + kCanonicalStageCenterX * (rcPreRecover.right - rcPreRecover.left);
    double actPostRecCx = static_cast<double>(rcPostRecover.left) + kCanonicalStageCenterX * (rcPostRecover.right - rcPostRecover.left);
    bool recoverResetPass = std::abs(expPostRecCx - actPostRecCx) <= 2.0 && rcPostRecover.left < edgeX;

    // Clean stop stress check
    app.renderer_.stop();
    app.releaseUiCommitDib();
    DestroyWindow(app.hwnd_);
    app.hwnd_ = nullptr;
    UnregisterClassW(wc.lpszClassName, hInst);

    bool allOk = burstPass && extremePass && zeroOpPass && reboundPass && dragResetPass && recoverResetPass;
    Json rep = Json::object();
    rep["ok"] = allOk;
    rep["dpi"] = static_cast<int64_t>(dpi);
    rep["samples"] = static_cast<int64_t>(samples.load());
    rep["zeroTorn"] = zeroTorn.load();
    rep["tornDetail"] = tornDetail;
    rep["staleResizeAborts"] = static_cast<int64_t>(stBurst.staleResizeAborts);
    rep["burstSettled"] = burstSettled;
    rep["floodSettled"] = floodSettled;
    rep["burstDriftX"] = static_cast<int64_t>(burstDriftX);
    rep["burstDriftY"] = static_cast<int64_t>(burstDriftY);
    rep["burstPass"] = burstPass;
    rep["extremePass"] = extremePass;
    rep["zeroOpPass"] = zeroOpPass;
    rep["clampedPushedLeftTop"] = clampedPushedLeftTop;
    rep["reboundPass"] = reboundPass;
    rep["dragResetPass"] = dragResetPass;
    rep["recoverResetPass"] = recoverResetPass;
    rep["origCenterX"] = origCenterX;
    rep["origCenterY"] = origCenterY;
    std::string outJson = rep.dump(2);
    WriteFileAtomic(outReportPath, outJson.data(), outJson.size());
    return allOk ? 0 : 1;
}

}  // namespace ff
