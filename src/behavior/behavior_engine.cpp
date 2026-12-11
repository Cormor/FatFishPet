#include "behavior_engine.h"

#include <algorithm>
#include <cmath>
#include <ctime>

namespace ff {

namespace {

struct LunarYearEntry {
    int year;
    int cnyDay1970;  // days since 1970-01-01 (Shanghai midnight-ish)
    int leapMonth;
    uint16_t monthMask;  // bit i = 1 if month i has 30 days else 29
};

// Generated deterministically from Intl.DateTimeFormat("en-u-ca-chinese", timeZone:"Asia/Shanghai")
constexpr LunarYearEntry kLunarTable[] = {
    {2000,10992,0,0x693},{2001,11346,4,0x152b},{2002,11730,0,0x52b},{2003,12084,0,0xa5b},
    {2004,12439,2,0x155a},{2005,12823,0,0x56a},{2006,13177,7,0x1b55},{2007,13562,0,0xba4},
    {2008,13916,0,0xb49},{2009,14270,5,0x1a93},{2010,14654,0,0xa95},{2011,15008,0,0x52d},
    {2012,15362,4,0xa6d},{2013,15746,0,0xab5},{2014,16101,9,0x15aa},{2015,16485,0,0x5d2},
    {2016,16839,0,0xda5},{2017,17194,6,0x1d4a},{2018,17578,0,0xe4a},{2019,17932,0,0xc95},
    {2020,18286,4,0x152e},{2021,18670,0,0x556},{2022,19024,0,0xab5},{2023,19379,2,0x15b2},
    {2024,19763,0,0x6d2},{2025,20117,6,0xea5},{2026,20501,0,0xf25},{2027,20856,0,0x64a},
    {2028,21209,5,0xc97},{2029,21593,0,0x4ab},{2030,21947,0,0x55b},{2031,22302,3,0xad6},
    {2032,22686,0,0xb69},{2033,23041,11,0x1752},{2034,23425,0,0xb52},{2035,23779,0,0xb25},
    {2036,24133,6,0x1a4b},{2037,24517,0,0xa4b},{2038,24871,0,0x4ab},{2039,25225,5,0x55b},
    {2040,25609,0,0x5ad},{2041,25964,0,0xb6a},{2042,26319,2,0x1b52},{2043,26703,0,0xd92},
    {2044,27057,7,0x1d25},{2045,27441,0,0xd25},{2046,27795,0,0xa55},{2047,28149,5,0x14ad},
    {2048,28533,0,0x4b6},{2049,28887,0,0x5b5},{2050,29242,3,0xdaa},{2051,29626,0,0xec9},
    {2052,29981,8,0x1e92},{2053,30365,0,0xe92},{2054,30719,0,0xd26},{2055,31073,6,0xa56},
    {2056,31456,0,0xa57},{2057,31811,0,0x4d6},{2058,32165,4,0x6d5},{2059,32549,0,0x755},
    {2060,32904,0,0x749}
};

bool ComputeChineseLunar(int daySince1970, int& outMonth, int& outDay, bool& outIsLeap, bool& outIsChuxi) {
    outMonth = 0; outDay = 0; outIsLeap = false; outIsChuxi = false;
    constexpr int count = static_cast<int>(sizeof(kLunarTable) / sizeof(kLunarTable[0]));
    int yi = -1;
    for (int i = count - 1; i >= 0; --i) {
        if (daySince1970 >= kLunarTable[i].cnyDay1970) {
            yi = i;
            break;
        }
    }
    if (yi < 0) return false;
    if (yi + 1 < count && daySince1970 == kLunarTable[yi + 1].cnyDay1970 - 1) {
        outIsChuxi = true;
    }
    int offset = daySince1970 - kLunarTable[yi].cnyDay1970;
    const int leapM = kLunarTable[yi].leapMonth;
    const uint16_t mask = kLunarTable[yi].monthMask;
    int totalMonths = leapM > 0 ? 13 : 12;
    int m = 1;
    bool inLeap = false;
    for (int idx = 0; idx < totalMonths; ++idx) {
        int daysInMonth = ((mask >> idx) & 1) ? 30 : 29;
        if (offset < daysInMonth) {
            outMonth = m;
            outDay = offset + 1;
            outIsLeap = inLeap;
            return true;
        }
        offset -= daysInMonth;
        if (leapM > 0 && !inLeap && m == leapM) {
            inLeap = true;
        } else {
            inLeap = false;
            m++;
        }
    }
    return false;
}

void LocalDateParts(int64_t nowMs, int& y, int& m, int& d, int& hour, int& daySince1970) {
    // Convert UTC ms to Asia/Shanghai (UTC+8) for lunar & meal alignment
    int64_t shSec = nowMs / 1000 + 8 * 3600;
    daySince1970 = static_cast<int>(shSec >= 0 ? shSec / 86400 : (shSec - 86399) / 86400);
    hour = static_cast<int>((shSec % 86400 + 86400) % 86400 / 3600);
    // Civil from days (Howard Hinnant algorithm)
    int64_t z = daySince1970 + 719468;
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = static_cast<unsigned>(z - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int yr = static_cast<int>(yoe) + static_cast<int>(era) * 400;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    unsigned dy = doy - (153 * mp + 2) / 5 + 1;
    unsigned mn = mp + (mp < 10 ? 3 : -9);
    yr += (mn <= 2);
    y = yr;
    m = static_cast<int>(mn);
    d = static_cast<int>(dy);
}

bool IsSleepClip(const std::string& id) {
    return id == "睡觉-开始" || id == "睡觉-循环" || id == "睡觉-起来";
}

}  // namespace

double BehaviorEngine::rand01() {
    rngState_ ^= rngState_ << 13;
    rngState_ ^= rngState_ >> 17;
    rngState_ ^= rngState_ << 5;
    return static_cast<double>(rngState_ & 0xFFFFFFu) / static_cast<double>(0x1000000u);
}

int BehaviorEngine::randIndex(int n) {
    if (n <= 1) return 0;
    int idx = static_cast<int>(rand01() * n);
    return std::clamp(idx, 0, n - 1);
}

bool BehaviorEngine::loadRules(const std::wstring& rulesPath, const PakArchive& pak) {
    LARGE_INTEGER pc{};
    QueryPerformanceCounter(&pc);
    rngState_ = static_cast<uint32_t>(pc.LowPart ^ GetCurrentProcessId() ^ 0xA5A55A5Au);
    if (rngState_ == 0) rngState_ = 0x12345678u;

    validClipIds_.clear();
    for (const auto& c : pak.clips()) validClipIds_.insert(c.id);
    clickPool_ = pak.clickPool();

    std::string raw;
    Json root;
    if (!ReadWholeFile(rulesPath, raw) || !JsonParser::parse(raw, root) || !root.isObject()) {
        return false;
    }

    const Json& th = root.get("thresholds");
    if (th.isObject()) {
        thresholds_.mouseIdleMs = th.get("mouseIdleMs").asInt(10000);
        thresholds_.longIdleMs = th.get("longIdleMs").asInt(90000);
        thresholds_.shakeWindowMs = th.get("shakeWindowMs").asInt(1800);
        thresholds_.shakeStrokeDip = th.get("shakeStrokeDip").asInt(85);
        thresholds_.shakeReversals = th.get("shakeReversals").asInt(3);
        thresholds_.gestureCooldownMs = th.get("gestureCooldownMs").asInt(15000);
        thresholds_.cpuBusyPercent = th.get("cpuBusyPercent").asNum(75.0);
        thresholds_.gpuBusyPercent = th.get("gpuBusyPercent").asNum(80.0);
        thresholds_.gpuHotC = th.get("gpuHotC").asNum(78.0);
        thresholds_.memoryPressurePercent = th.get("memoryPressurePercent").asNum(90.0);
    }

    auto readStrList = [](const Json& v) {
        std::vector<std::string> out;
        if (v.isArray()) {
            for (const auto& x : v.a) if (x.isString()) out.push_back(x.s);
        } else if (v.isString()) {
            out.push_back(v.s);
        }
        return out;
    };

    events_.clear();
    if (root.get("events").isObject()) {
        for (const auto& kv : root.get("events").o) events_[kv.first] = readStrList(kv.second);
    }
    states_.clear();
    if (root.get("states").isObject()) {
        for (const auto& kv : root.get("states").o) states_[kv.first] = readStrList(kv.second);
    }
    programs_.clear();
    if (root.get("programs").isArray()) {
        for (const auto& item : root.get("programs").a) {
            ProgramRule pr;
            pr.kind = item.get("kind").asStr();
            pr.names = readStrList(item.get("names"));
            pr.clips = readStrList(item.get("clips"));
            if (!pr.kind.empty()) programs_.push_back(std::move(pr));
        }
    }
    lunarRules_.clear();
    if (root.get("lunar").isArray()) {
        for (const auto& item : root.get("lunar").a) {
            LunarRule lr;
            lr.month = item.get("month").asInt(0);
            lr.day = item.get("day").asInt(0);
            lr.label = item.get("label").asStr();
            lr.clips = readStrList(item.get("clips"));
            lunarRules_.push_back(std::move(lr));
        }
    }
    solarRules_.clear();
    if (root.get("solar").isArray()) {
        for (const auto& item : root.get("solar").a) {
            SolarRule sr;
            sr.month = item.get("month").asInt(0);
            if (item.get("days").isArray()) {
                for (const auto& d : item.get("days").a) sr.days.push_back(d.asInt(0));
            }
            sr.label = item.get("label").asStr();
            sr.clips = readStrList(item.get("clips"));
            solarRules_.push_back(std::move(sr));
        }
    }
    quietPool_ = readStrList(root.get("quiet"));
    const Json& meals = root.get("meals");
    breakfastPool_ = readStrList(meals.get("breakfast"));
    lunchPool_ = readStrList(meals.get("lunch"));
    dinnerPool_ = readStrList(meals.get("dinner"));

    const Json& tv = root.get("thinkingVariation");
    if (tv.isObject()) {
        thinkingVarProb_ = tv.get("probability").asNum(0.15);
        thinkingVarClips_ = readStrList(tv.get("clips"));
    }

    int64_t nowMs = NowEpochMs();
    lastInputMs_ = nowMs;
    lastPointerMoveMs_ = nowMs;
    refreshCalendar(nowMs);
    return true;
}

std::string BehaviorEngine::pickRandom(const std::vector<std::string>& items, const std::string& avoid) {
    std::vector<std::string> avail;
    std::vector<std::string> fresh;
    for (const auto& id : items) {
        if (validClipIds_.count(id) && !failedClips_.count(id)) {
            avail.push_back(id);
            if (id != avoid) fresh.push_back(id);
        }
    }
    const auto& pool = fresh.empty() ? avail : fresh;
    if (pool.empty()) return {};
    return pool[static_cast<size_t>(randIndex(static_cast<int>(pool.size())))];
}

void BehaviorEngine::clearExpiredExternal(int64_t nowMs) {
    if (hasExternal_ && externalUntilMs_ <= nowMs) {
        hasExternal_ = false;
        externalState_.clear();
        externalDemo_ = false;
        hasExternalLevel_ = false;
        externalLevel_ = 0.0;
    }
}

std::string BehaviorEngine::currentState(int64_t nowMs) const {
    if (userSleeping_) return "sleeping";
    if (hasExternal_ && externalUntilMs_ > nowMs) return externalState_;
    if (chatgpt_.available && chatgpt_.state != "idle") return chatgpt_.state;
    if (audioActive_) return "speaking";
    return "idle";
}

std::string BehaviorEngine::currentStateSource(int64_t nowMs) const {
    if (userSleeping_) return "sleep";
    if (hasExternal_ && externalUntilMs_ > nowMs) return "external";
    if (chatgpt_.available && chatgpt_.state != "idle") return "chatgpt";
    if (audioActive_) return "audio";
    return "environment";
}

bool BehaviorEngine::isAgentThinking(int64_t nowMs) const {
    std::string st = currentState(nowMs);
    if (st != "thinking") return false;
    if (hasExternal_ && externalUntilMs_ > nowMs) return !externalDemo_;
    return chatgpt_.available && chatgpt_.state == "thinking";
}

void BehaviorEngine::setExternalState(const std::string& state, bool hasLevel, double level, int ttlMs, bool demo) {
    int64_t nowMs = NowEpochMs();
    std::string prevSt = currentState(nowMs);
    if (demo) userSleeping_ = false;
    hasExternal_ = true;
    externalState_ = state;
    externalDemo_ = demo;
    hasExternalLevel_ = hasLevel;
    externalLevel_ = std::clamp(level, 0.0, 1.0);
    externalUntilMs_ = nowMs + std::clamp(ttlMs, 250, 60000);
    std::string nextSt = currentState(nowMs);
    if (nextSt != prevSt && nextSt != "idle") {
        if (nextSt == "sleeping") {
            userSleeping_ = true;
            queueClip("睡觉-开始", "sleep", "state:sleeping");
        } else {
            queueClip(stateClip(nowMs, nextSt, ""), currentStateSource(nowMs), "state:" + nextSt);
        }
    }
}

void BehaviorEngine::setChatGptState(const ChatGptState& st) {
    int64_t nowMs = NowEpochMs();
    std::string prevSt = currentState(nowMs);
    chatgpt_ = st;
    std::string nextSt = currentState(nowMs);
    if (nextSt != prevSt && nextSt != "idle") {
        queueClip(stateClip(nowMs, nextSt, ""), currentStateSource(nowMs), "state:" + nextSt);
    }
}

void BehaviorEngine::setAudioActive(bool active, double peakLevel) {
    int64_t nowMs = NowEpochMs();
    std::string prevSt = currentState(nowMs);
    audioActive_ = active;
    audioPeak_ = std::clamp(peakLevel, 0.0, 1.0);
    std::string nextSt = currentState(nowMs);
    // Critical fix P2: only queue on transition INTO active speaking, NEVER queue state:idle on silence!
    if (nextSt != prevSt && nextSt == "speaking") {
        queueClip(stateClip(nowMs, "speaking", ""), "audio", "state:speaking");
    }
}

void BehaviorEngine::onSuddenAudioPeak(double peakLevel) {
    int64_t nowMs = NowEpochMs();
    recentAudioPeaks_.push_back(peakLevel);
    while (recentAudioPeaks_.size() > 40) recentAudioPeaks_.pop_front();
    double sum = 0.0;
    for (double v : recentAudioPeaks_) sum += v;
    double avg = recentAudioPeaks_.empty() ? 0.0 : sum / static_cast<double>(recentAudioPeaks_.size());
    // Adaptive surge threshold: peak >= 0.72 AND surge >= +0.35 above 2s average
    if (audioActive_ && peakLevel >= 0.72 && (peakLevel - avg) >= 0.35 && (nowMs - lastLoudAtMs_) >= 30000) {
        lastLoudAtMs_ = nowMs;
        cueEvent("sudden-sound");
    }
}

void BehaviorEngine::cueEvent(const std::string& eventName) {
    auto it = events_.find(eventName);
    if (it == events_.end() || it->second.empty()) return;
    const std::string prev = lastEventClips_[eventName];
    std::string chosen = pickRandom(it->second, prev);
    if (chosen.empty()) return;
    lastEventClips_[eventName] = chosen;
    lastCueEvent_ = eventName;
    lastCueId_ = chosen;
    lastCueAtMs_ = NowEpochMs();
    queueClip(chosen, "environment", eventName);
}

bool BehaviorEngine::queueClip(const std::string& id, const std::string& source, const std::string& reason, bool manual) {
    if (!validClipIds_.count(id)) return false;
    if (manual) failedClips_.erase(id);
    if (failedClips_.count(id)) return false;
    int64_t nowMs = NowEpochMs();
    if ((userSleeping_ || currentState(nowMs) == "sleeping" || wakeProtected_) && !IsSleepClip(id)) {
        return false;
    }
    queued_.id = id;
    queued_.source = source;
    queued_.reason = reason;
    queued_.sequence = ++queueSeq_;
    queued_.valid = true;
    return true;
}

bool BehaviorEngine::performAction(const std::string& action, const PakArchive& pak, std::string& hintOut) {
    hintOut.clear();
    int64_t nowMs = NowEpochMs();
    if (action == "toggleSleep") {
        return performAction(userSleeping_ ? "wake" : "sleep", pak, hintOut);
    }
    if (action == "sleep") {
        userSleeping_ = true;
        queueClip("睡觉-开始", "sleep", "sleep-request");
        hintOut = "深度睡眠中…";
        return true;
    }
    if (action == "wake") {
        bool committed = sleepCommitted_ || (queued_.valid && (queued_.id == "睡觉-开始" || queued_.id == "睡觉-循环"));
        userSleeping_ = false;
        if (hasExternal_ && externalState_ == "sleeping") hasExternal_ = false;
        wakeProtected_ = committed;
        queueClip(committed ? "睡觉-起来" : "东张西望", "sleep", "wake-request");
        hintOut = "睡醒了，吃饭去";
        return true;
    }
    if (currentState(nowMs) == "sleeping") return false;

    std::string targetId;
    if (action.rfind("clip:", 0) == 0) {
        targetId = action.substr(5);
    } else if (action == "feed" || action == "eat") {
        targetId = "吃白饭";
    } else if (action == "pet") {
        targetId = pickRandom(clickPool_);
    } else if (action == "roll" || action == "spin") {
        targetId = "小幅度原地360度旋转展示";
    } else if (action == "bubbles" || action == "bubble") {
        targetId = "鲸鱼吐泡泡特效";
    }
    if (targetId.empty() || !pak.findClip(targetId)) return false;
    if (queueClip(targetId, "manual", action, true)) {
        // Track up to 5 recent manual clips
        auto it = std::find(recentManual_.begin(), recentManual_.end(), targetId);
        if (it != recentManual_.end()) recentManual_.erase(it);
        recentManual_.insert(recentManual_.begin(), targetId);
        if (recentManual_.size() > 5) recentManual_.resize(5);
        hintOut = "下一段：" + targetId;
        return true;
    }
    return false;
}

void BehaviorEngine::onPointerActivity(int dipX, int dipY, bool dragging) {
    int64_t nowMs = NowEpochMs();
    if (!hasPoint_) {
        hasPoint_ = true;
        lastPxX_ = dipX;
        lastPxY_ = dipY;
        shakeAnchor_ = dipX;
        shakeMinX_ = dipX;
        shakeMaxX_ = dipX;
        return;
    }
    if (dipX == lastPxX_ && dipY == lastPxY_) return;
    int64_t idleElapsed = nowMs - lastInputMs_;
    lastInputMs_ = nowMs;
    lastPointerMoveMs_ = nowMs;
    lastPxX_ = dipX;
    lastPxY_ = dipY;
    if (idleStage_ > 0) {
        idleStage_ = 0;
        if (idleElapsed >= thresholds_.longIdleMs) {
            cueEvent("mouse-return");
        }
    }
    if (dragging) {
        shakeDir_ = 0;
        shakeAnchor_ = dipX;
        shakeMinX_ = dipX;
        shakeMaxX_ = dipX;
        shakeTurns_.clear();
        return;
    }
    if (nowMs - lastGestureMs_ < thresholds_.gestureCooldownMs) return;
    shakeMinX_ = std::min(shakeMinX_, dipX);
    shakeMaxX_ = std::max(shakeMaxX_, dipX);
    int dx = dipX - shakeAnchor_;
    if (std::abs(dx) < thresholds_.shakeStrokeDip) return;
    int dir = dx > 0 ? 1 : -1;
    std::vector<int64_t> kept;
    for (int64_t at : shakeTurns_) {
        if (nowMs - at <= thresholds_.shakeWindowMs) kept.push_back(at);
    }
    shakeTurns_.swap(kept);
    if (shakeDir_ != 0 && dir != shakeDir_) {
        shakeTurns_.push_back(nowMs);
    }
    shakeDir_ = dir;
    shakeAnchor_ = dipX;
    if (static_cast<int>(shakeTurns_.size()) >= thresholds_.shakeReversals &&
        (shakeMaxX_ - shakeMinX_) >= static_cast<int>(thresholds_.shakeStrokeDip * 1.15)) {
        shakeTurns_.clear();
        shakeMinX_ = dipX;
        shakeMaxX_ = dipX;
        lastGestureMs_ = nowMs;
        cueEvent("mouse-shake");
    }
}

void BehaviorEngine::onKeyboardOrInputIdleMs(uint32_t osIdleMs) {
    int64_t nowMs = NowEpochMs();
    if (osIdleMs < 1500) {
        lastInputMs_ = nowMs;
        if (idleStage_ > 0) idleStage_ = 0;
    }
}

void BehaviorEngine::onDragMovedPx(int dxPx, int dyPx) {
    if (dxPx <= -12) cueEvent("move-left");
    else if (dxPx >= 12) cueEvent("move-right");
    else if (std::abs(dyPx) >= 12) cueEvent("move-vertical");
}

void BehaviorEngine::onSystemLoadSample(const SystemSignals& sig) {
    signals_.hasCpu = sig.hasCpu; signals_.cpuPercent = sig.cpuPercent;
    signals_.hasMemory = sig.hasMemory; signals_.memoryPercent = sig.memoryPercent;
    signals_.hasGpu = sig.hasGpu; signals_.gpuPercent = sig.gpuPercent;
    signals_.hasGpuTemp = sig.hasGpuTemp; signals_.gpuTempC = sig.gpuTempC;
    signals_.gpuAvailable = sig.gpuAvailable;

    bool hot = (sig.hasCpu && sig.cpuPercent >= thresholds_.cpuBusyPercent) ||
               (sig.hasGpu && sig.gpuPercent >= thresholds_.gpuBusyPercent) ||
               (sig.hasGpuTemp && sig.gpuTempC >= thresholds_.gpuHotC);
    busySamples_ = hot ? busySamples_ + 1 : 0;
    if (!busy_ && busySamples_ >= 2) {
        busy_ = true;
        cueEvent("system-busy");
    } else if (busy_ && !hot && (!sig.hasCpu || sig.cpuPercent < 55.0) &&
               (!sig.hasGpu || sig.gpuPercent < 55.0) && (!sig.hasGpuTemp || sig.gpuTempC < 70.0)) {
        busy_ = false;
    }

    bool memHigh = sig.hasMemory && sig.memoryPercent >= thresholds_.memoryPressurePercent;
    pressureSamples_ = memHigh ? pressureSamples_ + 1 : 0;
    if (!pressure_ && pressureSamples_ >= 2) {
        pressure_ = true;
        cueEvent("memory-pressure");
    } else if (pressure_ && sig.hasMemory && sig.memoryPercent < 80.0) {
        pressure_ = false;
    }
}

void BehaviorEngine::onPowerUpdate(bool hasAc, bool acOnline, bool hasBat, double batteryPercent) {
    bool prevHasAc = signals_.hasAc;
    bool prevAc = signals_.acOnline;
    bool prevHasBat = signals_.hasBattery;
    double prevBat = signals_.batteryPercent;

    signals_.hasAc = hasAc;
    signals_.acOnline = acOnline;
    signals_.hasBattery = hasBat;
    signals_.batteryPercent = batteryPercent;

    if (!prevHasAc) return;
    if (!prevAc && acOnline) {
        cueEvent("power-connected");
    } else if (prevAc && !acOnline && (!hasBat || batteryPercent > 20.0)) {
        cueEvent("power-disconnected");
    }
    if (hasAc && !acOnline && hasBat && batteryPercent <= 20.0 &&
        !(prevHasAc && !prevAc && prevHasBat && prevBat <= 20.0)) {
        cueEvent("battery-low");
    }
}

void BehaviorEngine::onClipboardUpdate(uint32_t sequence) {
    if (sequence == 0) return;
    int64_t nowMs = NowEpochMs();
    if (!signals_.hasClipboard) {
        signals_.hasClipboard = true;
        signals_.clipboardSeq = sequence;
        return;
    }
    if (signals_.clipboardSeq != sequence) {
        signals_.clipboardSeq = sequence;
        if (nowMs - lastClipboardCueMs_ >= 1500) {
            lastClipboardCueMs_ = nowMs;
            cueEvent("clipboard-changed");
        }
    }
}

const BehaviorEngine::ProgramRule* BehaviorEngine::findProgram(const std::string& procLower) const {
    for (const auto& p : programs_) {
        for (const auto& nm : p.names) {
            if (nm == procLower) return &p;
        }
    }
    return nullptr;
}

void BehaviorEngine::onForegroundCandidate(uint32_t pid, const std::string& procLower, bool isExplorerShell, bool petFg, bool fullscreen) {
    signals_.hasForeground = pid != 0;
    signals_.foregroundPid = pid;
    signals_.foregroundProcess = procLower;
    signals_.petForeground = petFg;
    signals_.fullscreen = fullscreen;

    if (pid == 0 || petFg) return;
    int64_t nowMs = NowEpochMs();
    if (pendingFgPid_ != pid || pendingFgExplorerShell_ != isExplorerShell) {
        pendingFgPid_ = pid;
        pendingFgProc_ = procLower;
        pendingFgExplorerShell_ = isExplorerShell;
        pendingFgSinceMs_ = nowMs;
        pendingFgCommitted_ = false;
    }
}

void BehaviorEngine::tick(int64_t nowMs) {
    clearExpiredExternal(nowMs);
    refreshCalendar(nowMs);

    // 1. Check keyboard+mouse idle stage
    int64_t idleMs = nowMs - lastInputMs_;
    if (idleStage_ == 0 && idleMs >= thresholds_.mouseIdleMs) {
        idleStage_ = 1;
        cueEvent("mouse-idle");
    } else if (idleStage_ == 1 && idleMs >= thresholds_.longIdleMs) {
        idleStage_ = 2;
        cueEvent("mouse-long-idle");
    }

    // 2. Commit foreground change after 1.2s dwell (filters taskbar/Alt-Tab transient switches)
    if (!pendingFgCommitted_ && (nowMs - pendingFgSinceMs_) >= 1200) {
        pendingFgCommitted_ = true;
        if (pendingFgExplorerShell_) {
            // Desktop/Taskbar shell click does NOT trigger files or app-background churn
            return;
        }
        if (pendingFgPid_ != committedFgPid_) {
            std::string prevKind = activeProgramKind_;
            committedFgPid_ = pendingFgPid_;
            const ProgramRule* rule = findProgram(pendingFgProc_);
            activeProgramKind_ = rule ? rule->kind : "";
            if (rule && rule->kind != prevKind) {
                std::string chosen;
                if (rule->kind == "media" && !audioActive_) chosen = "东张西望";
                else chosen = pickRandom(rule->clips);
                if (!chosen.empty()) queueClip(chosen, "environment", "foreground:" + rule->kind);
            } else if (!prevKind.empty() && !rule) {
                cueEvent("app-background");
            }
        }
    }
}

void BehaviorEngine::refreshCalendar(int64_t nowMs) {
    int y = 0, m = 0, d = 0, hour = 0, day1970 = 0;
    LocalDateParts(nowMs, y, m, d, hour, day1970);
    char keyBuf[16]{};
    std::snprintf(keyBuf, sizeof(keyBuf), "%04d-%02d-%02d", y, m, d);
    std::string key(keyBuf);
    if (key == calendarKey_) return;
    calendarKey_ = key;
    calendarLabel_.clear();
    calendarClips_.clear();

    int lm = 0, ld = 0;
    bool isLeap = false, isChuxi = false;
    if (ComputeChineseLunar(day1970, lm, ld, isLeap, isChuxi)) {
        if (isChuxi) {
            calendarLabel_ = "除夕";
            calendarClips_ = {"吃饺子", "放烟花", "写福字", "收红包"};
            return;
        }
        if (!isLeap) {
            for (const auto& lr : lunarRules_) {
                if (lr.month == lm && lr.day == ld) {
                    calendarLabel_ = lr.label;
                    calendarClips_ = lr.clips;
                    return;
                }
            }
        }
    }
    for (const auto& sr : solarRules_) {
        if (sr.month == m && std::find(sr.days.begin(), sr.days.end(), d) != sr.days.end()) {
            calendarLabel_ = sr.label;
            calendarClips_ = sr.clips;
            return;
        }
    }
}

std::string BehaviorEngine::stateClip(int64_t nowMs, const std::string& mode, const std::string& currentClipId) {
    if (mode == "speaking" && currentStateSource(nowMs) == "audio" && activeProgramKind_ == "media") {
        std::string m = pickRandom({"悠闲哼歌", "轻快摇摆舞", "小提琴演奏"}, currentClipId);
        if (!m.empty()) return m;
    }
    if (mode == "idle" && !isMouseIdle(nowMs)) {
        if (validClipIds_.count("东张西望") && !failedClips_.count("东张西望")) return "东张西望";
    }
    bool inBalanceAlready = std::find(thinkingVarClips_.begin(), thinkingVarClips_.end(), currentClipId) != thinkingVarClips_.end();
    if (mode == "thinking" && isAgentThinking(nowMs) && !inBalanceAlready && !thinkingVarClips_.empty() && rand01() < thinkingVarProb_) {
        std::string bal = pickRandom(thinkingVarClips_, currentClipId);
        if (!bal.empty()) return bal;
    }
    auto it = states_.find(mode);
    if (it != states_.end() && !it->second.empty()) {
        std::string c = pickRandom(it->second, currentClipId);
        if (!c.empty()) return c;
    }
    auto itIdle = states_.find("idle");
    if (itIdle != states_.end()) {
        std::string c = pickRandom(itIdle->second, currentClipId);
        if (!c.empty()) return c;
    }
    return "待机呼吸休闲";
}

std::string BehaviorEngine::baselineClip(int64_t nowMs, const std::string& currentClipId) {
    refreshCalendar(nowMs);
    bool idle = isMouseIdle(nowMs);
    auto eligible = [&](const std::vector<std::string>& items) {
        std::vector<std::string> out;
        for (const auto& id : items) {
            if (!validClipIds_.count(id) || failedClips_.count(id)) continue;
            auto it = lastPickedMs_.find(id);
            if (it == lastPickedMs_.end() || (nowMs - it->second) > 45000) {
                out.push_back(id);
            }
        }
        return out;
    };

    std::vector<std::string> pool;
    if (idle && !calendarClips_.empty() && rand01() < 0.65) {
        pool = eligible(calendarClips_);
    }
    if (pool.empty() && busy_ && rand01() < 0.45) {
        pool = eligible({"摇扇纳凉"});
    }
    if (pool.empty() && !activeProgramKind_.empty() && (!idle || rand01() < 0.25)) {
        for (const auto& pr : programs_) {
            if (pr.kind == activeProgramKind_) {
                pool = eligible((pr.kind == "media" && !audioActive_) ? std::vector<std::string>{"东张西望"} : pr.clips);
                break;
            }
        }
    }
    if (pool.empty() && idle) {
        int y = 0, m = 0, d = 0, hour = 0, day1970 = 0;
        LocalDateParts(nowMs, y, m, d, hour, day1970);
        const std::vector<std::string>* meal = nullptr;
        if (hour >= 7 && hour < 10) meal = &breakfastPool_;
        else if (hour >= 11 && hour < 14) meal = &lunchPool_;
        else if (hour >= 18 && hour < 21) meal = &dinnerPool_;
        if (rand01() < (meal ? 0.30 : 0.20)) {
            if (meal && !meal->empty()) {
                pool = eligible(*meal);
            } else if (hour < 7) {
                pool = eligible({"哈欠连天", "原地小憩沉眠"});
            } else if (m >= 6 && m <= 8) {
                pool = eligible({"吃西瓜", "吃冰淇淋融化", "玩水枪"});
            } else if (m >= 11 || m <= 2) {
                pool = eligible({"涮火锅", "吃糖葫芦", "堆雪人"});
            } else if (m >= 9) {
                pool = eligible({"被落叶淹没"});
            } else {
                pool = eligible({"放风筝", "蝴蝶蜜蜂环绕头顶开花"});
            }
        }
        if (pool.empty()) {
            if (rand01() < 0.65) pool = {"待机呼吸休闲"};
            else pool = eligible(quietPool_);
        }
    }
    if (pool.empty()) {
        pool = idle ? std::vector<std::string>{"待机呼吸休闲"}
                    : std::vector<std::string>{"原地漂浮踏步", "工作状态-忙碌点按", "东张西望"};
    }
    std::string chosen = pickRandom(pool, currentClipId);
    if (chosen.empty()) chosen = "待机呼吸休闲";
    lastPickedMs_[chosen] = nowMs;
    return chosen;
}

QueuedRequest BehaviorEngine::consumeNextClip(const PakArchive& pak, bool /*reducedMotion*/, const std::string& currentClipId) {
    int64_t nowMs = NowEpochMs();
    if (wakeProtected_ && currentClipId == "睡觉-起来") {
        wakeProtected_ = false;
    }
    clearExpiredExternal(nowMs);
    std::string st = currentState(nowMs);
    std::string stSrc = currentStateSource(nowMs);

    QueuedRequest next{};
    if (queued_.valid) {
        next = queued_;
        queued_ = QueuedRequest{};
    } else if (st == "sleeping") {
        next.id = sleepCommitted_ ? "睡觉-循环" : "睡觉-开始";
        next.source = "sleep";
        next.valid = true;
    } else if ((hasExternal_ || (chatgpt_.available && chatgpt_.state != "idle")) && st != "idle" || st == "speaking") {
        next.id = stateClip(nowMs, st, currentClipId);
        next.source = stSrc;
        next.valid = true;
    } else {
        next.id = baselineClip(nowMs, currentClipId);
        next.source = "automatic";
        next.reason = isMouseIdle(nowMs) ? "mouse-idle-context" : "active-context";
        next.valid = true;
    }

    // Balance clip protection: never non-manual unless agentThinking and previous wasn't balance
    bool isBal = std::find(thinkingVarClips_.begin(), thinkingVarClips_.end(), next.id) != thinkingVarClips_.end();
    bool curBal = std::find(thinkingVarClips_.begin(), thinkingVarClips_.end(), currentClipId) != thinkingVarClips_.end();
    if (next.source != "manual" && isBal && (!isAgentThinking(nowMs) || curBal)) {
        if (st == "sleeping") {
            next.id = sleepCommitted_ ? "睡觉-循环" : "睡觉-开始";
            next.source = "sleep";
        } else {
            next.id = pickRandom(states_["thinking"], currentClipId);
            if (next.id.empty()) next.id = "待机呼吸休闲";
            next.source = stSrc;
        }
    }

    if (!pak.findClip(next.id) || failedClips_.count(next.id)) {
        if (st == "sleeping") {
            next.id = !failedClips_.count("睡觉-循环") ? "睡觉-循环" : "睡觉-开始";
            next.source = "sleep";
        } else {
            for (const auto& c : pak.clips()) {
                if (!failedClips_.count(c.id) && !IsSleepClip(c.id) && c.category != "余额动画演示") {
                    next.id = c.id;
                    next.source = "automatic";
                    break;
                }
            }
        }
    }
    return next;
}

void BehaviorEngine::onClipStarted(const std::string& clipId) {
    if (clipId == "睡觉-开始" || clipId == "睡觉-循环") {
        sleepCommitted_ = true;
        wakeProtected_ = false;
    } else if (clipId == "睡觉-起来") {
        sleepCommitted_ = false;
        wakeProtected_ = false;
    } else {
        wakeProtected_ = false;
    }
}

void BehaviorEngine::onClipFailed(const std::string& clipId) {
    failedClips_.insert(clipId);
    if (clipId == "睡觉-起来") {
        wakeProtected_ = false;
        sleepCommitted_ = false;
    }
}

void BehaviorEngine::clearFailedClip(const std::string& clipId) {
    failedClips_.erase(clipId);
}

Json BehaviorEngine::describeBehavior(int64_t nowMs) const {
    Json sig = Json::object();
    if (signals_.hasClipboard) sig["clipboardSequence"] = static_cast<int64_t>(signals_.clipboardSeq);
    if (signals_.hasAc) sig["acOnline"] = signals_.acOnline;
    if (signals_.hasBattery) sig["batteryPercent"] = signals_.batteryPercent;
    else sig["batteryPercent"] = nullptr;
    if (signals_.hasForeground) {
        sig["foregroundProcess"] = signals_.foregroundProcess;
        sig["foregroundPid"] = static_cast<int64_t>(signals_.foregroundPid);
        sig["petForeground"] = signals_.petForeground;
        sig["fullscreen"] = signals_.fullscreen;
    }
    if (!chatgpt_.stats.isNull()) sig["chatgptStats"] = chatgpt_.stats;
    if (signals_.hasCpu) sig["cpuPercent"] = signals_.cpuPercent;
    if (signals_.hasMemory) sig["memoryPercent"] = signals_.memoryPercent;
    if (signals_.hasGpu) sig["gpuPercent"] = signals_.gpuPercent;
    if (signals_.hasGpuTemp) sig["gpuTemperatureC"] = signals_.gpuTempC;
    sig["gpuAvailable"] = signals_.gpuAvailable;

    Json out = Json::object();
    out["network"] = false;
    out["mouseIdleMs"] = lastInputElapsedMs(nowMs);
    out["calendar"] = calendarLabel_;
    if (activeProgramKind_.empty()) out["program"] = nullptr;
    else out["program"] = activeProgramKind_;
    out["busy"] = busy_;
    out["memoryPressure"] = pressure_;
    out["signals"] = std::move(sig);
    if (lastCueId_.empty()) {
        out["lastCue"] = nullptr;
    } else {
        Json lc = Json::object();
        lc["event"] = lastCueEvent_;
        lc["id"] = lastCueId_;
        lc["at"] = lastCueAtMs_;
        out["lastCue"] = std::move(lc);
    }
    return out;
}

}  // namespace ff
