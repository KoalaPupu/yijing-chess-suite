#pragma once

#include "game.h"
#include <array>
#include <string>
#include <vector>
#include <chrono>
#include <random>

// International chess. Human = White (bottom), AI = Black (top).
// Board index 0 = a8 (top-left), 63 = h1 (bottom-right); row 0 is Black's back rank.
class ChessEngine : public GameEngine {
public:
    static constexpr int CELLS = 64;

    ChessEngine();

    void newGame() override;
    bool humanTurn() const override { return turn_ == 0; }
    std::vector<int> targets(int from) const override;
    bool canSelect(int cell) const override;
    bool needsPromotion(int from, int to) const override;
    bool playHuman(Move m) override;
    Move chooseAI() override;
    bool playAI(Move m) override;
    bool undo() override;
    bool canUndo() const override { return !over_ && !history_.empty(); }
    std::wstring statusLine() const override;
    std::wstring humanLabel() const override { return L"你 · 白棋"; }
    std::wstring aiLabel() const override { return L"电脑 · 黑棋"; }
    std::vector<std::wstring> infoLines() const override;
    int rows() const override { return 8; }
    int cols() const override { return 8; }
    int pieceAt(int cell) const override;
    int checkedKingCell() const override;

    int sideToMove() const { return turn_; }
    bool inCheck(int side) const { return inCheckBoard(board_, side); }
    int humanCaptures() const { return capturesByHuman_; }
    int aiCaptures() const { return capturesByAI_; }
    static int pieceType(int piece) { return piece < 0 ? -piece : piece; }
    static int pieceSide(int piece) { return piece > 0 ? 0 : (piece < 0 ? 1 : -1); }

private:
    using Board = std::array<int8_t, CELLS>;

    struct Undo {
        int8_t moved = 0;
        int8_t captured = 0;
        int capturedSq = -1;
        int castling = 0;
        int ep = -1;
        int half = 0;
        int full = 1;
    };
    struct Snap {
        Board board;
        int turn;
        int castling;
        int ep;
        int half;
        int full;
        int captures[2];
        std::vector<std::string> keys;
    };

    Board board_{};
    int turn_ = 0;
    int castling_ = 15; // 1 WK, 2 WQ, 4 BK, 8 BQ
    int ep_ = -1;
    int halfmove_ = 0;
    int fullmove_ = 1;
    int capturesByHuman_ = 0;
    int capturesByAI_ = 0;
    std::vector<std::string> keys_;
    std::vector<Snap> snaps_;

    // AI search state.
    std::chrono::steady_clock::time_point searchDeadline_;
    bool searchStop_ = false;
    uint64_t searchNodes_ = 0;
    std::mt19937 rng_;
    int sCastling_ = 15;
    int sEp_ = -1;
    int sHalf_ = 0;
    int sFull_ = 1;

    static std::string keyOf(const Board& b, int turn, int castling, int ep);
    static int kingCell(const Board& b, int side);
    static bool attacked(const Board& b, int sq, int bySide);
    static bool inCheckBoard(const Board& b, int side);
    static void generatePseudo(const Board& b, int side, int castling, int ep, std::vector<Move>& out);
    static void generateLegal(const Board& b, int side, int castling, int ep, std::vector<Move>& out);
    static void makeMove(Board& b, int side, Move m, int& castling, int& ep, int& half, int& full, Undo& u);
    static void unmakeMove(Board& b, int side, Move m, int& castling, int& ep, int& half, int& full, const Undo& u);
    static bool insufficientMaterial(const Board& b);
    static std::wstring squareName(int idx);
    static wchar_t fileChar(int col);

    bool applyReal(bool human, Move m);
    std::wstring sanBase(bool human, Move m) const;
    Move findSearchMove();
    void orderMoves(const Board& b, std::vector<Move>& moves) const;
    int evaluateWhite(const Board& b) const;
    int evalForTurn(const Board& b, int side) const;
    int negamax(Board& b, int side, int depth, int alpha, int beta, int ply);
    int quiesce(Board& b, int side, int alpha, int beta, int ply, int qdepth);

    friend struct ChessTestAccess;
};
