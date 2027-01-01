#pragma once

#include <windows.h>
#include <memory>
#include <vector>
#include <string>
#include "../core/game.h"
#include "../core/database.h"
#include "theme.h"

class GameWindow {
public:
    GameWindow(HINSTANCE inst, HWND parent, Database* db, GameType type, AiDifficulty difficulty);
    GameWindow(HINSTANCE inst, HWND parent, Database* db, long long archiveId, bool resume);
    ~GameWindow();

    static ATOM registerClass(HINSTANCE inst);
    bool create();
    HWND hwnd() const { return hwnd_; }
    void closeNow();
    const std::wstring& loadError() const { return archiveError_; }

private:
    enum class Mode { Live, Replay };
    enum ButtonId {
        BtnBack = 1, BtnNew, BtnUndo, BtnResign, BtnPass, BtnStart, BtnShuffle,
        BtnFirstStep, BtnPrevStep, BtnNextStep, BtnLastStep, BtnBranch, BtnContinue
    };

    struct Button {
        int id = 0;
        std::wstring label;
        Gdiplus::RectF rect;
        bool enabled = true;
    };

    HINSTANCE inst_ = nullptr;
    HWND parent_ = nullptr;
    HWND hwnd_ = nullptr;
    Database* db_ = nullptr;
    GameType type_;
    AiDifficulty difficulty_ = AiDifficulty::Normal;
    std::unique_ptr<GameEngine> engine_;

    Mode mode_ = Mode::Live;
    bool archiveWindow_ = false;
    bool resumeWindow_ = false;
    bool fromRecords_ = false;
    long long archiveId_ = 0;
    long long gameId_ = 0;
    int recordedMoves_ = 0;
    int basePly_ = 0;
    int carriedDurationSec_ = 0;
    bool thinking_ = false;
    bool resultSaved_ = false;
    ULONGLONG startTick_ = 0;

    GameRecord archiveRecord_;
    std::vector<MoveRecord> archiveMoves_;
    int replayStep_ = 0;
    std::wstring archiveError_;

    int selected_ = -1;
    std::vector<int> targets_;
    int hoverCell_ = -1;
    int hoverBtn_ = -1;
    int historyScroll_ = 0;

    int dpi_ = 96;
    float scale_ = 1.0f;
    float width_ = 1160.0f;
    float height_ = 830.0f;

    std::vector<Button> buttons_;
    Gdiplus::RectF sideRect_;
    Gdiplus::RectF boardArea_;
    Gdiplus::RectF boardRect_;
    Gdiplus::RectF historyRect_;
    Gdiplus::RectF passRect_;
    Gdiplus::RectF startRect_;
    Gdiplus::RectF shuffleRect_;
    Gdiplus::RectF firstRect_, prevRect_, nextRect_, lastRect_;
    Gdiplus::RectF branchRect_, continueRect_;
    float gridX_ = 0.0f, gridY_ = 0.0f;
    float cellW_ = 0.0f, cellH_ = 0.0f;
    float gridW_ = 0.0f, gridH_ = 0.0f;

    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT handle(UINT msg, WPARAM wParam, LPARAM lParam);

    bool replayMode() const { return mode_ == Mode::Replay; }
    void startNewGame();
    void createGameRecord();
    bool setupMode() const { return engine_ && engine_->inSetup(); }
    bool loadArchiveEngine(int step);
    void setReplayStep(int step);
    bool beginLiveResume();
    bool branchAtCurrentStep();
    bool continueOriginal();
    void updateWindowTitle();
    std::wstring windowTitle() const;
    void handleSetupClick(int cell);
    void layout(float w, float h);
    void paint(HDC hdc);
    void drawHeader(Gdiplus::Graphics& g) const;
    void drawSidebar(Gdiplus::Graphics& g) const;
    void drawBoard(Gdiplus::Graphics& g) const;
    void drawGoBoard(Gdiplus::Graphics& g) const;
    void drawGomokuBoard(Gdiplus::Graphics& g) const;
    void drawXiangqiBoard(Gdiplus::Graphics& g) const;
    void drawChessBoard(Gdiplus::Graphics& g) const;
    void drawJunqiBoard(Gdiplus::Graphics& g) const;
    void drawResultOverlay(Gdiplus::Graphics& g) const;
    void drawButton(Gdiplus::Graphics& g, const Button& b) const;
    void drawSetupGuide(Gdiplus::Graphics& g, const Gdiplus::RectF& area) const;

    int hitCell(float x, float y) const;
    const Button* hitButton(float x, float y) const;
    void onBoardClick(float x, float y);
    void onButton(int id);
    void onAiTimer();
    void clearSelection();
    void syncMovesToDb();
    void finalizeGame();
    void abandonCurrent();
    void undoMove();
    void handleHumanMove(int from, int to);
    int choosePromotion();

    float dipX(LPARAM lParam) const;
    float dipY(LPARAM lParam) const;
};
