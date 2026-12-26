#pragma once

#include <windows.h>
#include <windowsx.h>

inline constexpr const wchar_t* kMainWindowClass = L"YiJingMainWindow";
inline constexpr const wchar_t* kGameWindowClass = L"YiJingGameWindow";
inline constexpr const wchar_t* kRecordsWindowClass = L"YiJingRecordsWindow";

inline constexpr UINT kMsgChildClosed = WM_APP + 20;
inline constexpr UINT_PTR kAiTimerId = 1;

inline int DpiOf(HWND hwnd) {
    int dpi = hwnd ? (int)GetDpiForWindow(hwnd) : 0;
    if (dpi <= 0) {
        HDC dc = GetDC(nullptr);
        dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
        if (dc) ReleaseDC(nullptr, dc);
    }
    return dpi > 0 ? dpi : 96;
}

inline int ScaleDpi(int v, int dpi) { return MulDiv(v, dpi, 96); }

inline RECT CenterRectOn(HWND parent, int width, int height) {
    RECT work{};
    HMONITOR mon = parent ? MonitorFromWindow(parent, MONITOR_DEFAULTTONEAREST) : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (mon && GetMonitorInfoW(mon, &mi)) work = mi.rcWork;
    else { work.left = 0; work.top = 0; work.right = GetSystemMetrics(SM_CXSCREEN); work.bottom = GetSystemMetrics(SM_CYSCREEN); }
    int w = width, h = height;
    int maxW = work.right - work.left, maxH = work.bottom - work.top;
    if (w > maxW) w = maxW;
    if (h > maxH) h = maxH;
    int x, y;
    if (parent) {
        RECT pr{};
        GetWindowRect(parent, &pr);
        x = pr.left + ((pr.right - pr.left) - w) / 2;
        y = pr.top + ((pr.bottom - pr.top) - h) / 2;
    } else {
        x = work.left + (maxW - w) / 2;
        y = work.top + (maxH - h) / 2;
    }
    if (x < work.left) x = work.left;
    if (y < work.top) y = work.top;
    if (x + w > work.right) x = work.right - w;
    if (y + h > work.bottom) y = work.bottom - h;
    return RECT{x, y, x + w, y + h};
}
