#pragma once
#include "../behavior/behavior_engine.h"
#include "../core/config_log.h"
#include "../core/pak_loader.h"

#include <windows.h>
#include <functional>
#include <string>

namespace ff {

struct TrayMenuCallbacks {
    std::function<void(const std::string& action)> onPerformAction;      // eat/pet/spin/bubble/toggleSleep/sleep/wake/clip
    std::function<void(const std::string& clipId)> onPlayClip;
    std::function<void()> onOpenSettings;
    std::function<void(bool clickThrough)> onSetClickThrough;
    std::function<void(int sizePx)> onSetSize;
    std::function<void(bool audioEnabled)> onSetAudioEnabled;
    std::function<void()> onReconnectAudio;
    std::function<void(const std::string& demoState)> onDemoState;
    std::function<void()> onRecoverDisplay;
    std::function<void()> onCopyApiConfig;
    std::function<void()> onOpenIntegrationDoc;
    std::function<void()> onQuit;
};

class TrayAndContextMenu {
public:
    ~TrayAndContextMenu();

    bool attachTray(HWND hwnd, HICON icon, const std::wstring& tooltip);
    void detachTray();
    void updateTrayTooltip(const std::wstring& tooltip);

    void showContextMenu(
        HWND hwnd, POINT screenPt, const PakArchive& pak,
        const AppSettings& settings, const BehaviorEngine& behavior,
        const CurrentClipStatus& currClip, bool audioAvailable, const std::string& audioStatusText,
        uint16_t httpPort, const TrayMenuCallbacks& cb);

private:
    HWND hwnd_ = nullptr;
    bool trayAdded_ = false;
    UINT trayId_ = 1001;
};

}  // namespace ff
