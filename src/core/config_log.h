#pragma once
#include "common.h"
#include "json.h"
#include "pak_loader.h"

#include <deque>
#include <mutex>
#include <string>

namespace ff {

inline constexpr int kSizeMin = 96;
inline constexpr int kSizeMax = 2048;

struct AppSettings {
    int version = 1;
    int size = 440;
    int opacity = 100;
    double playbackRate = 1.0;
    bool clickThrough = false;
    bool hasX = false;
    bool hasY = false;
    int x = 0;
    int y = 0;
    bool audioEnabled = true;
    bool launchOnStartup = false;
    VisualBounds visualBounds{};
    int port = 47839;
    std::string token;
};

class ConfigAndLog {
public:
    bool init(const std::wstring& repoRoot);

    const std::wstring& dataDir() const { return dataDir_; }
    const std::wstring& logDir() const { return logDir_; }
    const std::wstring& repoRoot() const { return repoRoot_; }

    AppSettings loadSettings();
    bool saveSettings(const AppSettings& s);

    bool syncStartupRegistry(bool enabled, const std::wstring& vbsPath);
    bool isStartupRegistryEnabled() const;

    void logEdge(const std::string& event, const Json& details = Json::object());
    void recordIdleRing(const std::string& event, const Json& details = Json::object());
    Json recentIdleEvents() const;

private:
    void pruneLogsLocked();

    std::wstring repoRoot_;
    std::wstring dataDir_;
    std::wstring settingsFile_;
    std::wstring logDir_;
    std::string lastLogDay_;

    mutable std::mutex logMu_;
    std::deque<Json> idleRing_;
};

}  // namespace ff
