#include "system_signals.h"

#include <wtsapi32.h>
#include <dwmapi.h>
#include <algorithm>
#include <cstring>

#pragma comment(lib, "wtsapi32.lib")

namespace ff {

namespace {

SystemSignalsMonitor* g_sigInstance = nullptr;

// Helper struct matching nvmlUtilization_t (2 unsigned ints)
struct NvmlUtilRaw {
    unsigned int gpu;
    unsigned int memory;
};

std::string basenameLowerNoExt(const std::wstring& fullPath) {
    size_t slash = fullPath.find_last_of(L"\\/");
    std::wstring name = (slash == std::wstring::npos) ? fullPath : fullPath.substr(slash + 1);
    size_t dot = name.rfind(L'.');
    if (dot != std::wstring::npos && dot > 0) {
        std::wstring ext = ToLowerWide(name.substr(dot));
        if (ext == L".exe") name.resize(dot);
    }
    return ToLowerAscii(WideToUtf8(name));
}

bool queryWindowClass(HWND hwnd, wchar_t* buf, int cap) {
    if (!hwnd || !IsWindow(hwnd)) return false;
    return GetClassNameW(hwnd, buf, cap) > 0;
}

}  // namespace

SystemSignalsMonitor::~SystemSignalsMonitor() {
    detach();
}

bool SystemSignalsMonitor::attachWindow(HWND hwnd, DWORD selfPid, SignalHostCallbacks cb) {
    detach();
    hwnd_ = hwnd;
    selfPid_ = selfPid;
    cb_ = std::move(cb);
    g_sigInstance = this;

    clipRegistered_ = AddClipboardFormatListener(hwnd_) != FALSE;
    wtsRegistered_ = WTSRegisterSessionNotification(hwnd_, NOTIFY_FOR_THIS_SESSION) != FALSE;

    // Power notifications (optional; WM_POWERBROADCAST also fires automatically)
    pwrAc_ = RegisterPowerSettingNotification(hwnd_, &GUID_ACDC_POWER_SOURCE, DEVICE_NOTIFY_WINDOW_HANDLE);
    pwrBat_ = RegisterPowerSettingNotification(hwnd_, &GUID_BATTERY_PERCENTAGE_REMAINING, DEVICE_NOTIFY_WINDOW_HANDLE);

    // Zero-0x800B WinEvent hooks: ONLY foreground, move/size end, minimize end, and window reorder.
    // Explicitly NEVER hook EVENT_OBJECT_LOCATIONCHANGE (0x800B) or cursor noise!
    constexpr DWORD kFlags = WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS;
    hookFg_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, winEventProc, 0, 0, kFlags);
    hookMoveEnd_ = SetWinEventHook(EVENT_SYSTEM_MOVESIZEEND, EVENT_SYSTEM_MOVESIZEEND, nullptr, winEventProc, 0, 0, kFlags);
    hookMinEnd_ = SetWinEventHook(EVENT_SYSTEM_MINIMIZEEND, EVENT_SYSTEM_MINIMIZEEND, nullptr, winEventProc, 0, 0, kFlags);
    hookReorder_ = SetWinEventHook(EVENT_OBJECT_REORDER, EVENT_OBJECT_REORDER, nullptr, winEventProc, 0, 0, kFlags);

    samplePowerNow();
    sampleForegroundNow();
    sampleLoadAndIdleNow();
    return true;
}

void SystemSignalsMonitor::detach() {
    if (hookFg_) { UnhookWinEvent(hookFg_); hookFg_ = nullptr; }
    if (hookMoveEnd_) { UnhookWinEvent(hookMoveEnd_); hookMoveEnd_ = nullptr; }
    if (hookMinEnd_) { UnhookWinEvent(hookMinEnd_); hookMinEnd_ = nullptr; }
    if (hookReorder_) { UnhookWinEvent(hookReorder_); hookReorder_ = nullptr; }
    if (pwrAc_) { UnregisterPowerSettingNotification(pwrAc_); pwrAc_ = nullptr; }
    if (pwrBat_) { UnregisterPowerSettingNotification(pwrBat_); pwrBat_ = nullptr; }
    if (clipRegistered_ && hwnd_) { RemoveClipboardFormatListener(hwnd_); }
    if (wtsRegistered_ && hwnd_) { WTSUnRegisterSessionNotification(hwnd_); }
    clipRegistered_ = false;
    wtsRegistered_ = false;
    shutdownNvml();
    if (g_sigInstance == this) g_sigInstance = nullptr;
    hwnd_ = nullptr;
}

