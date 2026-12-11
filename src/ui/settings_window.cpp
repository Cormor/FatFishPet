#include "settings_window.h"
#include "../core/common.h"
#include "WebView2.h"

#include <shlwapi.h>
#include <wrl/client.h>
#include <atomic>
#include <cstring>
#include <cwchar>

#pragma comment(lib, "WebView2LoaderStatic.lib")

namespace ff {

using Microsoft::WRL::ComPtr;

namespace {

constexpr wchar_t kSettingsWndClass[] = L"FatFishPetSettingsWnd";
constexpr UINT_PTR kTimerReadyTimeout = 1;
constexpr UINT_PTR kTimerAutoCloseDestroy = 2;

constexpr UINT kFbIdThrough = 4001;
constexpr UINT kFbIdOpacity = 4002;
constexpr UINT kFbIdSize = 4003;
constexpr UINT kFbIdRate = 4004;
constexpr UINT kFbIdAudio = 4005;
constexpr UINT kFbIdStartup = 4006;
constexpr UINT kFbIdRecover = 4007;
constexpr UINT kFbIdSave = 4008;
constexpr UINT kFbIdClose = 4009;

template <typename Interface, typename Fn>
class WvCallback final : public Interface {
public:
    explicit WvCallback(Fn fn) : fn_(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == __uuidof(Interface)) {
            *ppv = static_cast<Interface*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --refs_;
        if (r == 0) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT a1, auto a2) { return fn_(a1, a2); }
private:
    std::atomic<ULONG> refs_{1};
    Fn fn_;
};

// Explicit non-template-auto COM wrappers for strict C++20 MSVC WebView2 interfaces
class EnvCompletedHandler final : public ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler {
public:
    explicit EnvCompletedHandler(std::function<HRESULT(HRESULT, ICoreWebView2Environment*)> fn) : fn_(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler) {
            *ppv = static_cast<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --refs_; if (r == 0) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT res, ICoreWebView2Environment* env) override { return fn_(res, env); }
private:
    std::atomic<ULONG> refs_{1};
    std::function<HRESULT(HRESULT, ICoreWebView2Environment*)> fn_;
};

class CtrlCompletedHandler final : public ICoreWebView2CreateCoreWebView2ControllerCompletedHandler {
public:
    explicit CtrlCompletedHandler(std::function<HRESULT(HRESULT, ICoreWebView2Controller*)> fn) : fn_(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler) {
            *ppv = static_cast<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --refs_; if (r == 0) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT res, ICoreWebView2Controller* ctrl) override { return fn_(res, ctrl); }
private:
    std::atomic<ULONG> refs_{1};
    std::function<HRESULT(HRESULT, ICoreWebView2Controller*)> fn_;
};

class WebMsgHandler final : public ICoreWebView2WebMessageReceivedEventHandler {
public:
    explicit WebMsgHandler(std::function<void(const std::wstring&)> fn) : fn_(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_ICoreWebView2WebMessageReceivedEventHandler) {
            *ppv = static_cast<ICoreWebView2WebMessageReceivedEventHandler*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --refs_; if (r == 0) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) override {
        LPWSTR src = nullptr;
        if (SUCCEEDED(args->get_Source(&src)) && src) {
            std::wstring s(src);
            CoTaskMemFree(src);
            std::wstring ls = ToLowerWide(s);
            if (ls.rfind(L"https://fatfish.local/", 0) != 0) return S_OK;
        } else {
            return S_OK;
        }
        LPWSTR msg = nullptr;
        if (SUCCEEDED(args->TryGetWebMessageAsString(&msg)) && msg) {
            std::wstring w(msg);
            CoTaskMemFree(msg);
            fn_(w);
        }
        return S_OK;
    }
private:
    std::atomic<ULONG> refs_{1};
    std::function<void(const std::wstring&)> fn_;
};

class NavFilterHandler final : public ICoreWebView2NavigationStartingEventHandler {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_ICoreWebView2NavigationStartingEventHandler) {
            *ppv = static_cast<ICoreWebView2NavigationStartingEventHandler*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --refs_; if (r == 0) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) override {
        LPWSTR uri = nullptr;
        if (SUCCEEDED(args->get_Uri(&uri)) && uri) {
            std::wstring u = ToLowerWide(uri);
            CoTaskMemFree(uri);
            if (u.rfind(L"https://fatfish.local/", 0) != 0) {
                args->put_Cancel(TRUE);
            }
        }
        return S_OK;
    }
private:
    std::atomic<ULONG> refs_{1};
};

const wchar_t* kBridgeShimJs = LR"JS(
(() => {
  'use strict';
  if (window.petSettings) return;
  let seq = 1;
  const pending = new Map();
  const changeSubs = new Set();
  const closeSubs = new Set();
  const post = obj => window.chrome.webview.postMessage(JSON.stringify(obj));
  const rpc = (op, data) => new Promise((resolve, reject) => {
    const id = seq++;
    pending.set(id, { resolve, reject });
    post({ op, id, data: data || null });
  });
  window.chrome.webview.addEventListener('message', ev => {
    let msg = null;
    try { msg = typeof ev.data === 'string' ? JSON.parse(ev.data) : ev.data; } catch { return; }
    if (!msg) return;
    if (msg.type === 'reply' && pending.has(msg.id)) {
      const p = pending.get(msg.id);
      pending.delete(msg.id);
      if (msg.ok) p.resolve(msg.data);
      else p.reject(new Error(msg.error || 'settings rpc error'));
    } else if (msg.type === 'changed') {
      for (const fn of changeSubs) { try { fn(msg.data); } catch {} }
    } else if (msg.type === 'request-close') {
      for (const fn of closeSubs) { try { fn(); } catch {} }
    }
  });
  window.petSettings = Object.freeze({
    initial: () => rpc('initial'),
    update: patch => rpc('update', patch),
    recover: () => rpc('recover'),
    onChange: cb => {
      if (typeof cb !== 'function') throw new TypeError('需要回调函数');
      changeSubs.add(cb);
      return () => changeSubs.delete(cb);
    },
    onCloseRequest: cb => {
      if (typeof cb !== 'function') throw new TypeError('需要回调函数');
      closeSubs.add(cb);
      return () => closeSubs.delete(cb);
    },
    ready: () => post({ op: 'ready' }),
    failed: message => post({ op: 'failed', message: String(message || '').slice(0, 500) }),
    close: () => post({ op: 'close' }),
  });
})();
)JS";

