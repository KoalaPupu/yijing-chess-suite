#pragma once

#include <windows.h>
#include <vector>
#include <string>
#include <memory>
#include "../core/game.h"
#include "../core/database.h"
#include "theme.h"

class GameWindow;

class RecordsWindow {
public:
    RecordsWindow(HINSTANCE inst, HWND parent, Database* db);
    ~RecordsWindow();

    static ATOM registerClass(HINSTANCE inst);
    bool create();
    HWND hwnd() const { return hwnd_; }
    void closeNow();

private:
    struct FilterPill {
        int index = 0;
        std::wstring label;
        Gdiplus::RectF rect;
    };

    HINSTANCE inst_ = nullptr;
    HWND parent_ = nullptr;
    HWND hwnd_ = nullptr;
    Database* db_ = nullptr;

    int dpi_ = 96;
    float scale_ = 1.0f;
    float width_ = 1030.0f;
    float height_ = 720.0f;

    int filter_ = 0; // 0 all, then 1..5 in gameTypeOrder(): go, gomoku, xiangqi, chess, junqi
    std::vector<FilterPill> filters_;
    Gdiplus::RectF backRect_;
    Gdiplus::RectF listRect_;
    Gdiplus::RectF detailRect_;
    Gdiplus::RectF listRowsRect_;
    Gdiplus::RectF detailMovesRect_;
    Gdiplus::RectF replayRect_;
    Gdiplus::RectF resumeRect_;

    std::unique_ptr<GameWindow> viewer_;
    std::vector<GameRecord> games_;
    std::vector<MoveRecord> moves_;
    Stats stats_;
    long long selectedId_ = 0;
    int listScroll_ = 0;
    int detailScroll_ = 0;
    int hoverFilter_ = -1;
    int hoverBack_ = -1;
    int hoverRow_ = -1;
    int hoverAction_ = -1;

    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT handle(UINT msg, WPARAM wParam, LPARAM lParam);

    std::wstring filterKey() const;
    void reload();
    void selectGame(long long id, bool resetDetail);
    int rowAt(float x, float y) const;
    const FilterPill* pillAt(float x, float y) const;
    const GameRecord* selectedRecord() const;
    bool canReplaySelected() const;
    bool canResumeSelected() const;
    void openRecordViewer(long long id, bool resume);
    void layout(float w, float h);
    void paint(HDC hdc);
    void drawHeader(Gdiplus::Graphics& g) const;
    void drawList(Gdiplus::Graphics& g) const;
    void drawDetail(Gdiplus::Graphics& g) const;
    std::wstring resultLabel(const std::wstring& key) const;
    Gdiplus::Color resultColor(const std::wstring& key) const;
};
