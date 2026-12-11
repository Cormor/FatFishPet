#pragma once
#include <windows.h>
#include "../behavior/behavior_engine.h"

#include <atomic>
#include <mutex>
#include <string>
#include <thread>

namespace ff {

// Lazy-init native C++ COM UIA 3.0 (CUIAutomation8) ChatGPT input-control observer.
// Zero memory / zero CPU when ChatGPT.exe is not active or running.
class ChatGptUiaObserver {
public:
    using StateCallback = void (*)(void* ctx, const ChatGptState& st);

    ChatGptUiaObserver() = default;
    ~ChatGptUiaObserver();

    ChatGptUiaObserver(const ChatGptUiaObserver&) = delete;
    ChatGptUiaObserver& operator=(const ChatGptUiaObserver&) = delete;

    void start(StateCallback cb, void* ctx);
    void stop();

    // Called from UI thread on foreground change (only wakes worker when foreground is ChatGPT.exe)
    void onForegroundProcess(uint32_t pid, const std::string& procLower, HWND hwnd);
    ChatGptState snapshot() const;

private:
    void threadMain();

    StateCallback cb_ = nullptr;
    void* ctx_ = nullptr;
    HANDLE wakeEvent_ = nullptr;
    std::atomic<bool> running_{false};
    std::thread worker_;

    mutable std::mutex mu_;
    uint32_t targetPid_ = 0;
    HWND targetHwnd_ = nullptr;
    bool bindRequested_ = false;
    bool queryRequested_ = false;
    bool unbindRequested_ = false;
    ChatGptState lastState_;
};

}  // namespace ff
