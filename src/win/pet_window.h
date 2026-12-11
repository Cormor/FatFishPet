#pragma once
#include "../behavior/behavior_engine.h"
#include "../core/config_log.h"
#include "../core/pak_loader.h"
#include "../http/http_server.h"
#include "../renderer/d3d_engine.h"
#include "../signals/chatgpt_uia.h"
#include "../signals/system_signals.h"
#include "../signals/wasapi_meter.h"
#include "../ui/settings_window.h"
#include "../ui/tray_menu.h"

#include <windows.h>
#include <atomic>
#include <mutex>
#include <string>

namespace ff {

inline constexpr UINT WM_APP_OPEN_SETTINGS = WM_APP + 1;
inline constexpr UINT WM_APP_RENDER_CLIP_EVENT = WM_APP + 2;
inline constexpr UINT WM_APP_RENDER_CLIP_FAILED = WM_APP + 3;
inline constexpr UINT WM_APP_HOVER_ALPHA = WM_APP + 4;
inline constexpr UINT WM_APP_AUDIO_UPDATE = WM_APP + 5;
inline constexpr UINT WM_APP_CHATGPT_UPDATE = WM_APP + 6;
inline constexpr UINT WM_APP_SHOW_HINT = WM_APP + 7;
inline constexpr UINT WM_APP_HTTP_ACTION = WM_APP + 8;
inline constexpr UINT WM_APP_COMMIT_RESIZE_FRAME = WM_APP + 9;
inline constexpr UINT WM_APP_TRAY_CALLBACK = WM_APP + 10;

inline constexpr double kCanonicalStageCenterX = 0.50;
inline constexpr double kCanonicalStageCenterY = 0.55;

struct ResizeSessionAnchor {
    bool active = false;
    double centerX = 0.0;
    double centerY = 0.0;
};

SIZE computeLogicalCanvasSize(int sizePx, UINT dpi);
POINT computeAnchoredRawOrigin(ResizeSessionAnchor& anchor, int curX, int curY, int curW, int curH, int newW, int newH, bool anchorVisualCenter);
POINT computeWorkAreaClampedOrigin(int rawX, int rawY, int w, int h, const VisualBounds& vb, const RECT& wa);

class PetApplication {
public:
    ~PetApplication();

    int run(HINSTANCE hInst, bool openSettingsOnStart);
    static int runResizeVerification(HINSTANCE hInst, const std::wstring& outReportPath);

private:
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    bool initAll();
    void shutdownAll();

    // Window layout, bounds, drag & click-through
    void applyWindowSizeAndPosition(bool anchorVisualCenter, bool clampToWorkArea, UINT explicitDpi = 0);
    bool ensureUiCommitDibSize(int w, int h);
    void releaseUiCommitDib();
    bool commitResizeFrameOnUiThread(uint64_t seq);
    void updateAuthRect(int x, int y, int w, int h);
    void syncAuthRectFromHwnd();
    void applyClickThroughEffective();
    void applyOpacityAndAudioPause();
    void updateTrayTooltip();
    void clampWindowToWorkArea(bool savePos);

    // Z-Order short-circuit monitor & 2-step HWND_BOTTOM->HWND_TOPMOST self-repair
    std::string checkZOrderNow() const;
    void scheduleZOrderCheck(DWORD delayMs = 150);
    void runZOrderCheckAndRepair(const char* trigger);

    // Settings persistence + patch
    AppSettings getSettingsCopy() const;
    AppSettings applySettingsPatch(const Json& patch);
    AppSettings recoverDisplayAndControls();
    void flushSettingsSaveNow();
    void scheduleSettingsSave(DWORD delayMs = 250);

    // Behavior & Clip Orchestration
    void startClip(const std::string& clipId, const std::string& source, const std::string& reason, bool manualRestart);
    void pumpNextBehaviorClip(bool allowInterrupt);
    void showHintText(const std::string& utf8Text, int ms = 1800);

