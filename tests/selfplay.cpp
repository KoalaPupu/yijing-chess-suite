// Development stress tool: plays random-human vs AI games and reports failures.
#include <windows.h>
#include <cstdio>
#include <vector>
#include <random>
#include <string>
#include <chrono>

#include "../src/core/game.h"
#include "../src/core/go_engine.h"
#include "../src/core/gomoku_engine.h"
#include "../src/core/xiangqi_engine.h"
#include "../src/core/chess_engine.h"
#include "../src/core/junqi_engine.h"

static const char* asciiName(GameType t) {
    switch (t) {
    case GameType::Go: return "Go";
    case GameType::Gomoku: return "Gomoku";
    case GameType::Xiangqi: return "Xiangqi";
    case GameType::Chess: return "Chess";
    case GameType::Junqi: return "Junqi";
    }
    return "?";
}

static const char* asciiResult(GameResult r) {
    switch (r) {
    case GameResult::Ongoing: return "ongoing";
    case GameResult::HumanWin: return "human_win";
    case GameResult::AIWin: return "ai_win";
    case GameResult::Draw: return "draw";
    }
    return "?";
}

static bool randomHumanMove(GameEngine& e, std::mt19937& rng, bool allowPass) {
    if (e.humanTurn()) {
        if (e.type() == GameType::Go) {
            auto* go = static_cast<GoEngine*>(&e);
            auto places = go->placements();
            if (places.empty() || (allowPass && (rng() % 40) == 0)) {
                Move m; m.pass = true; return e.playHuman(m);
            }
            int p = places[rng() % places.size()];
            return e.playHuman(Move{p, p, 0, false});
        }
        if (e.type() == GameType::Gomoku) {
            auto* gm = static_cast<GomokuEngine*>(&e);
            auto places = gm->placements();
            if (places.empty()) return false;
            int p = places[rng() % places.size()];
            return e.playHuman(Move{p, p, 0, false});
        }
        std::vector<Move> moves;
        for (int i = 0; i < e.rows() * e.cols(); ++i) {
            if (!e.canSelect(i)) continue;
            for (int t : e.targets(i)) moves.push_back(Move{i, t, 0, false});
        }
        if (moves.empty()) return false;
        Move m = moves[rng() % moves.size()];
        if (e.type() == GameType::Chess && e.needsPromotion(m.from, m.to)) m.promo = 5;
        return e.playHuman(m);
    }
    Move m = e.chooseAI();
    return e.playAI(m);
}

static int stress(GameType type, int games, int maxPlies, std::mt19937& rng) {
    int failures = 0, finished = 0, humanWin = 0, aiWin = 0, draws = 0;
    for (int g = 0; g < games; ++g) {
        auto e = createEngine(type);
        if (type == GameType::Go || type == GameType::Gomoku || type == GameType::Junqi) {
            e->setDifficulty(static_cast<AiDifficulty>(g % 3));
        }
        e->newGame();
        if (e->inSetup()) {
            if (!e->setupStart()) {
                std::printf("  %s game %d: setupStart failed\n", asciiName(type), g);
                ++failures;
                continue;
            }
        }
        int ply = 0;
        for (; ply < maxPlies && !e->isOver(); ++ply) {
            if (!randomHumanMove(*e, rng, true)) {
                std::printf("  %s game %d: illegal move returned at ply %d (turn human=%d)\n", asciiName(type), g, ply, (int)e->humanTurn());
                ++failures;
                break;
            }
        }
        if (e->isOver()) {
            ++finished;
            if (e->result() == GameResult::HumanWin) ++humanWin;
            else if (e->result() == GameResult::AIWin) ++aiWin;
            else ++draws;
        }
        std::printf("  %s game %d: plies=%d over=%d result=%s\n", asciiName(type), g, ply, (int)e->isOver(),
                    e->isOver() ? asciiResult(e->result()) : "ongoing");
    }
    std::printf("SUMMARY %s: games=%d finished=%d humanWin=%d aiWin=%d draws=%d failures=%d\n", asciiName(type), games, finished, humanWin, aiWin, draws, failures);
    return failures;
}

int main(int argc, char** argv) {
    std::mt19937 rng(1234567);
    int failures = 0;
    auto t0 = std::chrono::steady_clock::now();
    failures += stress(GameType::Go, 12, 240, rng);
    failures += stress(GameType::Gomoku, 24, 140, rng);
    failures += stress(GameType::Junqi, 30, 700, rng);
    failures += stress(GameType::Xiangqi, 2, 60, rng);
    failures += stress(GameType::Chess, 2, 60, rng);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    std::printf("STRESS %s (%lld ms)\n", failures == 0 ? "PASS" : "FAIL", (long long)ms);
    return failures == 0 ? 0 : 1;
}
