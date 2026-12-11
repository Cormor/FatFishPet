#include "config_log.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ff {

namespace {

bool IsValidHex64(const std::string& s) {
    if (s.size() != 64) return false;
    for (char c : s) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

bool ParseYmdUtcDays(const std::string& ymd, int64_t& outSec) {
    if (ymd.size() != 10 || ymd[4] != '-' || ymd[7] != '-') return false;
    SYSTEMTIME st{};
    int y = 0, m = 0, d = 0;
    if (sscanf_s(ymd.c_str(), "%d-%d-%d", &y, &m, &d) != 3) return false;
    st.wYear = static_cast<WORD>(y);
    st.wMonth = static_cast<WORD>(m);
    st.wDay = static_cast<WORD>(d);
    st.wHour = 23;
    st.wMinute = 59;
    st.wSecond = 59;
    FILETIME ft{};
    if (!SystemTimeToFileTime(&st, &ft)) return false;
    ULARGE_INTEGER uli{};
    uli.LowPart = ft.dwLowDateTime;
    uli.HighPart = ft.dwHighDateTime;
    outSec = static_cast<int64_t>((uli.QuadPart - 116444736000000000ULL) / 10000000ULL);
    return true;
}

constexpr wchar_t kRunRegKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValueName[] = L"FatFishPet";

}  // namespace

bool ConfigAndLog::init(const std::wstring& repoRoot) {
    repoRoot_ = repoRoot;
    PWSTR home = nullptr;
    std::wstring homeDir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Profile, 0, nullptr, &home)) && home) {
        homeDir = home;
        CoTaskMemFree(home);
    } else {
        wchar_t buf[MAX_PATH]{};
        if (GetEnvironmentVariableW(L"USERPROFILE", buf, MAX_PATH) > 0) homeDir = buf;
        else homeDir = L".";
    }
    dataDir_ = homeDir + L"\\.config\\FatFishPet";
    EnsureDirectoryTree(dataDir_);
    settingsFile_ = dataDir_ + L"\\settings.json";
    logDir_ = dataDir_ + L"\\logs";
    EnsureDirectoryTree(logDir_);
    return true;
}

AppSettings ConfigAndLog::loadSettings() {
    AppSettings s;
    std::string raw;
    Json j;
    if (ReadWholeFile(settingsFile_, raw)) {
        if (!JsonParser::parse(raw, j) || !j.isObject()) {
            Json d = Json::object();
            d["message"] = "settings.json parse error";
            logEdge("settings-load-error", d);
            j = Json::object();
        }
    }

    if (j.get("size").isNumber()) {
        int sz = static_cast<int>(std::llround(j.get("size").asNum(440.0)));
        s.size = std::clamp(sz, kSizeMin, kSizeMax);
    }
    if (j.get("opacity").isNumber()) {
        int op = static_cast<int>(std::llround(j.get("opacity").asNum(100.0)));
        s.opacity = std::clamp(op, 0, 100);
    }
    if (j.get("playbackRate").isNumber()) {
        double r = std::clamp(j.get("playbackRate").asNum(1.0), 0.5, 2.0);
        s.playbackRate = std::round(r * 20.0) / 20.0;
    }
    if (j.get("clickThrough").isBool()) {
        s.clickThrough = j.get("clickThrough").asBool(false);
    }
    if (j.get("x").isNumber()) {
        s.hasX = true;
        s.x = static_cast<int>(std::llround(j.get("x").asNum(0.0)));
    }
    if (j.get("y").isNumber()) {
        s.hasY = true;
        s.y = static_cast<int>(std::llround(j.get("y").asNum(0.0)));
    }
    if (j.get("audioEnabled").isBool()) {
        s.audioEnabled = j.get("audioEnabled").asBool(true);
    }
    if (j.get("launchOnStartup").isBool()) {
        s.launchOnStartup = j.get("launchOnStartup").asBool(false);
    } else {
        s.launchOnStartup = isStartupRegistryEnabled();
    }

    const Json& vb = j.get("visualBounds");
    if (vb.isObject() &&
        vb.get("left").isNumber() && vb.get("top").isNumber() &&
        vb.get("right").isNumber() && vb.get("bottom").isNumber()) {
        float l = static_cast<float>(vb.get("left").asNum());
        float t = static_cast<float>(vb.get("top").asNum());
        float r = static_cast<float>(vb.get("right").asNum());
        float b = static_cast<float>(vb.get("bottom").asNum());
        if (l >= 0.0f && l <= 1.0f && t >= 0.0f && t <= 1.0f &&
            r >= 0.0f && r <= 1.0f && b >= 0.0f && b <= 1.0f &&
            r > l && b > t) {
            s.visualBounds = VisualBounds{l, t, r, b, true};
        }
    }

    if (j.get("port").isNumber()) {
        int p = j.get("port").asInt(47839);
        if (p >= 1024 && p <= 65535) s.port = p;
    }

    std::string tok = j.get("token").asStr();
    if (IsValidHex64(tok)) {
        s.token = tok;
    } else {
        s.token = RandomHex(32);
    }
    return s;
}

