#pragma once

#include <windows.h>
#include <memory>
#include <array>
#include "../core/game.h"
#include "../core/database.h"
#include "theme.h"

class GameWindow;
class RecordsWindow;

class MainWindow {
public:
    MainWindow(HINSTANCE inst, Database* db);
    ~MainWindow();

    static ATOM registerClass(HINSTANCE inst);
    bool create(int nCmdShow);
    HWND hwnd() const { return hwnd_; }

private:
    struct CardGeom {
        GameType type{};
        Gdiplus::RectF rect;
    };

    HINSTANCE inst_ = nullptr;
    Database* db_ = nullptr;
    HWND hwnd_ = nullptr;
    int dpi_ = 96;
    float scale_ = 1.0f;
    float width_ = 1200.0f;
    float height_ = 840.0f;

    std::vector<CardGeom> cards_;
    Gdiplus::RectF recordsRect_;
    Gdiplus::RectF recordsTile_;
    std::array<Gdiplus::RectF, 3> diffRects_;
    AiDifficulty difficulty_ = AiDifficulty::Normal;
    int hoverCard_ = -1;
    bool hoverRecords_ = false;
    bool hoverRecordTile_ = false;
    int hoverDiff_ = -1;
    Stats overall_;
    Stats perGame_[5];
    bool statsLoaded_ = false;

    std::unique_ptr<GameWindow> game_;
    std::unique_ptr<RecordsWindow> records_;

    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT handle(UINT msg, WPARAM wParam, LPARAM lParam);
    void layout(float w, float h);
    void refreshStats();
    void openGame(GameType type);
    void openRecords();
    void paint(HDC hdc);
    void drawLeftPanel(Gdiplus::Graphics& g) const;
    void drawCards(Gdiplus::Graphics& g) const;
    void drawCard(Gdiplus::Graphics& g, const CardGeom& card, bool hover) const;
    void drawRecordsTile(Gdiplus::Graphics& g) const;
    void drawDifficultyControl(Gdiplus::Graphics& g) const;
    void drawIcon(Gdiplus::Graphics& g, int type, float cx, float cy, float radius) const;
};
