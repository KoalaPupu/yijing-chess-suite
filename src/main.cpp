#include <windows.h>
#include <gdiplus.h>
#include <memory>
#include <string>

#include "ui/main_window.h"
#include "ui/game_window.h"
#include "ui/records_window.h"
#include "ui/app.h"
#include "core/database.h"
#include "util.h"

namespace {

std::wstring executableDir() {
    wchar_t buf[MAX_PATH * 4]{};
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    std::wstring path(buf, n);
    size_t pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? L"." : path.substr(0, pos);
}

bool tryOpenDatabase(Database& db, const std::wstring& dir, std::wstring* error) {
    CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring path = dir + L"\\yijing.db";
    return db.open(util::toUtf8(path), error);
}

} // namespace

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int nCmdShow) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    Gdiplus::GdiplusStartupInput gdiInput;
    ULONG_PTR gdiToken = 0;
    if (Gdiplus::GdiplusStartup(&gdiToken, &gdiInput, nullptr) != Gdiplus::Ok) {
        MessageBoxW(nullptr, L"无法初始化图形子系统。", L"弈境", MB_OK | MB_ICONERROR);
        return 1;
    }

    Database db;
    std::wstring err;
    bool opened = false;
    std::wstring primary = executableDir() + L"\\data";
    if (tryOpenDatabase(db, primary, &err)) {
        opened = true;
    } else {
        wchar_t local[MAX_PATH]{};
        DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
        if (n > 0) {
            std::wstring fallback = std::wstring(local) + L"\\YiJingChess";
            if (tryOpenDatabase(db, fallback, &err)) opened = true;
        }
    }
    if (!opened) {
        db.open(":memory:", &err);
        std::wstring msg = L"无法写入本地棋谱库，本次对局只保存在内存中：\n" + err;
        MessageBoxW(nullptr, msg.c_str(), L"弈境 · 棋谱库", MB_OK | MB_ICONWARNING);
    }

    if (!MainWindow::registerClass(inst) || !GameWindow::registerClass(inst) || !RecordsWindow::registerClass(inst)) {
        MessageBoxW(nullptr, L"无法注册窗口类。", L"弈境", MB_OK | MB_ICONERROR);
        db.close();
        Gdiplus::GdiplusShutdown(gdiToken);
        return 1;
    }

    auto mainWindow = std::make_unique<MainWindow>(inst, &db);
    if (!mainWindow->create(nCmdShow)) {
        MessageBoxW(nullptr, L"无法创建主窗口。", L"弈境", MB_OK | MB_ICONERROR);
        mainWindow.reset();
        db.close();
        Gdiplus::GdiplusShutdown(gdiToken);
        return 1;
    }

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    mainWindow.reset();
    db.close();
    Gdiplus::GdiplusShutdown(gdiToken);
    return 0;
}