void CALLBACK SystemSignalsMonitor::winEventProc(
    HWINEVENTHOOK, DWORD event, HWND hwnd, LONG idObject, LONG idChild, DWORD idEventThread, DWORD) {
    if (g_sigInstance) {
        g_sigInstance->onWinEvent(event, hwnd, idObject, idChild, idEventThread);
    }
}

void SystemSignalsMonitor::onWinEvent(DWORD event, HWND hwnd, LONG idObject, LONG idChild, DWORD) {
    if (idObject != OBJID_WINDOW || idChild != CHILDID_SELF || !hwnd || !IsWindow(hwnd)) return;

    if (event == EVENT_SYSTEM_FOREGROUND) {
        sampleForegroundNow();
        if (cb_.onZOrderCandidate) cb_.onZOrderCandidate();
        return;
    }

    // Short-circuit invisible/child/tool/clamped reorder spam BEFORE expensive DWM calls
    if (!IsWindowVisible(hwnd)) return;
    if (GetAncestor(hwnd, GA_ROOT) != hwnd) return;
    LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if ((ex & WS_EX_TOOLWINDOW) && !(ex & WS_EX_APPWINDOW)) return;
    RECT rc{};
    if (!GetWindowRect(hwnd, &rc) || (rc.right - rc.left) <= 24 || (rc.bottom - rc.top) <= 24) return;

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0 || pid == selfPid_) return;

    if (cb_.onZOrderCandidate) cb_.onZOrderCandidate();
    if (hwnd == GetForegroundWindow()) {
        sampleForegroundNow();
    }
}

bool SystemSignalsMonitor::isPetDesktopLayerWindow(HWND hwnd, DWORD selfPid) {
    if (!hwnd) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == selfPid) return true;
    wchar_t cls[128]{};
    if (!queryWindowClass(hwnd, cls, 128)) return false;
    return wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0 || wcscmp(cls, L"Shell_TrayWnd") == 0;
}

bool SystemSignalsMonitor::isWindowTrueFullscreen(HWND hwnd, HWND selfHwnd) {
    if (!hwnd || hwnd == selfHwnd || !IsWindowVisible(hwnd) || IsIconic(hwnd)) return false;
    wchar_t cls[128]{};
    if (queryWindowClass(hwnd, cls, 128)) {
        if (wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0 ||
            wcscmp(cls, L"Shell_TrayWnd") == 0 || wcscmp(cls, L"Windows.UI.Core.CoreWindow") == 0) {
            return false;
        }
    }
    DWORD cloak = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloak, sizeof(cloak))) && cloak != 0) {
        return false;
    }
    RECT rc{};
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &rc, sizeof(rc)))) {
        if (!GetWindowRect(hwnd, &rc)) return false;
    }
    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!mon || !GetMonitorInfoW(mon, &mi)) return false;
    constexpr int tol = 4;
    return rc.left <= mi.rcMonitor.left + tol &&
           rc.top <= mi.rcMonitor.top + tol &&
           rc.right >= mi.rcMonitor.right - tol &&
           rc.bottom >= mi.rcMonitor.bottom - tol;
}

bool SystemSignalsMonitor::queryProcessInfo(DWORD pid, std::string& procLowerOut, bool& isExplorerShellOut, HWND hwnd) {
    procLowerOut.clear();
    isExplorerShellOut = false;
    if (pid == 0) return false;

    HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (hp) {
        wchar_t pathBuf[MAX_PATH * 2]{};
        DWORD sz = MAX_PATH * 2;
        if (QueryFullProcessImageNameW(hp, 0, pathBuf, &sz)) {
            procLowerOut = basenameLowerNoExt(std::wstring(pathBuf, sz));
        }
        CloseHandle(hp);
    }
    if (procLowerOut == "explorer") {
        wchar_t cls[128]{};
        if (queryWindowClass(hwnd, cls, 128)) {
            if (wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0 || wcscmp(cls, L"Shell_TrayWnd") == 0) {
                isExplorerShellOut = true;
            }
        }
    }
    return !procLowerOut.empty();
}

