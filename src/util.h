#pragma once

#include <windows.h>
#include <string>
#include <string_view>
#include <algorithm>

namespace util {

inline std::string toUtf8(const std::wstring& s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n, nullptr, nullptr);
    return out;
}

inline std::wstring fromUtf8(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n);
    return out;
}

inline std::wstring fromUtf8(const char* s) {
    if (!s) return {};
    return fromUtf8(std::string(s));
}

inline std::wstring nowLocalString() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t buf[32]{};
    swprintf(buf, 32, L"%04d-%02d-%02d %02d:%02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

inline std::wstring shortDateTime(const std::wstring& s) {
    // "2026-12-26 17:14:54" -> "12-26 17:14"
    if (s.size() >= 16) return s.substr(5, 11);
    return s;
}

inline std::wstring formatDuration(int seconds) {
    if (seconds < 0) seconds = 0;
    if (seconds < 60) return std::to_wstring(seconds) + L" 秒";
    int m = seconds / 60;
    int s = seconds % 60;
    if (m < 60) return std::to_wstring(m) + L" 分 " + std::to_wstring(s) + L" 秒";
    int h = m / 60;
    m %= 60;
    return std::to_wstring(h) + L" 小时 " + std::to_wstring(m) + L" 分";
}

inline std::wstring formatScore(double v) {
    int whole = (int)v;
    bool half = (v - whole) > 0.25;
    if (half) return std::to_wstring(whole) + L".5";
    return std::to_wstring(whole);
}

inline bool startsWith(const std::wstring& s, const std::wstring& prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

inline std::wstring trim(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && iswspace(s[a])) ++a;
    while (b > a && iswspace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

} // namespace util
