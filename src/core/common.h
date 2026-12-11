#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <shlobj.h>
#include <shlwapi.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace ff {

inline std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) return {};
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

inline std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), len, nullptr, nullptr);
    return out;
}

inline std::string ToLowerAscii(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

inline std::wstring ToLowerWide(std::wstring s) {
    for (wchar_t& c : s) {
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
    }
    return s;
}

inline int64_t NowEpochMs() {
    FILETIME ft{};
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER uli{};
    uli.LowPart = ft.dwLowDateTime;
    uli.HighPart = ft.dwHighDateTime;
    return static_cast<int64_t>((uli.QuadPart - 116444736000000000ULL) / 10000ULL);
}

inline double NowMonotonicMs() {
    static LARGE_INTEGER freq = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return f;
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) * 1000.0 / static_cast<double>(freq.QuadPart);
}

inline double NowMonotonicSec() {
    return NowMonotonicMs() * 0.001;
}

inline std::string BytesToHexLower(const uint8_t* data, size_t len) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(len * 2);
    for (size_t i = 0; i < len; ++i) {
        out.push_back(kHex[(data[i] >> 4) & 0xF]);
        out.push_back(kHex[data[i] & 0xF]);
    }
    return out;
}

inline std::string RandomHex(size_t numBytes) {
    std::vector<uint8_t> buf(numBytes);
    if (BCryptGenRandom(nullptr, buf.data(), static_cast<ULONG>(buf.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        LARGE_INTEGER pc{};
        QueryPerformanceCounter(&pc);
        uint64_t seed = static_cast<uint64_t>(pc.QuadPart) ^ (static_cast<uint64_t>(GetCurrentProcessId()) << 32) ^ GetTickCount64();
        for (size_t i = 0; i < buf.size(); ++i) {
            seed ^= seed << 13;
            seed ^= seed >> 7;
            seed ^= seed << 17;
            buf[i] = static_cast<uint8_t>(seed & 0xFF);
        }
    }
    return BytesToHexLower(buf.data(), buf.size());
}

inline bool TimingSafeEqual(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    volatile uint8_t diff = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        diff |= static_cast<uint8_t>(a[i]) ^ static_cast<uint8_t>(b[i]);
    }
    return diff == 0;
}

inline bool EnsureDirectoryTree(const std::wstring& dir) {
    if (dir.empty()) return false;
    int rc = SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    return rc == ERROR_SUCCESS || rc == ERROR_ALREADY_EXISTS || rc == ERROR_FILE_EXISTS;
}

inline std::wstring GetExeDirectory() {
    wchar_t buf[MAX_PATH]{};
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return L".";
    std::wstring path(buf, n);
    size_t pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? L"." : path.substr(0, pos);
}

inline bool HasRepoMarkerFiles(const std::wstring& dir) {
    return GetFileAttributesW((dir + L"\\behavior-rules.json").c_str()) != INVALID_FILE_ATTRIBUTES &&
           GetFileAttributesW((dir + L"\\settings.html").c_str()) != INVALID_FILE_ATTRIBUTES;
}

inline std::wstring GetRepoRootDirectory() {
    // EXE lives in <repo>\runtime\FatFishPet.exe (or <repo>\FatFishPet.exe)
    std::wstring exeDir = GetExeDirectory();
    if (GetFileAttributesW((exeDir + L"\\assets\\fatfish.pak").c_str()) != INVALID_FILE_ATTRIBUTES) {
        return exeDir;
    }
    size_t pos = exeDir.find_last_of(L"\\/");
    std::wstring parent = (pos != std::wstring::npos) ? exeDir.substr(0, pos) : std::wstring{};
    if (!parent.empty() && GetFileAttributesW((parent + L"\\assets\\fatfish.pak").c_str()) != INVALID_FILE_ATTRIBUTES) {
        return parent;
    }
    if (HasRepoMarkerFiles(exeDir)) return exeDir;
    if (!parent.empty() && HasRepoMarkerFiles(parent)) return parent;
    if (pos != std::wstring::npos && ToLowerWide(exeDir.substr(pos + 1)) == L"runtime" && !parent.empty()) {
        return parent;
    }
    return exeDir;
}

inline bool ReadWholeFile(const std::wstring& path, std::string& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 0 || sz.QuadPart > 64LL * 1024 * 1024) {
        CloseHandle(h);
        return false;
    }
    out.resize(static_cast<size_t>(sz.QuadPart));
    size_t off = 0;
    while (off < out.size()) {
        DWORD chunk = static_cast<DWORD>(std::min<size_t>(out.size() - off, 1024 * 1024));
        DWORD rd = 0;
        if (!ReadFile(h, out.data() + off, chunk, &rd, nullptr) || rd == 0) {
            CloseHandle(h);
            return false;
        }
        off += rd;
    }
    CloseHandle(h);
    return true;
}

inline bool WriteFileAtomic(const std::wstring& path, const void* data, size_t size) {
    std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    size_t off = 0;
    bool ok = true;
    const uint8_t* ptr = static_cast<const uint8_t*>(data);
    while (off < size) {
        DWORD chunk = static_cast<DWORD>(std::min<size_t>(size - off, 1024 * 1024));
        DWORD wr = 0;
        if (!WriteFile(h, ptr + off, chunk, &wr, nullptr) || wr != chunk) {
            ok = false;
            break;
        }
        off += wr;
    }
    if (ok) FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

inline std::string FormatIsoUtcNow() {
    SYSTEMTIME st{};
    GetSystemTime(&st);
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    return std::string(buf);
}

inline std::string FormatLocalDateYmd() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "%04u-%02u-%02u", st.wYear, st.wMonth, st.wDay);
    return std::string(buf);
}

}  // namespace ff