void SystemSignalsMonitor::sampleForegroundNow() {
    HWND fg = GetForegroundWindow();
    if (!fg || !IsWindow(fg)) return;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    bool full = isWindowTrueFullscreen(fg, hwnd_);
    if (fg == lastFgHwnd_ && pid == lastFgPid_ && full == lastFgFullscreen_) return;

    lastFgHwnd_ = fg;
    lastFgPid_ = pid;
    lastFgFullscreen_ = full;

    bool petFg = (pid == selfPid_) || (fg == hwnd_);
    std::string procLower;
    bool isShell = false;
    int64_t nowMs = static_cast<int64_t>(NowMonotonicMs());

    auto it = procCache_.find(pid);
    if (it != procCache_.end() && (nowMs - it->second.tsMs) < 60000) {
        procLower = it->second.lowerName;
        if (procLower == "explorer") {
            wchar_t cls[128]{};
            if (queryWindowClass(fg, cls, 128)) {
                isShell = (wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0 || wcscmp(cls, L"Shell_TrayWnd") == 0);
            }
        }
    } else {
        if (queryProcessInfo(pid, procLower, isShell, fg)) {
            if (procCache_.size() > 128) procCache_.clear();
            procCache_[pid] = CachedProc{procLower, nowMs};
        }
    }

    if (cb_.onForeground) {
        cb_.onForeground(pid, procLower, isShell, petFg, full);
    }
}

void SystemSignalsMonitor::samplePowerNow() {
    SYSTEM_POWER_STATUS sps{};
    if (!GetSystemPowerStatus(&sps)) return;
    bool hasAc = (sps.ACLineStatus == 0 || sps.ACLineStatus == 1);
    bool acOnline = (sps.ACLineStatus != 0);
    bool hasBat = (sps.BatteryFlag != 128 && sps.BatteryLifePercent <= 100);
    double pct = hasBat ? static_cast<double>(sps.BatteryLifePercent) : 100.0;
    if (cb_.onPower) cb_.onPower(hasAc, acOnline, hasBat, pct);
}

void SystemSignalsMonitor::initNvmlLazy() {
    if (nvmlProbed_) return;
    nvmlProbed_ = true;
    HMODULE mod = LoadLibraryW(L"nvml.dll");
    if (!mod) {
        wchar_t path[MAX_PATH]{};
        if (GetSystemDirectoryW(path, MAX_PATH)) {
            std::wstring p = std::wstring(path) + L"\\nvml.dll";
            mod = LoadLibraryW(p.c_str());
        }
    }
    if (!mod) return;
    auto fnInit = reinterpret_cast<FnNvmlInit>(GetProcAddress(mod, "nvmlInit_v2"));
    if (!fnInit) fnInit = reinterpret_cast<FnNvmlInit>(GetProcAddress(mod, "nvmlInit"));
    auto fnShut = reinterpret_cast<FnNvmlShutdown>(GetProcAddress(mod, "nvmlShutdown"));
    auto fnGet = reinterpret_cast<FnNvmlGetHandle>(GetProcAddress(mod, "nvmlDeviceGetHandleByIndex_v2"));
    if (!fnGet) fnGet = reinterpret_cast<FnNvmlGetHandle>(GetProcAddress(mod, "nvmlDeviceGetHandleByIndex"));
    auto fnUtil = reinterpret_cast<FnNvmlGetUtil>(GetProcAddress(mod, "nvmlDeviceGetUtilizationRates"));
    auto fnTemp = reinterpret_cast<FnNvmlGetTemp>(GetProcAddress(mod, "nvmlDeviceGetTemperature"));
    if (!fnInit || !fnGet || !fnUtil || fnInit() != 0) {
        FreeLibrary(mod);
        return;
    }
    void* dev = nullptr;
    if (fnGet(0, &dev) != 0 || !dev) {
        if (fnShut) fnShut();
        FreeLibrary(mod);
        return;
    }
    nvmlDll_ = mod;
    nvmlDevice_ = dev;
    fnNvmlShutdown_ = fnShut;
    fnNvmlGetUtil_ = fnUtil;
    fnNvmlGetTemp_ = fnTemp;
}

