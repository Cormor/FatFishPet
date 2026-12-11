#include "wasapi_meter.h"
#include "../core/common.h"

#include <audioclient.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <cmath>
#include <deque>
#include <mutex>

namespace ff {

namespace {

constexpr CLSID kClsidMMDeviceEnumerator = __uuidof(MMDeviceEnumerator);
constexpr IID kIidIMMDeviceEnumerator = __uuidof(IMMDeviceEnumerator);
constexpr IID kIidIAudioMeterInformation = __uuidof(IAudioMeterInformation);
constexpr IID kIidIAudioClient = __uuidof(IAudioClient);
constexpr IID kIidIAudioCaptureClient = __uuidof(IAudioCaptureClient);
constexpr IID kIidIAudioSessionManager2 = __uuidof(IAudioSessionManager2);

class DeviceNotifyClient final : public IMMNotificationClient {
public:
    explicit DeviceNotifyClient(HANDLE changedEvent) : ref_(1), changed_(changedEvent) {}
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&ref_); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = InterlockedDecrement(&ref_);
        if (r == 0) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IMMNotificationClient)) {
            *ppv = static_cast<IMMNotificationClient*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override {
        if (flow == eRender && role == eMultimedia && changed_) SetEvent(changed_);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
private:
    LONG ref_;
    HANDLE changed_;
};

class SessionNotifyClient final : public IAudioSessionNotification {
public:
    explicit SessionNotifyClient(HANDLE wakeEvent) : ref_(1), wake_(wakeEvent) {}
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&ref_); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = InterlockedDecrement(&ref_);
        if (r == 0) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IAudioSessionNotification)) {
            *ppv = static_cast<IAudioSessionNotification*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE OnSessionCreated(IAudioSessionControl*) override {
        if (wake_) SetEvent(wake_);
        return S_OK;
    }
private:
    LONG ref_;
    HANDLE wake_;
};

bool HasActiveAudioSession(IAudioSessionManager2* mgr) {
    if (!mgr) return true;
    IAudioSessionEnumerator* enumerator = nullptr;
    if (FAILED(mgr->GetSessionEnumerator(&enumerator)) || !enumerator) return true;
    int count = 0;
    enumerator->GetCount(&count);
    bool anyActive = false;
    for (int i = 0; i < count; ++i) {
        IAudioSessionControl* ctrl = nullptr;
        if (SUCCEEDED(enumerator->GetSession(i, &ctrl)) && ctrl) {
            AudioSessionState st = AudioSessionStateInactive;
            if (SUCCEEDED(ctrl->GetState(&st)) && st == AudioSessionStateActive) {
                anyActive = true;
            }
            ctrl->Release();
            if (anyActive) break;
        }
    }
    enumerator->Release();
    return anyActive;
}

}  // namespace

WasapiMeter::~WasapiMeter() {
    stop();
}

void WasapiMeter::start(StateCallback cb, void* ctx) {
    stop();
    cb_ = cb;
    ctx_ = ctx;
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    running_ = true;
    worker_ = std::thread([this]() { threadMain(); });
}

void WasapiMeter::stop() {
    if (running_.exchange(false)) {
        if (stopEvent_) SetEvent(stopEvent_);
        if (worker_.joinable()) worker_.join();
    }
    if (stopEvent_) {
        CloseHandle(stopEvent_);
        stopEvent_ = nullptr;
    }
}