Json settingsToJson(const AppSettings& s) {
    Json o = Json::object();
    o["size"] = static_cast<int64_t>(s.size);
    o["opacity"] = static_cast<int64_t>(s.opacity);
    o["clickThrough"] = s.clickThrough;
    o["playbackRate"] = s.playbackRate;
    o["audioEnabled"] = s.audioEnabled;
    o["launchOnStartup"] = s.launchOnStartup;
    return o;
}

}  // namespace

struct SettingsWindowHost::WebViewState {
    ComPtr<ICoreWebView2Environment> env;
    ComPtr<ICoreWebView2Controller> ctrl;
    ComPtr<ICoreWebView2> core;
    EventRegistrationToken msgToken{};
    EventRegistrationToken navToken{};
    bool alive = true;
};

SettingsWindowHost::~SettingsWindowHost() {
    closeNow();
}

void SettingsWindowHost::openOrFocus(HWND ownerHwnd, const std::wstring& repoRoot, const std::wstring& userDataDir, SettingsHostCallbacks cb) {
    owner_ = ownerHwnd;
    repoRoot_ = repoRoot;
    userDataDir_ = userDataDir;
    cb_ = std::move(cb);

    if (hwnd_ && IsWindow(hwnd_)) {
        ShowWindow(hwnd_, SW_RESTORE);
        ShowWindow(hwnd_, SW_SHOW);
        SetForegroundWindow(hwnd_);
        return;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kSettingsWndClass;
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = reinterpret_cast<HICON>(SendMessageW(ownerHwnd, WM_GETICON, ICON_BIG, 0));
    RegisterClassExW(&wc);

    UINT dpi = ownerHwnd ? GetDpiForWindow(ownerHwnd) : 96;
    if (dpi == 0) dpi = 96;
    int w = MulDiv(480, dpi, 96);
    int h = MulDiv(660, dpi, 96);

    RECT wa{};
    HMONITOR mon = ownerHwnd ? MonitorFromWindow(ownerHwnd, MONITOR_DEFAULTTONEAREST) : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (mon && GetMonitorInfoW(mon, &mi)) wa = mi.rcWork;
    else SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);

    int x = wa.left + std::max(0L, ((wa.right - wa.left) - w) / 2);
    int y = wa.top + std::max(0L, ((wa.bottom - wa.top) - h) / 2);

    webReady_ = false;
    closingRequested_ = false;
    usingFallback_ = false;

    // Created hidden (SW_HIDE) until ready() gate opens! Always WS_EX_TOPMOST | WS_EX_TOOLWINDOW.
    hwnd_ = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        kSettingsWndClass,
        L"大肥鱼 · 外观与操作",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_THICKFRAME,
        x, y, w, h,
        nullptr, nullptr, GetModuleHandleW(nullptr), this);
    if (!hwnd_) return;

    readyTimeoutTimer_ = SetTimer(hwnd_, kTimerReadyTimeout, 4500, nullptr);
    initWebView2Async(hwnd_);
}