void SystemSignalsMonitor::shutdownNvml() {
    if (nvmlDll_) {
        if (fnNvmlShutdown_) fnNvmlShutdown_();
        FreeLibrary(nvmlDll_);
        nvmlDll_ = nullptr;
    }
    nvmlDevice_ = nullptr;
    fnNvmlShutdown_ = nullptr;
    fnNvmlGetUtil_ = nullptr;
    fnNvmlGetTemp_ = nullptr;
}

void SystemSignalsMonitor::sampleLoadAndIdleNow() {
    // 1. OS Last Input Idle
    LASTINPUTINFO lii{};
    lii.cbSize = sizeof(lii);
    if (GetLastInputInfo(&lii)) {
        DWORD nowTick = GetTickCount();
        DWORD idleMs = nowTick - lii.dwTime;
        if (cb_.onInputIdle) cb_.onInputIdle(static_cast<uint32_t>(idleMs));
    }

    // 2. CPU + RAM + optional GPU
    SystemSignals sig;
    FILETIME ftIdle{}, ftKernel{}, ftUser{};
    if (GetSystemTimes(&ftIdle, &ftKernel, &ftUser)) {
        auto toU64 = [](const FILETIME& f) -> uint64_t {
            return (static_cast<uint64_t>(f.dwHighDateTime) << 32) | f.dwLowDateTime;
        };
        uint64_t idle = toU64(ftIdle);
        uint64_t kern = toU64(ftKernel);
        uint64_t user = toU64(ftUser);
        if (hasPrevCpu_) {
            uint64_t dIdle = idle - prevIdleTime_;
            uint64_t dTotal = (kern - prevKernelTime_) + (user - prevUserTime_);
            if (dTotal > 0 && dTotal >= dIdle) {
                sig.hasCpu = true;
                sig.cpuPercent = static_cast<double>(dTotal - dIdle) * 100.0 / static_cast<double>(dTotal);
            }
        }
        prevIdleTime_ = idle;
        prevKernelTime_ = kern;
        prevUserTime_ = user;
        hasPrevCpu_ = true;
    }

    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms)) {
        sig.hasMemory = true;
        sig.memoryPercent = static_cast<double>(ms.dwMemoryLoad);
    }

    initNvmlLazy();
    if (nvmlDevice_ && fnNvmlGetUtil_) {
        NvmlUtilRaw util{};
        if (fnNvmlGetUtil_(nvmlDevice_, &util) == 0) {
            sig.gpuAvailable = true;
            sig.hasGpu = true;
            sig.gpuPercent = static_cast<double>(util.gpu);
        }
        if (fnNvmlGetTemp_) {
            unsigned int temp = 0;
            if (fnNvmlGetTemp_(nvmlDevice_, 0, &temp) == 0) {
                sig.hasGpuTemp = true;
                sig.gpuTempC = static_cast<double>(temp);
            }
        }
    }

    if (cb_.onLoadSample) cb_.onLoadSample(sig);
}

bool SystemSignalsMonitor::handleWindowMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CLIPBOARDUPDATE:
            if (cb_.onClipboard) cb_.onClipboard(GetClipboardSequenceNumber());
            return true;
        case WM_POWERBROADCAST:
            samplePowerNow();
            return true;
        case WM_WTSSESSION_CHANGE:
            if (wParam == WTS_SESSION_LOCK) {
                if (cb_.onSessionLock) cb_.onSessionLock(true);
                return true;
            }
            if (wParam == WTS_SESSION_UNLOCK) {
                if (cb_.onSessionLock) cb_.onSessionLock(false);
                sampleForegroundNow();
                if (cb_.onZOrderCandidate) cb_.onZOrderCandidate();
                return true;
            }
            return false;
        case WM_DISPLAYCHANGE:
            if (cb_.onDisplayOrTopologyChanged) cb_.onDisplayOrTopologyChanged();
            return false;
        default:
            return false;
    }
}

}  // namespace ff