void WasapiMeter::threadMain() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    HANDLE changedEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HANDLE sessionEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HANDLE packetEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    IMMDeviceEnumerator* enumerator = nullptr;
    HRESULT hr = CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL, kIidIMMDeviceEnumerator,
                                  reinterpret_cast<void**>(&enumerator));
    if (FAILED(hr) || !enumerator) {
        if (cb_) cb_(ctx_, false, 0.0, false, false, "不可用：无法初始化系统音频枚举器");
        CloseHandle(changedEvent);
        CloseHandle(sessionEvent);
        CloseHandle(packetEvent);
        CoUninitialize();
        return;
    }

    auto* notifyClient = new DeviceNotifyClient(changedEvent);
    enumerator->RegisterEndpointNotificationCallback(notifyClient);

    std::wstring lastEndpointId;
    bool soundActive = false;
    double soundStartedMs = 0.0;
    double lastAboveMs = 0.0;
    double lastJumpMs = -60000.0;
    std::deque<double> recentPeaks;

    auto emitEdge = [&](bool active, double peak, bool jump, bool devChanged, const std::string& status) {
        if (cb_) cb_(ctx_, active, peak, jump, devChanged, status);
    };

    while (running_.load() && WaitForSingleObject(stopEvent_, 0) == WAIT_TIMEOUT) {
        IMMDevice* device = nullptr;
        hr = enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, &device);
        if (FAILED(hr) || !device) {
            if (soundActive) {
                soundActive = false;
                emitEdge(false, 0.0, false, false, "等待默认播放设备");
            } else {
                emitEdge(false, 0.0, false, false, "等待默认播放设备");
            }
            HANDLE waits[2] = { stopEvent_, changedEvent };
            DWORD w = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
            if (w == WAIT_OBJECT_0) break;
            continue;
        }

        LPWSTR rawId = nullptr;
        std::wstring endpointId;
        if (SUCCEEDED(device->GetId(&rawId)) && rawId) {
            endpointId = rawId;
            CoTaskMemFree(rawId);
        }
        bool switched = !lastEndpointId.empty() && endpointId != lastEndpointId;
        lastEndpointId = endpointId;

        IAudioMeterInformation* meter = nullptr;
        IAudioClient* client = nullptr;
        IAudioCaptureClient* capture = nullptr;
        IAudioSessionManager2* sessMgr = nullptr;
        SessionNotifyClient* sessClient = nullptr;
        WAVEFORMATEX* mixFmt = nullptr;
        bool started = false;

        hr = device->Activate(kIidIAudioMeterInformation, CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&meter));
        if (SUCCEEDED(hr)) {
            hr = device->Activate(kIidIAudioClient, CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&client));
        }
        if (SUCCEEDED(hr)) {
            hr = client->GetMixFormat(&mixFmt);
        }
        if (SUCCEEDED(hr)) {
            // 50ms loopback buffer (20Hz max when active) + event callback
            REFERENCE_TIME dur = 500000; // 50ms in 100ns units
            hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                                    AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK,
                                    dur, 0, mixFmt, nullptr);
        }
        if (SUCCEEDED(hr)) {
            ResetEvent(packetEvent);
            hr = client->SetEventHandle(packetEvent);
        }
        if (SUCCEEDED(hr)) {
            hr = client->GetService(kIidIAudioCaptureClient, reinterpret_cast<void**>(&capture));
        }
        if (SUCCEEDED(hr)) {
            if (SUCCEEDED(device->Activate(kIidIAudioSessionManager2, CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&sessMgr))) && sessMgr) {
                sessClient = new SessionNotifyClient(sessionEvent);
                sessMgr->RegisterSessionNotification(sessClient);
            }
            emitEdge(soundActive, 0.0, false, switched, "正在响应系统播放声音");

            while (running_.load()) {
                // Sleep at 0Hz when no audio session is active and not in 900ms silence tail!
                bool activeSess = HasActiveAudioSession(sessMgr);
                if (!activeSess && !soundActive) {
                    if (started) {
                        client->Stop();
                        started = false;
                    }
                    HANDLE idleWaits[3] = { stopEvent_, changedEvent, sessionEvent };
                    DWORD w = WaitForMultipleObjects(3, idleWaits, FALSE, 2000);
                    if (w == WAIT_OBJECT_0 || w == WAIT_OBJECT_0 + 1) break;
                    continue;
                }

                if (!started) {
                    if (FAILED(client->Start())) break;
                    started = true;
                }

                HANDLE activeWaits[3] = { stopEvent_, changedEvent, packetEvent };
                DWORD w = WaitForMultipleObjects(3, activeWaits, FALSE, 120);
                if (w == WAIT_OBJECT_0 || w == WAIT_OBJECT_0 + 1) break;

                UINT32 nextFrames = 0;
                bool deviceDead = false;
                while (SUCCEEDED(capture->GetNextPacketSize(&nextFrames)) && nextFrames > 0) {
                    BYTE* pData = nullptr;
                    UINT32 frames = 0;
                    DWORD flags = 0;
                    HRESULT ghr = capture->GetBuffer(&pData, &frames, &flags, nullptr, nullptr);
                    if (FAILED(ghr)) {
                        deviceDead = true;
                        break;
                    }
                    if (frames > 0) capture->ReleaseBuffer(frames);
                    else break;
                }
                if (deviceDead) break;

                float peakF = 0.0f;
                if (FAILED(meter->GetPeakValue(&peakF))) break;
                if (!std::isfinite(peakF)) peakF = 0.0f;
                double peak = std::clamp(static_cast<double>(peakF), 0.0, 1.0);
                double nowMs = NowMonotonicMs();

                recentPeaks.push_back(peak);
                while (recentPeaks.size() > 40) recentPeaks.pop_front();
                double avg = 0.0;
                for (double v : recentPeaks) avg += v;
                if (!recentPeaks.empty()) avg /= static_cast<double>(recentPeaks.size());

                bool suddenJump = false;
                if (soundActive && peak >= 0.72 && (peak - avg) >= 0.35 && (nowMs - lastJumpMs) >= 30000.0) {
                    lastJumpMs = nowMs;
                    suddenJump = true;
                }

                if (peak > 0.025) {
                    lastAboveMs = nowMs;
                    if (soundStartedMs <= 0.0) soundStartedMs = nowMs;
                    if (!soundActive && (nowMs - soundStartedMs) >= 120.0) {
                        soundActive = true;
                        emitEdge(true, peak, suddenJump, false, "正在响应系统播放声音");
                    } else if (suddenJump) {
                        emitEdge(true, peak, true, false, "正在响应系统播放声音");
                    }
                } else {
                    soundStartedMs = 0.0;
                    if (soundActive && (nowMs - lastAboveMs) >= 900.0) {
                        soundActive = false;
                        emitEdge(false, 0.0, false, false, "正在响应系统播放声音");
                    }
                }
            }
        } else {
            emitEdge(false, 0.0, false, false, "等待默认播放设备");
            HANDLE waits[2] = { stopEvent_, changedEvent };
            WaitForMultipleObjects(2, waits, FALSE, 2000);
        }

        if (started && client) client->Stop();
        if (sessMgr && sessClient) {
            sessMgr->UnregisterSessionNotification(sessClient);
            sessClient->Release();
        }
        if (sessMgr) sessMgr->Release();
        if (capture) capture->Release();
        if (client) client->Release();
        if (meter) meter->Release();
        if (mixFmt) CoTaskMemFree(mixFmt);
        device->Release();
    }

    enumerator->UnregisterEndpointNotificationCallback(notifyClient);
    notifyClient->Release();
    enumerator->Release();
    CloseHandle(changedEvent);
    CloseHandle(sessionEvent);
    CloseHandle(packetEvent);
    CoUninitialize();
}

}  // namespace ff
