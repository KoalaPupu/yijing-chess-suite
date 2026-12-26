#pragma once

#include "game.h"
#include <array>
#include <string>
#include <vector>
#include <chrono>
#include <random>

// Chinese Chess (Xiangqi), 9 files x 10 ranks. Human = Red (bottom), AI = Black (top).
class XiangqiEngine : public GameEngine {
public:
    static constexpr int ROWS = 10;
    static constexpr int COLS = 9;
    static constexpr int CELLS = ROWS * COLS;

    XiangqiEngine();

    void newGame() override;
    bool humanTurn() const override { return turn_ == 0; }
    std::vector<int> targets(int from) const override;
    bool canSelect(int cell) const override;
    bool playHuman(Move m) override;
    Move chooseAI() override;
    bool playAI(Move m) override;
    bool undo() override;
    bool canUndo() const override { return !over_ && !history_.empty(); }
    std::wstring statusLine() const override;
    std::wstring humanLabel() const override { return L"你 · 红棋"; }
    std::wstring aiLabel() const override { return L"电脑 · 黑棋"; }
    std::vector<std::wstring> infoLines() const override;
    int rows() const override { return ROWS; }
    int cols() const override { return COLS; }
    int pieceAt(int cell) const override;
    int checkedKingCell() const override;

    int sideToMove() const { return turn_; }
    bool inCheck(int side) const;
    int pieceAtCode(int cell) const { return pieceAt(cell); }
    int humanCaptures() const { return capturesByHuman_; }
    int aiCaptures() const { return capturesByAI_; }

    // Piece encoding: 0 empty; red = 1..7, black = 8..14; type = (piece-1)%7.
    // Type order: 0 general, 1 advisor, 2 elephant, 3 horse, 4 rook, 5 cannon, 6 pawn.
    static int colorOf(int piece) { return piece >= 1 && piece <= 7 ? 0 : (piece >= 8 && piece <= 14 ? 1 : -1); }
    static int typeOf(int piece) { return piece <= 0 ? -1 : (piece - 1) % 7; }
    static int makePiece(int side, int type) { return side == 0 ? 1 + type : 8 + type; }

private:
    using Board = std::array<int8_t, CELLS>;
    struct Snap {
        Board board;
        int turn;
        int noCapturePlies;
        int captures[2];
        std::vector<std::string> keys;
    };

    Board board_{};
    int turn_ = 0; // 0 red, 1 black
    int noCapturePlies_ = 0;
    int capturesByHuman_ = 0;
    int capturesByAI_ = 0;
    std::vector<std::string> keys_;
    std::vector<Snap> snaps_;

    // Search state (only used inside chooseAI on a local copy of the board).
    std::chrono::steady_clock::time_point searchDeadline_;
    bool searchStop_ = false;
    uint64_t searchNodes_ = 0;
    std::mt19937 rng_;

    static std::string keyOf(const Board& b, int side);
    static void generatePseudo(const Board& b, int side, std::vector<Move>& out);
    static bool attacked(const Board& b, int sq, int bySide);
    static bool inCheckBoard(const Board& b, int side);
    static int generalCell(const Board& b, int side);
    static void generateLegal(const Board& b, int side, std::vector<Move>& out);
    static void makeRaw(Board& b, Move m, int& captured);
    static void unmakeRaw(Board& b, Move m, int captured);
    static std::wstring squareName(int idx);
    static std::wstring pieceName(int piece);

    bool applyReal(bool human, Move m);
    Move findSearchMove();
    void orderMoves(const Board& b, std::vector<Move>& moves) const;
    int evaluateRed(const Board& b) const;
    int evalForTurn(const Board& b, int side) const;
    int negamax(Board& b, int side, int depth, int alpha, int beta, int ply);
    int quiesce(Board& b, int side, int alpha, int beta, int ply, int qdepth);

    friend struct XiangqiTestAccess;
};