bool ConfigAndLog::saveSettings(const AppSettings& s) {
    Json j = Json::object();
    j["version"] = 1;
    j["size"] = s.size;
    j["opacity"] = s.opacity;
    j["playbackRate"] = s.playbackRate;
    j["clickThrough"] = s.clickThrough;
    if (s.hasX) j["x"] = s.x; else j["x"] = nullptr;
    if (s.hasY) j["y"] = s.y; else j["y"] = nullptr;
    j["audioEnabled"] = s.audioEnabled;
    j["launchOnStartup"] = s.launchOnStartup;
    if (s.visualBounds.valid) {
        Json vb = Json::object();
        vb["left"] = static_cast<double>(s.visualBounds.left);
        vb["top"] = static_cast<double>(s.visualBounds.top);
        vb["right"] = static_cast<double>(s.visualBounds.right);
        vb["bottom"] = static_cast<double>(s.visualBounds.bottom);
        j["visualBounds"] = std::move(vb);
    } else {
        j["visualBounds"] = nullptr;
    }
    j["port"] = s.port;
    j["token"] = s.token;
    std::string encoded = j.dump(2);
    encoded.push_back('\n');
    if (!WriteFileAtomic(settingsFile_, encoded.data(), encoded.size())) {
        Json d = Json::object();
        d["message"] = "settings.json write failed";
        logEdge("settings-save-error", d);
        return false;
    }
    return true;
}

bool ConfigAndLog::isStartupRegistryEnabled() const {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegKey, 0, KEY_READ, &key) != ERROR_SUCCESS) return false;
    DWORD type = 0, bytes = 0;
    LSTATUS st = RegQueryValueExW(key, kRunValueName, nullptr, &type, nullptr, &bytes);
    RegCloseKey(key);
    return st == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && bytes > sizeof(wchar_t);
}

bool ConfigAndLog::syncStartupRegistry(bool enabled, const std::wstring& vbsPath) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunRegKey, 0, nullptr, 0, KEY_SET_VALUE | KEY_READ, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    LSTATUS st = ERROR_SUCCESS;
    if (enabled) {
        std::wstring cmd = L"wscript.exe //B \"" + vbsPath + L"\"";
        st = RegSetValueExW(key, kRunValueName, 0, REG_SZ,
                            reinterpret_cast<const BYTE*>(cmd.c_str()),
                            static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
    } else {
        st = RegDeleteValueW(key, kRunValueName);
        if (st == ERROR_FILE_NOT_FOUND) st = ERROR_SUCCESS;
    }
    RegCloseKey(key);
    return st == ERROR_SUCCESS;
}

