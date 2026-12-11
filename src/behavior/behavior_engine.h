#pragma once
#include "../core/common.h"
#include "../core/config_log.h"
#include "../core/json.h"
#include "../core/pak_loader.h"

#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ff {

struct QueuedRequest {
    std::string id;
    std::string source;
    std::string reason;
    int sequence = 0;
    bool valid = false;
};

struct CurrentClipStatus {
    std::string id;
    int generation = 0;
    std::string source = "automatic";
    std::string phase = "loading";
    int queueSequence = 0;
    double durationSec = 0.0;
    double effectiveRate = 1.0;
    int64_t reportedAtMs = 0;
};

struct SystemSignals {
    bool hasClipboard = false;
    uint32_t clipboardSeq = 0;
    bool hasAc = false;
    bool acOnline = true;
    bool hasBattery = false;
    double batteryPercent = 100.0;
    bool hasForeground = false;
    uint32_t foregroundPid = 0;
    std::string foregroundProcess;
    bool petForeground = false;
    bool fullscreen = false;
    bool hasCpu = false;
    double cpuPercent = 0.0;
    bool hasMemory = false;
    double memoryPercent = 0.0;
    bool hasGpu = false;
    double gpuPercent = 0.0;
    bool hasGpuTemp = false;
    double gpuTempC = 0.0;
    bool gpuAvailable = false;
};

struct ChatGptState {
    bool available = false;
    std::string state = "idle";
    std::string source = "input-controls";
    std::string reason;
    Json stats = Json::object();
};

class BehaviorEngine {
public:
    using CueCallback = std::function<void(const std::string& id, const std::string& source, const std::string& reason)>;

    bool loadRules(const std::wstring& rulesPath, const PakArchive& pak);

    // State queries
    std::string currentState(int64_t nowMs) const;
    std::string currentStateSource(int64_t nowMs) const;
    bool isAgentThinking(int64_t nowMs) const;
    bool isUserSleeping() const { return userSleeping_; }
    bool isWakeProtected() const { return wakeProtected_; }

    // External / ChatGPT / Audio / Power / Signals
    void setExternalState(const std::string& state, bool hasLevel, double level, int ttlMs, bool demo);
    void clearExpiredExternal(int64_t nowMs);
    void setChatGptState(const ChatGptState& st);
    void setAudioActive(bool active, double peakLevel);
    void onSuddenAudioPeak(double peakLevel);

    void onPointerActivity(int dipX, int dipY, bool dragging);
    void onKeyboardOrInputIdleMs(uint32_t idleMs);
    void onDragMovedPx(int dxPx, int dyPx);
    void onSystemLoadSample(const SystemSignals& sig);
    void onPowerUpdate(bool hasAc, bool acOnline, bool hasBat, double batteryPercent);
    void onClipboardUpdate(uint32_t sequence);
    void onForegroundCandidate(uint32_t pid, const std::string& procLower, bool isExplorerShell, bool petFg, bool fullscreen);
    void tick(int64_t nowMs);

    // Queue & clip selection
    bool queueClip(const std::string& id, const std::string& source, const std::string& reason, bool manual = false);
    bool performAction(const std::string& action, const PakArchive& pak, std::string& hintOut);
    QueuedRequest consumeNextClip(const PakArchive& pak, bool reducedMotion, const std::string& currentClipId);
    void onClipStarted(const std::string& clipId);
    void onClipFailed(const std::string& clipId);
    void clearFailedClip(const std::string& clipId);

    void setPaused(bool paused) { paused_ = paused; }
    bool isPaused() const { return paused_; }

    const QueuedRequest& queued() const { return queued_; }
    const SystemSignals& signals() const { return signals_; }
    const ChatGptState& chatgpt() const { return chatgpt_; }
    std::string calendarLabel() const { return calendarLabel_; }
    std::string programKind() const { return activeProgramKind_; }
    bool isBusy() const { return busy_; }
    bool isMemoryPressure() const { return pressure_; }
    bool isMouseIdle(int64_t nowMs) const { return (nowMs - lastInputMs_) >= 250; }
    int64_t lastInputElapsedMs(int64_t nowMs) const { return std::max<int64_t>(0, nowMs - lastInputMs_); }