void SettingsWindowHost::initWebView2Async(HWND hwnd) {
    EnsureDirectoryTree(userDataDir_);
    wv_ = new WebViewState();

    SetEnvironmentVariableW(
        L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS",
        L"--disable-background-timer-throttling");
    SetEnvironmentVariableW(L"WEBVIEW2_DEFAULT_BACKGROUND_COLOR", L"0x00000000");

    auto* envHandler = new EnvCompletedHandler([this, hwnd](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
        if (!wv_ || !wv_->alive || !IsWindow(hwnd)) return S_OK;
        if (FAILED(hr) || !env) {
            createFallbackNativeControls(hwnd);
            return S_OK;
        }
        wv_->env = env;
        auto* ctrlHandler = new CtrlCompletedHandler([this, hwnd](HRESULT chr, ICoreWebView2Controller* ctrl) -> HRESULT {
            if (!wv_ || !wv_->alive || !IsWindow(hwnd)) {
                if (ctrl) ctrl->Close();
                return S_OK;
            }
            if (FAILED(chr) || !ctrl) {
                createFallbackNativeControls(hwnd);
                return S_OK;
            }
            wv_->ctrl = ctrl;
            ctrl->get_CoreWebView2(wv_->core.ReleaseAndGetAddressOf());
            if (!wv_->core) {
                createFallbackNativeControls(hwnd);
                return S_OK;
            }

            RECT rc{};
            GetClientRect(hwnd, &rc);
            ctrl->put_Bounds(rc);
            ctrl->put_IsVisible(TRUE);

            ComPtr<ICoreWebView2Settings> st;
            if (SUCCEEDED(wv_->core->get_Settings(st.ReleaseAndGetAddressOf())) && st) {
                st->put_AreDefaultContextMenusEnabled(FALSE);
                st->put_AreDevToolsEnabled(FALSE);
                st->put_IsStatusBarEnabled(FALSE);
                st->put_IsBuiltInErrorPageEnabled(FALSE);
                st->put_IsWebMessageEnabled(TRUE);
            }

            ComPtr<ICoreWebView2_3> wv3;
            if (SUCCEEDED(wv_->core.As(&wv3)) && wv3) {
                wv3->SetVirtualHostNameToFolderMapping(
                    L"fatfish.local", repoRoot_.c_str(),
                    COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW);
            }

            auto* navFilter = new NavFilterHandler();
            wv_->core->add_NavigationStarting(navFilter, &wv_->navToken);
            navFilter->Release();

            auto* msgHandler = new WebMsgHandler([this](const std::wstring& msg) { handleWebMessage(msg); });
            wv_->core->add_WebMessageReceived(msgHandler, &wv_->msgToken);
            msgHandler->Release();

            wv_->core->AddScriptToExecuteOnDocumentCreated(kBridgeShimJs, nullptr);
            wv_->core->Navigate(L"https://fatfish.local/settings.html");
            return S_OK;
        });
        env->CreateCoreWebView2Controller(hwnd, ctrlHandler);
        ctrlHandler->Release();
        return S_OK;
    });

    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, userDataDir_.c_str(), nullptr, envHandler);
    envHandler->Release();
    if (FAILED(hr)) {
        createFallbackNativeControls(hwnd);
    }
}