void ConfigAndLog::pruneLogsLocked() {
    std::wstring pattern = logDir_ + L"\\*.jsonl";
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;

    struct Entry {
        std::string name;
        std::wstring full;
        uint64_t size;
        int64_t dayEndSec;
    };
    std::vector<Entry> entries;
    uint64_t total = 0;
    do {
        if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        std::string name = WideToUtf8(fd.cFileName);
        if (name.size() != 16 || name.substr(10) != ".jsonl") continue;
        int64_t sec = 0;
        if (!ParseYmdUtcDays(name.substr(0, 10), sec)) continue;
        uint64_t sz = (static_cast<uint64_t>(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
        entries.push_back({name, logDir_ + L"\\" + fd.cFileName, sz, sec});
        total += sz;
    } while (FindNextFileW(h, &fd));
    FindClose(h);

    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        return a.name < b.name;
    });
    const int64_t cutoffSec = NowEpochMs() / 1000 - 30LL * 86400LL;
    bool oversize = total > 30ULL * 1024ULL * 1024ULL;
    for (const auto& e : entries) {
        if (e.dayEndSec < cutoffSec || (oversize && total > 20ULL * 1024ULL * 1024ULL)) {
            if (DeleteFileW(e.full.c_str())) {
                total = total >= e.size ? total - e.size : 0;
            }
        }
    }
}

void ConfigAndLog::logEdge(const std::string& event, const Json& details) {
    std::lock_guard<std::mutex> lock(logMu_);
    EnsureDirectoryTree(logDir_);
    SYSTEMTIME st{};
    GetSystemTime(&st);
    char dayBuf[16]{};
    std::snprintf(dayBuf, sizeof(dayBuf), "%04u-%02u-%02u", st.wYear, st.wMonth, st.wDay);
    std::string day(dayBuf);
    if (day != lastLogDay_) {
        lastLogDay_ = day;
        pruneLogsLocked();
    }

    Json lineObj = Json::object();
    lineObj["at"] = FormatIsoUtcNow();
    lineObj["event"] = event;
    if (details.isObject()) {
        for (const auto& kv : details.o) {
            if (kv.first == "token" || kv.first == "authorization") continue;
            lineObj[kv.first] = kv.second;
        }
    }
    std::string line = lineObj.dump(-1);
    if (line.size() > 3999) {
        line.resize(3999);
        // Ensure valid UTF-8 boundary when truncating
        while (!line.empty() && (static_cast<unsigned char>(line.back()) & 0xC0) == 0x80) line.pop_back();
        if (!line.empty() && (static_cast<unsigned char>(line.back()) & 0x80) != 0) line.pop_back();
    }
    line.push_back('\n');

    std::wstring file = logDir_ + L"\\" + Utf8ToWide(day) + L".jsonl";
    WIN32_FILE_ATTRIBUTE_DATA attr{};
    uint64_t curSize = 0;
    if (GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &attr)) {
        curSize = (static_cast<uint64_t>(attr.nFileSizeHigh) << 32) | attr.nFileSizeLow;
    }

    if (curSize + line.size() > 1024ULL * 1024ULL) {
        std::string old;
        if (ReadWholeFile(file, old)) {
            size_t tailStart = old.size() > 512 * 1024 ? old.size() - 512 * 1024 : 0;
            size_t nl = old.find('\n', tailStart);
            std::string trimmed = (nl != std::string::npos && nl + 1 < old.size())
                                      ? old.substr(nl + 1)
                                      : std::string();
            trimmed += line;
            WriteFileAtomic(file, trimmed.data(), trimmed.size());
            return;
        }
    }

    HANDLE fh = CreateFileW(file.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (fh != INVALID_HANDLE_VALUE) {
        DWORD wr = 0;
        WriteFile(fh, line.data(), static_cast<DWORD>(line.size()), &wr, nullptr);
        CloseHandle(fh);
    }
}

void ConfigAndLog::recordIdleRing(const std::string& event, const Json& details) {
    std::lock_guard<std::mutex> lock(logMu_);
    Json item = Json::object();
    item["at"] = FormatIsoUtcNow();
    item["event"] = event;
    if (details.isObject()) {
        for (const auto& kv : details.o) {
            if (kv.first == "token" || kv.first == "authorization") continue;
            item[kv.first] = kv.second;
        }
    }
    idleRing_.push_back(std::move(item));
    while (idleRing_.size() > 200) idleRing_.pop_front();
}

Json ConfigAndLog::recentIdleEvents() const {
    std::lock_guard<std::mutex> lock(logMu_);
    Json arr = Json::array();
    for (const auto& it : idleRing_) arr.a.push_back(it);
    return arr;
}

}  // namespace ff
