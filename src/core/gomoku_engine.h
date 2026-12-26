#pragma once

#include "game.h"
#include <array>
#include <random>
#include <vector>

// Freestyle Gomoku (five or more in a row wins) on a 15x15 board.
// Human = Black and moves first; AI = White.
class GomokuEngine : public GameEngine {
public:
    static constexpr int N = 15;
    static constexpr int CELLS = N * N;
    static constexpr int BLACK = 1;
    static constexpr int WHITE = 2;

    GomokuEngine();

    void newGame() override;
    bool humanTurn() const override { return turn_ == BLACK; }
    std::vector<int> targets(int from) const override;
    bool canSelect(int cell) const override;
    bool playHuman(Move m) override;
    Move chooseAI() override;
    bool playAI(Move m) override;
    bool undo() override;
    bool canUndo() const override { return !over_ && !history_.empty(); }
    std::wstring statusLine() const override;
    std::wstring humanLabel() const override { return L"你 · 黑棋"; }
    std::wstring aiLabel() const override { return L"电脑 · 白棋"; }
    std::vector<std::wstring> infoLines() const override;
    int rows() const override { return N; }
    int cols() const override { return N; }
    int pieceAt(int cell) const override;

    // All empty points; used by the board UI for direct placement / hover previews.
    std::vector<int> placements() const;
    const std::vector<int>& winningLine() const { return winningLine_; }

private:
    using Board = std::array<int8_t, CELLS>;

    struct Snap {
        Board board;
        int turn;
        std::vector<int> winningLine;
    };

    Board board_{};
    int turn_ = BLACK;
    std::vector<int> winningLine_;
    std::vector<Snap> snaps_;
    std::mt19937 rng_;

    static bool inside(int r, int c);
    static std::wstring coordName(int idx);
    static std::vector<int> findWinningLine(const Board& b, int idx, int color);
    static std::vector<int> neighbours(const Board& b);
    double evaluatePoint(const Board& b, int idx, int color) const;
    bool commit(bool human, int idx);

    friend struct GomokuTestAccess;
};
