#pragma once
#include "../behavior/behavior_engine.h"
#include <windows.h>
#include <functional>
#include <string>
#include <unordered_map>

namespace ff {

struct SignalHostCallbacks {
    std::function<void()> onZOrderCandidate;
    std::function<void(uint32_t pid, const std::string& procLower, bool isExplorerShell, bool petFg, bool fullscreen)> onForeground;
    std::function<void(uint32_t seq)> onClipboard;
    std::function<void(bool hasAc, bool acOnline, bool hasBat, double pct)> onPower;
    std::function<void(bool locked)> onSessionLock;
    std::function<void(const SystemSignals& load)> onLoadSample;
    std::function<void(uint32_t idleMs)> onInputIdle;
    std::function<void()> onDisplayOrTopologyChanged;
};

class SystemSignalsMonitor {
public:
    ~SystemSignalsMonitor();

    bool attachWindow(HWND hwnd, DWORD selfPid, SignalHostCallbacks cb);
    void detach();

    // Call from WndProc on WM_CLIPBOARDUPDATE / WM_POWERBROADCAST / WM_WTSSESSION_CHANGE / WM_DISPLAYCHANGE / timer
    bool handleWindowMessage(UINT msg, WPARAM wParam, LPARAM lParam);
    void sampleLoadAndIdleNow();
    void sampleForegroundNow();
    void samplePowerNow();

    static bool queryProcessInfo(DWORD pid, std::string& procLowerOut, bool& isExplorerShellOut, HWND hwnd);
    static bool isWindowTrueFullscreen(HWND hwnd, HWND selfHwnd);
    static bool isPetDesktopLayerWindow(HWND hwnd, DWORD selfPid);

private:
    static void CALLBACK winEventProc(
        HWINEVENTHOOK hook, DWORD event, HWND hwnd,
        LONG idObject, LONG idChild, DWORD idEventThread, DWORD dwmsEventTime);

    void onWinEvent(DWORD event, HWND hwnd, LONG idObject, LONG idChild, DWORD tid);
    void initNvmlLazy();
    void shutdownNvml();

    HWND hwnd_ = nullptr;
    DWORD selfPid_ = 0;
    SignalHostCallbacks cb_;

    HWINEVENTHOOK hookFg_ = nullptr;
    HWINEVENTHOOK hookMoveEnd_ = nullptr;
    HWINEVENTHOOK hookMinEnd_ = nullptr;
    HWINEVENTHOOK hookReorder_ = nullptr;
    HPOWERNOTIFY pwrAc_ = nullptr;
    HPOWERNOTIFY pwrBat_ = nullptr;
    bool clipRegistered_ = false;
    bool wtsRegistered_ = false;

    uint64_t prevIdleTime_ = 0;
    uint64_t prevKernelTime_ = 0;
    uint64_t prevUserTime_ = 0;
    bool hasPrevCpu_ = false;

    HWND lastFgHwnd_ = nullptr;
    DWORD lastFgPid_ = 0;
    bool lastFgFullscreen_ = false;

    struct CachedProc {
        std::string lowerName;
        int64_t tsMs = 0;
    };
    std::unordered_map<DWORD, CachedProc> procCache_;

    // Lazy NVML bindings
    HMODULE nvmlDll_ = nullptr;
    void* nvmlDevice_ = nullptr;
    bool nvmlProbed_ = false;
    using FnNvmlInit = int(*)();
    using FnNvmlShutdown = int(*)();
    using FnNvmlGetHandle = int(*)(unsigned int, void**);
    using FnNvmlGetUtil = int(*)(void*, void*);
    using FnNvmlGetTemp = int(*)(void*, int, unsigned int*);
    FnNvmlShutdown fnNvmlShutdown_ = nullptr;
    FnNvmlGetUtil fnNvmlGetUtil_ = nullptr;
    FnNvmlGetTemp fnNvmlGetTemp_ = nullptr;
};

}  // namespace ff
