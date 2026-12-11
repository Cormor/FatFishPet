#pragma once
#include "../core/config_log.h"
#include "../core/json.h"

#include <windows.h>
#include <functional>
#include <string>

namespace ff {

struct SettingsHostCallbacks {
    std::function<AppSettings()> getCurrentSettings;
    std::function<AppSettings(const Json& patch)> applyPatch;
    std::function<AppSettings()> recoverDisplayAndControls;
    std::function<void(const std::string& err)> onError;
    std::function<void()> onClosed;
};

class SettingsWindowHost {
public:
    ~SettingsWindowHost();

    void openOrFocus(HWND ownerHwnd, const std::wstring& repoRoot, const std::wstring& userDataDir, SettingsHostCallbacks cb);
    void notifyRemoteChanged(const AppSettings& s);
    void closeNow();
    bool isOpen() const { return hwnd_ != nullptr; }

private:
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    void createFallbackNativeControls(HWND hwnd);
    void updateFallbackValues(const AppSettings& s);
    void initWebView2Async(HWND hwnd);
    void destroyWindowAndWebView();
    void handleWebMessage(const std::wstring& jsonText);
    void postToWeb(const std::string& type, const Json& payload);

    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;
    std::wstring repoRoot_;
    std::wstring userDataDir_;
    SettingsHostCallbacks cb_;

    bool webReady_ = false;
    bool closingRequested_ = false;
    bool usingFallback_ = false;
    UINT_PTR readyTimeoutTimer_ = 0;

    // Fallback native controls (only created if WebView2 Runtime is missing or init fails)
    HWND fbThrough_ = nullptr;
    HWND fbOpacity_ = nullptr;
    HWND fbSize_ = nullptr;
    HWND fbRate_ = nullptr;
    HWND fbAudio_ = nullptr;
    HWND fbStartup_ = nullptr;

    struct WebViewState;
    WebViewState* wv_ = nullptr;
};

}  // namespace ff