    // HTTP Bridge
    HttpResponse handleHttp(const std::string& method, const std::string& path, const Json* bodyOrNull);

    // Owned subsystems
    HINSTANCE hInst_ = nullptr;
    HWND hwnd_ = nullptr;
    HANDLE singleInstanceMutex_ = nullptr;
    HICON appIconBig_ = nullptr;
    HICON appIconSmall_ = nullptr;
    UINT taskbarCreatedMsg_ = 0;

    std::wstring repoRoot_;
    std::wstring pakPath_;
    std::wstring rulesPath_;
    std::wstring startupVbsPath_;
    std::wstring webViewUserDataDir_;

    PakArchive pak_;
    ConfigAndLog config_;
    BehaviorEngine behavior_;
    D3DEngine renderer_;
    SystemSignalsMonitor sysMonitor_;
    WasapiMeter audioMeter_;
    ChatGptUiaObserver chatgptObs_;
    TrayAndContextMenu trayMenu_;
    SettingsWindowHost settingsHost_;
    LocalHttpServer httpServer_;

    mutable std::mutex coreMtx_;
    AppSettings settings_;
    CurrentClipStatus currClip_;
    int generationCounter_ = 0;
    std::string zOrderState_ = "ok";
    int64_t lastZOrderFixMs_ = 0;
    int64_t zOrderFixCount_ = 0;
    int64_t startEpochMs_ = 0;

    bool effectiveClickThrough_ = false;
    uint8_t lastHoverAlpha_ = 255;
    bool hoverInsideWindow_ = false;
    int64_t lastHoverSignalMs_ = 0;

    // Audio & ChatGPT status cache for tray / HTTP /health
    bool audioAvailable_ = false;
    bool audioActive_ = false;
    std::string audioStatus_ = "等待初始化";
    bool reducedMotion_ = false;
    bool isLocked_ = false;
    bool verifyMode_ = false;

    // Authoritative target window geometry & session-scoped canonical resize anchor
    bool authRectValid_ = false;
    int authX_ = 0;
    int authY_ = 0;
    int authW_ = 440;
    int authH_ = 248;
    ResizeSessionAnchor resizeAnchor_{};

    HDC uiCommitScreenDc_ = nullptr;
    HDC uiCommitMemDc_ = nullptr;
    HBITMAP uiCommitDibBmp_ = nullptr;
    HGDIOBJ uiCommitOldBmp_ = nullptr;
    uint32_t* uiCommitBits_ = nullptr;
    int uiCommitW_ = 0;
    int uiCommitH_ = 0;

    // Drag & gesture tracking (6 DIP threshold, 230ms dblclick, 1200ms wheel, SWP_NOSIZE)
    bool lbuttonDown_ = false;
    bool dragging_ = false;
    int64_t lbuttonDownTimeMs_ = 0;
    bool pendingSingleClick_ = false;
    POINT pendingClickScreen_{};
    int64_t lastWheelMs_ = -1200;
    UINT dragStartDpi_ = 96;
    POINT dragDownScreen_{};
    POINT dragStartWin_{};
    POINT dragLastScreen_{};

    // Pending async notifications from worker threads -> UI thread
    struct PendingAudio {
        bool dirty = false;
        bool available = false;
        bool active = false;
        double peak = 0.0;
        bool suddenJump = false;
        bool deviceChanged = false;
        std::string status;
    } pendingAudio_;

    struct PendingClipEvent {
        std::string id;
        int gen = 0;
        std::string source;
        bool loopEnd = false;
    };
    struct PendingHint {
        std::string text;
        int ms = 1800;
    };

    std::mutex asyncMtx_;
    std::vector<PendingClipEvent> pendingClipEvents_;
    std::vector<std::pair<std::string, std::string>> pendingClipFailures_;
    std::vector<PendingHint> pendingHints_;
    std::vector<std::string> pendingHttpActions_;
    ChatGptState pendingChatGpt_;
    bool pendingChatGptDirty_ = false;
};

}  // namespace ff