void SettingsWindowHost::postToWeb(const std::string& type, const Json& payload) {
    if (!wv_ || !wv_->core) return;
    Json env = Json::object();
    env["type"] = type;
    env["data"] = payload;
    std::wstring w = Utf8ToWide(env.dump());
    wv_->core->PostWebMessageAsString(w.c_str());
}

void SettingsWindowHost::handleWebMessage(const std::wstring& jsonText) {
    if (!hwnd_ || !IsWindow(hwnd_)) return;
    Json msg;
    if (!JsonParser::parse(WideToUtf8(jsonText), msg) || !msg.isObject()) return;
    std::string op = msg.get("op").asStr();
    int64_t id = msg.get("id").asInt64(0);

    auto sendReply = [&](bool ok, const Json& data, const std::string& rerr) {
        if (!wv_ || !wv_->core) return;
        Json env = Json::object();
        env["type"] = "reply";
        env["id"] = id;
        env["ok"] = ok;
        if (ok) env["data"] = data;
        else env["error"] = rerr;
        wv_->core->PostWebMessageAsString(Utf8ToWide(env.dump()).c_str());
    };

    if (op == "initial") {
        AppSettings s = cb_.getCurrentSettings ? cb_.getCurrentSettings() : AppSettings{};
        sendReply(true, settingsToJson(s), "");
    } else if (op == "update") {
        const Json& data = msg.get("data");
        if (!data.isObject() || !cb_.applyPatch) {
            sendReply(false, Json(), "invalid patch");
            return;
        }
        AppSettings updated = cb_.applyPatch(data);
        sendReply(true, settingsToJson(updated), "");
    } else if (op == "recover") {
        AppSettings recovered = cb_.recoverDisplayAndControls ? cb_.recoverDisplayAndControls() : AppSettings{};
        sendReply(true, settingsToJson(recovered), "");
    } else if (op == "ready") {
        webReady_ = true;
        if (readyTimeoutTimer_ && hwnd_) {
            KillTimer(hwnd_, readyTimeoutTimer_);
            readyTimeoutTimer_ = 0;
        }
        ShowWindow(hwnd_, SW_SHOW);
        SetForegroundWindow(hwnd_);
    } else if (op == "failed") {
        if (cb_.onError) cb_.onError(msg.get("message").asStr());
        createFallbackNativeControls(hwnd_);
    } else if (op == "close") {
        destroyWindowAndWebView();
    }
}

void SettingsWindowHost::notifyRemoteChanged(const AppSettings& s) {
    if (!hwnd_ || !IsWindow(hwnd_)) return;
    if (usingFallback_) {
        updateFallbackValues(s);
    } else if (webReady_) {
        postToWeb("changed", settingsToJson(s));
    }
}

void SettingsWindowHost::closeNow() {
    destroyWindowAndWebView();
}