    Json describeBehavior(int64_t nowMs) const;
    const std::vector<std::string>& recentManualClips() const { return recentManual_; }

private:
    struct Thresholds {
        int mouseIdleMs = 10000;
        int longIdleMs = 90000;
        int shakeWindowMs = 1800;
        int shakeStrokeDip = 85;
        int shakeReversals = 3;
        int gestureCooldownMs = 15000;
        double cpuBusyPercent = 75.0;
        double gpuBusyPercent = 80.0;
        double gpuHotC = 78.0;
        double memoryPressurePercent = 90.0;
    } thresholds_;

    struct ProgramRule {
        std::string kind;
        std::vector<std::string> names;
        std::vector<std::string> clips;
    };
    struct LunarRule {
        int month = 0, day = 0;
        std::string label;
        std::vector<std::string> clips;
    };
    struct SolarRule {
        int month = 0;
        std::vector<int> days;
        std::string label;
        std::vector<std::string> clips;
    };

    std::unordered_map<std::string, std::vector<std::string>> events_;
    std::unordered_map<std::string, std::vector<std::string>> states_;
    std::vector<ProgramRule> programs_;
    std::vector<LunarRule> lunarRules_;
    std::vector<SolarRule> solarRules_;
    std::vector<std::string> quietPool_;
    std::vector<std::string> breakfastPool_, lunchPool_, dinnerPool_;
    double thinkingVarProb_ = 0.15;
    std::vector<std::string> thinkingVarClips_;
    std::vector<std::string> clickPool_;
    std::unordered_set<std::string> validClipIds_;
    std::unordered_set<std::string> failedClips_;

    // Scheduling state
    QueuedRequest queued_;
    int queueSeq_ = 0;
    bool userSleeping_ = false;
    bool sleepCommitted_ = false;
    bool wakeProtected_ = false;
    bool paused_ = false;

    // External / audio / ChatGPT
    bool hasExternal_ = false;
    std::string externalState_;
    bool externalDemo_ = false;
    bool hasExternalLevel_ = false;
    double externalLevel_ = 0.0;
    int64_t externalUntilMs_ = 0;

    bool audioActive_ = false;
    double audioPeak_ = 0.0;
    int64_t lastLoudAtMs_ = 0;
    std::deque<double> recentAudioPeaks_;

    ChatGptState chatgpt_;
    SystemSignals signals_;

    // Input & shake
    int64_t lastInputMs_ = 0;
    int64_t lastPointerMoveMs_ = 0;
    bool hasPoint_ = false;
    int lastPxX_ = 0, lastPxY_ = 0;
    int idleStage_ = 0;
    int shakeDir_ = 0;
    int shakeAnchor_ = 0;
    int shakeMinX_ = 0, shakeMaxX_ = 0;
    std::vector<int64_t> shakeTurns_;
    int64_t lastGestureMs_ = 0;

    // Foreground dwell debounce
    uint32_t pendingFgPid_ = 0;
    std::string pendingFgProc_;
    bool pendingFgExplorerShell_ = false;
    int64_t pendingFgSinceMs_ = 0;
    bool pendingFgCommitted_ = true;
    uint32_t committedFgPid_ = 0;
    std::string activeProgramKind_;

    // Clipboard cooldown
    int64_t lastClipboardCueMs_ = 0;

    // Load hysteresis
    int busySamples_ = 0;
    bool busy_ = false;
    int pressureSamples_ = 0;
    bool pressure_ = false;

    // Calendar & cooldowns
    std::string calendarKey_;
    std::string calendarLabel_;
    std::vector<std::string> calendarClips_;
    std::unordered_map<std::string, std::string> lastEventClips_;
    std::unordered_map<std::string, int64_t> lastPickedMs_;
    std::string lastCueEvent_, lastCueId_;
    int64_t lastCueAtMs_ = 0;
    std::vector<std::string> recentManual_;

    std::string pickRandom(const std::vector<std::string>& items, const std::string& avoid = "");
    void cueEvent(const std::string& eventName);
    void refreshCalendar(int64_t nowMs);
    std::string stateClip(int64_t nowMs, const std::string& mode, const std::string& currentClipId);
    std::string baselineClip(int64_t nowMs, const std::string& currentClipId);
    const ProgramRule* findProgram(const std::string& procLower) const;
    uint32_t rngState_ = 0x9E3779B9u;
    double rand01();
    int randIndex(int n);
};

}  // namespace ff
