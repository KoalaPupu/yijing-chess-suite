#pragma once

#include "game.h"
#include <array>
#include <unordered_set>
#include <string>
#include <random>

// Standard 19x19 Go, Chinese area scoring, positional superko, komi 7.5 for White (AI).
class GoEngine : public GameEngine {
public:
    static constexpr int N = 19;
    static constexpr int CELLS = N * N;
    static constexpr int BLACK = 1;
    static constexpr int WHITE = 2;

    GoEngine();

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
    bool isPassAvailable() const override { return !over_ && humanTurn(); }

    double komi() const { return komi_; }
    int blackCaptures() const { return captures_[BLACK]; }
    int whiteCaptures() const { return captures_[WHITE]; }
    std::pair<double, double> areaScore() const; // black points, white points incl. komi
    // Every empty point where Black (the human) may legally place a stone right now.
    std::vector<int> placements() const;

private:
    using Board = std::array<int8_t, CELLS>;
    struct Snap {
        Board board;
        int turn;
        int captures[3];
        bool prevPass;
        std::unordered_set<std::string> seen;
    };

    Board board_{};
    int turn_ = BLACK;
    int captures_[3] = {0, 0, 0};
    bool prevPass_ = false;
    double komi_ = 7.5;
    std::unordered_set<std::string> seen_;
    std::vector<Snap> snaps_;
    std::mt19937 rng_;

    static bool inside(int r, int c);
    static int other(int color) { return color == BLACK ? WHITE : BLACK; }
    static std::string keyOf(const Board& b);
    static void collectGroup(const Board& b, int idx, std::vector<int>& stones, std::vector<int>* liberties = nullptr);
    static bool applyOnBoard(const Board& before, int color, int idx, Board& after, int& captured);
    static int groupLibertyCount(const Board& b, int idx);
    static int atariStoneCount(const Board& b, int color);
    static bool isTrueEye(const Board& b, int idx, int color);
    static void areaOn(const Board& b, double komi, double& black, double& white);
    static std::wstring coordName(int idx);

    bool legalOn(const Board& before, int color, int idx, Board& after, int& captured) const;
    bool commit(bool human, Move m);
    void endByPasses();
    bool nearExistingStone(int idx) const;

    friend struct GoEngineTestAccess;
};
