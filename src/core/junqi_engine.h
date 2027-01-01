#pragma once

#include "game.h"
#include <array>
#include <random>
#include <vector>

// Chinese Land Battle chess (Junqi / Luzhanqi), 5 columns x 12 rows.
// Human (Red) is at the bottom, AI (Blue) at the top. Pieces start hidden ("dark chess").
class JunqiEngine : public GameEngine {
public:
    static constexpr int ROWS = 12;
    static constexpr int COLS = 5;
    static constexpr int CELLS = ROWS * COLS;

    enum Type {
        FLAG = 0, BOMB = 1, MINE = 2, ENGINEER = 3, PLATOON = 4, COMPANY = 5,
        BATTALION = 6, REGIMENT = 7, BRIGADE = 8, DIVISION = 9, ARMY = 10, COMMANDER = 11
    };

    struct Cell {
        int8_t owner = -1; // -1 empty, 0 human (Red), 1 AI (Blue)
        int8_t type = 0;
        bool revealed = false;
    };

    JunqiEngine();

    void newGame() override;
    bool humanTurn() const override { return turn_ == 0; }
    bool inSetup() const override { return setup_; }
    std::vector<int> targets(int from) const override;
    bool canSelect(int cell) const override;
    bool playHuman(Move m) override;
    Move chooseAI() override;
    bool playAI(Move m) override;
    bool undo() override;
    bool canUndo() const override { return !setup_ && !over_ && !history_.empty(); }
    void resign() override;
    bool setupSwap(int a, int b) override;
    bool setupRandomize() override;
    bool setupStart() override;
    std::wstring archiveInitialState() const override;
    bool restoreArchiveInitial(const std::wstring& code) override;
    std::wstring statusLine() const override;
    std::wstring humanLabel() const override { return L"你 · 红方"; }
    std::wstring aiLabel() const override { return L"电脑 · 蓝方"; }
    std::vector<std::wstring> infoLines() const override;
    int rows() const override { return ROWS; }
    int cols() const override { return COLS; }
    int pieceAt(int cell) const override;

    Cell cellAt(int cell) const;
    int sideToMove() const { return turn_; }
    int humanRemaining() const;
    int aiRemaining() const;
    std::wstring lastEvent() const { return lastEvent_; }
    static const wchar_t* typeName(int type);

    // Board topology, also used by the UI for drawing roads and railways.
    static bool isCampNode(int idx);
    static bool isHQNode(int idx);
    static bool isRailNode(int idx);
    static bool railEdge(int a, int b);
    static bool roadEdge(int a, int b);
    static bool isAdjacentNode(int a, int b);

private:
    struct Snap {
        std::array<Cell, CELLS> board;
        int turn;
        int noBattlePlies;
        int known[12];
        std::wstring lastEvent;
    };

    std::array<Cell, CELLS> board_{};
    bool setup_ = true;
    std::wstring setupMessage_;
    int turn_ = 0;
    int noBattlePlies_ = 0;
    int humanKnown_[12] = {};
    std::wstring lastEvent_;
    std::vector<Snap> snaps_;
    std::mt19937_64 rng_;

    void setupSide(int owner);
    bool applyReal(bool human, Move m);
    std::vector<int> movesFrom(int from) const;
    std::vector<Move> allMoves(int side) const;
    void recordHumanSeen(const Cell& c);

    double combatValue(int ownType, int enemyType) const;
    double attackExpectation(int ownType, int targetCell) const;
    double moveHeuristic(int from, int to, int ownType);
    bool setupSwapAllowed(int cell, int newType) const;
    bool setupPositionValid() const;
    static std::wstring coordName(int idx);
    static const wchar_t* setupInstruction();
};