void SettingsWindowHost::destroyWindowAndWebView() {
    if (readyTimeoutTimer_ && hwnd_) {
        KillTimer(hwnd_, readyTimeoutTimer_);
        readyTimeoutTimer_ = 0;
    }
    if (wv_) {
        wv_->alive = false;
        if (wv_->core) {
            if (wv_->msgToken.value) wv_->core->remove_WebMessageReceived(wv_->msgToken);
            if (wv_->navToken.value) wv_->core->remove_NavigationStarting(wv_->navToken);
        }
        if (wv_->ctrl) wv_->ctrl->Close();
        wv_->core.Reset();
        wv_->ctrl.Reset();
        wv_->env.Reset();
        delete wv_;
        wv_ = nullptr;
    }
    if (hwnd_ && IsWindow(hwnd_)) {
        HWND h = hwnd_;
        hwnd_ = nullptr;
        DestroyWindow(h);
    }
    hwnd_ = nullptr;
    webReady_ = false;
    usingFallback_ = false;
    if (cb_.onClosed) cb_.onClosed();
}

void SettingsWindowHost::createFallbackNativeControls(HWND hwnd) {
    if (usingFallback_ || !hwnd || !IsWindow(hwnd)) return;
    usingFallback_ = true;
    if (readyTimeoutTimer_) {
        KillTimer(hwnd, readyTimeoutTimer_);
        readyTimeoutTimer_ = 0;
    }
    if (wv_) {
        wv_->alive = false;
        if (wv_->ctrl) wv_->ctrl->Close();
        wv_->core.Reset();
        wv_->ctrl.Reset();
        wv_->env.Reset();
        delete wv_;
        wv_ = nullptr;
    }

    HFONT font = reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    auto mk = [&](const wchar_t* cls, const wchar_t* txt, DWORD style, int x, int y, int w, int h, UINT id) {
        HWND c = CreateWindowExW(0, cls, txt, WS_CHILD | WS_VISIBLE | style, x, y, w, h,
                                 hwnd, reinterpret_cast<HMENU>(static_cast<uintptr_t>(id)),
                                 GetModuleHandleW(nullptr), nullptr);
        if (c) SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        return c;
    };

    mk(L"STATIC", L"外观与操作 (原生兼容模式)", 0, 20, 18, 360, 24, 0);
    fbThrough_ = mk(L"BUTTON", L"整鱼点击穿透", BS_AUTOCHECKBOX, 20, 54, 240, 24, kFbIdThrough);
    mk(L"STATIC", L"不透明度 (0-100):", 0, 20, 92, 160, 22, 0);
    fbOpacity_ = mk(L"EDIT", L"100", WS_BORDER | ES_NUMBER, 190, 90, 90, 24, kFbIdOpacity);
    mk(L"STATIC", L"画布尺寸 (96-2048):", 0, 20, 128, 160, 22, 0);
    fbSize_ = mk(L"EDIT", L"440", WS_BORDER | ES_NUMBER, 190, 126, 90, 24, kFbIdSize);
    mk(L"STATIC", L"整体速度 (0.50-2.00):", 0, 20, 164, 160, 22, 0);
    fbRate_ = mk(L"EDIT", L"1.00", WS_BORDER, 190, 162, 90, 24, kFbIdRate);
    fbAudio_ = mk(L"BUTTON", L"随系统播放声音进入说话动画", BS_AUTOCHECKBOX, 20, 204, 280, 24, kFbIdAudio);
    fbStartup_ = mk(L"BUTTON", L"登录时自动启动", BS_AUTOCHECKBOX, 20, 238, 240, 24, kFbIdStartup);

    mk(L"BUTTON", L"恢复可操作", 0, 20, 290, 120, 32, kFbIdRecover);
    mk(L"BUTTON", L"应用并保存", BS_DEFPUSHBUTTON, 155, 290, 120, 32, kFbIdSave);
    mk(L"BUTTON", L"完成", 0, 290, 290, 100, 32, kFbIdClose);

    if (cb_.getCurrentSettings) {
        updateFallbackValues(cb_.getCurrentSettings());
    }
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
}

