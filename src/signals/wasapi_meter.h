#pragma once
#include <windows.h>
#include <atomic>
#include <string>
#include <thread>

namespace ff {

// Native C++ WASAPI Loopback + IAudioMeterInformation + IAudioSessionManager2
// Replaces powershell.exe (68MB) with <0.3MB and 0Hz idle wakeups when no audio plays.
class WasapiMeter {
public:
    using StateCallback = void (*)(void* ctx, bool active, double peak, bool suddenJump, bool deviceChanged, const std::string& statusText);

    WasapiMeter() = default;
    ~WasapiMeter();

    WasapiMeter(const WasapiMeter&) = delete;
    WasapiMeter& operator=(const WasapiMeter&) = delete;

    void start(StateCallback cb, void* ctx);
    void stop();
    bool isRunning() const { return running_.load(); }

private:
    void threadMain();

    StateCallback cb_ = nullptr;
    void* ctx_ = nullptr;
    HANDLE stopEvent_ = nullptr;
    std::atomic<bool> running_{false};
    std::thread worker_;
};

}  // namespace ff