void SettingsWindowHost::updateFallbackValues(const AppSettings& s) {
    if (!usingFallback_) return;
    SendMessageW(fbThrough_, BM_SETCHECK, s.clickThrough ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(fbAudio_, BM_SETCHECK, s.audioEnabled ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(fbStartup_, BM_SETCHECK, s.launchOnStartup ? BST_CHECKED : BST_UNCHECKED, 0);
    SetWindowTextW(fbOpacity_, std::to_wstring(s.opacity).c_str());
    SetWindowTextW(fbSize_, std::to_wstring(s.size).c_str());
    wchar_t rbuf[32]{};
    swprintf_s(rbuf, L"%.2f", s.playbackRate);
    SetWindowTextW(fbRate_, rbuf);
}

LRESULT CALLBACK SettingsWindowHost::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SettingsWindowHost* self = reinterpret_cast<SettingsWindowHost*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<SettingsWindowHost*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
        case WM_SIZE:
            if (self->wv_ && self->wv_->ctrl) {
                RECT rc{};
                GetClientRect(hwnd, &rc);
                self->wv_->ctrl->put_Bounds(rc);
            }
            return 0;
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            UINT dpi = GetDpiForWindow(hwnd);
            if (dpi == 0) dpi = 96;
            mmi->ptMinTrackSize.x = MulDiv(360, dpi, 96);
            mmi->ptMinTrackSize.y = MulDiv(500, dpi, 96);
            return 0;
        }
        case WM_TIMER:
            if (wParam == kTimerReadyTimeout && !self->webReady_) {
                if (self->cb_.onError) self->cb_.onError("WebView2 settings load timeout; falling back to native controls");
                self->createFallbackNativeControls(hwnd);
                return 0;
            }
            if (wParam == kTimerAutoCloseDestroy) {
                KillTimer(hwnd, kTimerAutoCloseDestroy);
                self->destroyWindowAndWebView();
                return 0;
            }
            return 0;
        case WM_COMMAND:
            if (self->usingFallback_) {
                UINT id = LOWORD(wParam);
                if (id == kFbIdClose) {
                    self->destroyWindowAndWebView();
                    return 0;
                }
                if (id == kFbIdRecover && self->cb_.recoverDisplayAndControls) {
                    self->updateFallbackValues(self->cb_.recoverDisplayAndControls());
                    return 0;
                }
                if (id == kFbIdSave && self->cb_.applyPatch) {
                    wchar_t obuf[32]{}, sbuf[32]{}, rbuf[32]{};
                    GetWindowTextW(self->fbOpacity_, obuf, 32);
                    GetWindowTextW(self->fbSize_, sbuf, 32);
                    GetWindowTextW(self->fbRate_, rbuf, 32);
                    Json patch = Json::object();
                    patch["clickThrough"] = (SendMessageW(self->fbThrough_, BM_GETCHECK, 0, 0) == BST_CHECKED);
                    patch["audioEnabled"] = (SendMessageW(self->fbAudio_, BM_GETCHECK, 0, 0) == BST_CHECKED);
                    patch["launchOnStartup"] = (SendMessageW(self->fbStartup_, BM_GETCHECK, 0, 0) == BST_CHECKED);
                    patch["opacity"] = static_cast<int64_t>(_wtoi(obuf));
                    patch["size"] = static_cast<int64_t>(_wtoi(sbuf));
                    patch["playbackRate"] = wcstod(rbuf, nullptr);
                    self->updateFallbackValues(self->cb_.applyPatch(patch));
                    return 0;
                }
            }
            break;
        case WM_CLOSE:
            if (self->webReady_ && self->wv_ && self->wv_->core && !self->closingRequested_) {
                self->closingRequested_ = true;
                self->postToWeb("request-close", Json::object());
                SetTimer(hwnd, kTimerAutoCloseDestroy, 1500, nullptr);
                return 0;
            }
            self->destroyWindowAndWebView();
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace ff
