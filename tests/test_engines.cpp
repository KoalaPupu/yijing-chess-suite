#include <windows.h>
#include <cstdio>
#include <string>
#include <vector>
#include <algorithm>
#include <random>
#include <cctype>
#include <cstdlib>

#include "../src/core/game.h"
#include "../src/core/go_engine.h"
#include "../src/core/gomoku_engine.h"
#include "../src/core/xiangqi_engine.h"
#include "../src/core/chess_engine.h"
#include "../src/core/junqi_engine.h"
#include "../src/core/database.h"
#include <sqlite3.h>

static int g_fail = 0;
static int g_pass = 0;

#define CHECK(cond, msg) do { if (cond) { ++g_pass; } else { ++g_fail; std::printf("FAIL: %s  [%s:%d]\n", msg, __FILE__, __LINE__); } } while (0)

static bool contains(const std::vector<int>& v, int x) { return std::find(v.begin(), v.end(), x) != v.end(); }

struct GoEngineTestAccess {
    static GoEngine::Board boardFromRows(const std::vector<std::string>& rows) {
        GoEngine::Board b{};
        for (int r = 0; r < GoEngine::N; ++r)
            for (int c = 0; c < GoEngine::N; ++c) {
                char ch = rows[(size_t)r][(size_t)c];
                b[(size_t)(r * GoEngine::N + c)] = (int8_t)(ch == 'B' ? 1 : (ch == 'W' ? 2 : 0));
            }
        return b;
    }
    static std::vector<std::string> emptyRows() { return std::vector<std::string>(GoEngine::N, std::string(GoEngine::N, '.')); }
    static void setup(GoEngine& g, const GoEngine::Board& b, int turn) {
        g.board_ = b;
        g.turn_ = turn;
        g.captures_[0] = g.captures_[1] = g.captures_[2] = 0;
        g.prevPass_ = false;
        g.over_ = false;
        g.result_ = GameResult::Ongoing;
        g.reason_.clear();
        g.history_.clear();
        g.snaps_.clear();
        g.seen_.clear();
        g.seen_.insert(GoEngine::keyOf(b));
    }
    static void addSeen(GoEngine& g, const GoEngine::Board& b) { g.seen_.insert(GoEngine::keyOf(b)); }
};

struct GomokuTestAccess {
    static GomokuEngine::Board boardFromRows(const std::vector<std::string>& rows) {
        GomokuEngine::Board b{};
        for (int r = 0; r < GomokuEngine::N; ++r)
            for (int c = 0; c < GomokuEngine::N; ++c) {
                char ch = rows[(size_t)r][(size_t)c];
                b[(size_t)(r * GomokuEngine::N + c)] = (int8_t)(ch == 'B' ? 1 : (ch == 'W' ? 2 : 0));
            }
        return b;
    }
    static GomokuEngine::Board emptyBoard() {
        GomokuEngine::Board b{};
        b.fill(0);
        return b;
    }
    static void setup(GomokuEngine& g, const GomokuEngine::Board& b, int turn) {
        g.board_ = b;
        g.turn_ = turn;
        g.winningLine_.clear();
        g.over_ = false;
        g.result_ = GameResult::Ongoing;
        g.reason_.clear();
        g.history_.clear();
        g.snaps_.clear();
    }
};

struct ChessTestAccess {
    static void load(ChessEngine& e, const std::string& fen) {
        std::vector<std::string> tok;
        std::string cur;
        for (char ch : fen) {
            if (ch == ' ') { tok.push_back(cur); cur.clear(); } else cur.push_back(ch);
        }
        tok.push_back(cur);
        ChessEngine::Board b{};
        int r = 0, c = 0;
        for (char ch : tok[0]) {
            if (ch == '/') { ++r; c = 0; }
            else if (ch >= '1' && ch <= '8') { c += ch - '0'; }
            else {
                char up = (char)std::toupper((unsigned char)ch);
                int t = 0;
                switch (up) {
                case 'P': t = 1; break;
                case 'N': t = 2; break;
                case 'B': t = 3; break;
                case 'R': t = 4; break;
                case 'Q': t = 5; break;
                case 'K': t = 6; break;
                default: break;
                }
                b[(size_t)(r * 8 + c)] = (int8_t)(std::isupper((unsigned char)ch) ? t : -t);
                ++c;
            }
        }
        int cast = 0;
        for (char ch : tok[2]) {
            if (ch == 'K') cast |= 1;
            else if (ch == 'Q') cast |= 2;
            else if (ch == 'k') cast |= 4;
            else if (ch == 'q') cast |= 8;
        }
        int ep = -1;
        if (tok[3] != "-" && tok[3].size() >= 2) {
            int col = tok[3][0] - 'a';
            int rank = tok[3][1] - '0';
            ep = (8 - rank) * 8 + col;
        }
        e.board_ = b;
        e.turn_ = tok[1] == "w" ? 0 : 1;
        e.castling_ = cast;
        e.ep_ = ep;
        e.halfmove_ = atoi(tok[4].c_str());
        e.fullmove_ = atoi(tok[5].c_str());
        e.capturesByHuman_ = e.capturesByAI_ = 0;
        e.over_ = false;
        e.result_ = GameResult::Ongoing;
        e.reason_.clear();
        e.history_.clear();
        e.snaps_.clear();
        e.keys_.clear();
        e.keys_.push_back(ChessEngine::keyOf(e.board_, e.turn_, e.castling_, e.ep_));
    }
};

struct XiangqiTestAccess {
    static void load(XiangqiEngine& x, const std::vector<std::string>& rows) {
        x.board_.fill(0);
        for (int r = 0; r < 10; ++r) {
            for (int c = 0; c < 9; ++c) {
                char ch = rows[(size_t)r][(size_t)c];
                if (ch == '.') continue;
                int type = -1;
                bool red = std::isupper((unsigned char)ch) != 0;
                switch (std::toupper((unsigned char)ch)) {
                case 'K': type = 0; break;
                case 'A': type = 1; break;
                case 'B': type = 2; break;
                case 'N': type = 3; break;
                case 'R': type = 4; break;
                case 'C': type = 5; break;
                case 'P': type = 6; break;
                default: break;
                }
                if (type >= 0) x.board_[(size_t)(r * 9 + c)] = (int8_t)XiangqiEngine::makePiece(red ? 0 : 1, type);
            }
        }
        x.turn_ = 0;
        x.noCapturePlies_ = 0;
        x.capturesByHuman_ = x.capturesByAI_ = 0;
        x.keys_.clear();
        x.keys_.push_back(XiangqiEngine::keyOf(x.board_, 0));
        x.snaps_.clear();
        x.history_.clear();
        x.over_ = false;
        x.result_ = GameResult::Ongoing;
        x.reason_.clear();
    }
};

static Move mk(int from, int to, int promo = 0) {
    Move m; m.from = from; m.to = to; m.promo = promo; return m;
}

static const char* asciiGameName(GameType t) {
    switch (t) {
    case GameType::Go: return "go";
    case GameType::Gomoku: return "gomoku";
    case GameType::Xiangqi: return "xiangqi";
    case GameType::Chess: return "chess";
    case GameType::Junqi: return "junqi";
    }
    return "game";
}

static std::vector<ArchiveMove> archiveMovesOf(const GameEngine& e) {
    std::vector<ArchiveMove> out;
    for (const HistoryEntry& h : e.history()) out.push_back(ArchiveMove{h.human, h.move});
    return out;
}

static std::vector<int> boardOf(const GameEngine& e) {
    std::vector<int> out((size_t)(e.rows() * e.cols()));
    for (int i = 0; i < e.rows() * e.cols(); ++i) out[(size_t)i] = e.pieceAt(i);
    return out;
}

static std::vector<std::wstring> junqiCellsOf(const JunqiEngine& j) {
    std::vector<std::wstring> out;
    out.reserve(JunqiEngine::CELLS);
    for (int i = 0; i < JunqiEngine::CELLS; ++i) {
        auto c = j.cellAt(i);
        out.push_back(std::to_wstring((int)c.owner) + L"/" + std::to_wstring((int)c.type) + L"/" + (c.revealed ? L"1" : L"0"));
    }
    return out;
}

static bool simpleHumanMove(GameEngine& e, GameType type, Move& out) {
    if (type == GameType::Go) {
        auto* go = static_cast<GoEngine*>(&e);
        auto p = go->placements();
        if (p.empty()) return false;
        const int center = 9 * 19 + 9;
        int cell = (std::find(p.begin(), p.end(), center) != p.end()) ? center : p.front();
        out = Move{cell, cell, 0, false};
        return true;
    }
    if (type == GameType::Gomoku) {
        auto* gm = static_cast<GomokuEngine*>(&e);
        auto p = gm->placements();
        if (p.empty()) return false;
        const int center = 7 * 15 + 7;
        int cell = (std::find(p.begin(), p.end(), center) != p.end()) ? center : p.front();
        out = Move{cell, cell, 0, false};
        return true;
    }
    for (int i = 0; i < e.rows() * e.cols(); ++i) {
        if (!e.canSelect(i)) continue;
        auto t = e.targets(i);
        if (!t.empty()) {
            out = Move{i, t.front(), 0, false};
            return true;
        }
    }
    return false;
}

static void testArchiveReplay() {
    const auto& order = gameTypeOrder();
    for (GameType type : order) {
        auto e = createEngine(type);
        CHECK(e != nullptr, "Archive test engine exists");
        if (!e) continue;
        e->setDifficulty(AiDifficulty::Easy);
        e->newGame();
        std::wstring initialState;
        if (e->inSetup()) {
            CHECK(e->setupStart(), "Archive test Junqi setup starts");
            initialState = e->archiveInitialState();
        } else {
            initialState = e->archiveInitialState();
        }
        if (type == GameType::Junqi) {
            CHECK(initialState.rfind(L"JQ1:", 0) == 0 && initialState.size() > 100, "Junqi initial setup is serialized");
        }

        struct Snap {
            std::vector<int> pieces;
            std::vector<std::wstring> cells;
            bool over = false;
            bool humanTurn = false;
            GameResult result = GameResult::Ongoing;
        };
        auto snapshot = [&](const GameEngine& eng) {
            Snap s;
            s.pieces = boardOf(eng);
            if (type == GameType::Junqi) s.cells = junqiCellsOf(static_cast<const JunqiEngine&>(eng));
            s.over = eng.isOver();
            s.humanTurn = eng.humanTurn();
            s.result = eng.result();
            return s;
        };
        std::vector<Snap> snaps;
        snaps.push_back(snapshot(*e));
        for (int round = 0; round < 3 && !e->isOver(); ++round) {
            if (!e->humanTurn()) break;
            Move hm;
            if (!simpleHumanMove(*e, type, hm)) break;
            CHECK(e->playHuman(hm), "Archive test human move accepted");
            snaps.push_back(snapshot(*e));
            if (e->isOver()) break;
            Move ai = e->chooseAI();
            if (ai.from < 0 && !ai.pass) break;
            CHECK(e->playAI(ai), "Archive test AI move accepted");
            snaps.push_back(snapshot(*e));
        }

        std::vector<ArchiveMove> moves = archiveMovesOf(*e);
        CHECK(!moves.empty(), "Archive test produced moves");
        CHECK(snaps.size() == moves.size() + 1, "Archive test captured every position");
        for (int k = 0; k <= (int)moves.size(); ++k) {
            std::wstring err;
            auto r = buildEngineFromArchive(type, AiDifficulty::Easy, initialState, moves, k, &err);
            char msg[200];
            std::snprintf(msg, sizeof(msg), "%s: reconstruct ply %d", asciiGameName(type), k);
            CHECK(r != nullptr && err.empty(), msg);
            if (!r) continue;
            bool same = r->history().size() == (size_t)k &&
                        r->humanTurn() == snaps[(size_t)k].humanTurn &&
                        r->isOver() == snaps[(size_t)k].over &&
                        boardOf(*r) == snaps[(size_t)k].pieces;
            if (type == GameType::Junqi) same = same && junqiCellsOf(static_cast<const JunqiEngine&>(*r)) == snaps[(size_t)k].cells;
            if (snaps[(size_t)k].over) same = same && r->result() == snaps[(size_t)k].result;
            std::snprintf(msg, sizeof(msg), "%s: position and state at ply %d", asciiGameName(type), k);
            CHECK(same, msg);
        }

        std::wstring err;
        auto bad = buildEngineFromArchive(type, AiDifficulty::Easy, initialState, moves, (int)moves.size() + 1, &err);
        CHECK(!bad && !err.empty(), "Archive reconstruction rejects an out-of-range ply");
        auto bad2 = buildEngineFromArchive(type, AiDifficulty::Easy, moves.empty() ? L"not-an-initial-state" : L"not-an-initial-state", moves, 0, &err);
        CHECK(!bad2, "Archive reconstruction rejects an invalid initial state code");
    }

    // Go pass moves are archived as pass flags and must be replayable.
    GoEngine passGame;
    Move pass;
    pass.pass = true;
    CHECK(passGame.playHuman(pass), "Go archive setup human pass");
    CHECK(passGame.playAI(pass), "Go archive setup AI pass");
    std::vector<ArchiveMove> passes = archiveMovesOf(passGame);
    std::wstring err;
    auto restored = buildEngineFromArchive(GameType::Go, AiDifficulty::Easy, L"", passes, 2, &err);
    CHECK(restored && restored->isOver() && restored->result() == passGame.result() && restored->reason() == passGame.reason(),
          "Go archive replays both passes and the scored result");

    // Junqi with a missing initial setup must be rejected instead of silently using a new random layout.
    std::vector<ArchiveMove> none;
    auto missing = buildEngineFromArchive(GameType::Junqi, AiDifficulty::Easy, L"", none, 0, &err);
    CHECK(!missing, "Junqi archive without its initial setup is rejected");
}

static void testGo() {
    GoEngine g;
    CHECK(g.rows() == 19 && g.cols() == 19, "Go board is 19x19 (international standard)");
    CHECK(g.history().empty() && g.humanTurn(), "Go starts with human to move");
    CHECK(g.placements().size() == 361, "Go placement list on an empty 19x19 board has every point");
    const int center = 9 * 19 + 9;
    CHECK(!g.canSelect(center), "Go cannot select an empty point");
    CHECK(g.playHuman(mk(center, center)), "Go human plays centre");
    CHECK(!contains(g.placements(), center), "Go placement list no longer offers an occupied point");
    CHECK(!g.playHuman(mk(center + 1, center + 1)), "Go rejects a second human move in a row");
    CHECK(g.history().size() == 1, "Go history after human move");
    CHECK(!g.humanTurn(), "Go AI turn after human move");
    Move reply = g.chooseAI();
    CHECK(reply.from >= 0, "Go AI returns a move on 19x19");
    CHECK(g.playAI(reply), "Go AI move accepted");
    CHECK(g.history().size() == 2, "Go history after AI move");
    CHECK(g.humanTurn(), "Go human turn after AI reply");
    CHECK(g.undo(), "Go undo works");
    CHECK(g.history().empty() && g.humanTurn(), "Go undo removes both plies");

    // Passing twice ends the game and scores the board.
    GoEngine p;
    Move pass; pass.pass = true;
    CHECK(p.playHuman(pass), "Go human can pass");
    Move ai = p.chooseAI();
    CHECK(ai.pass, "Go AI passes when human passed and AI is ahead");
    CHECK(p.playAI(ai), "Go AI pass accepted");
    CHECK(p.isOver(), "Go ends after two passes");
    CHECK(p.result() == GameResult::AIWin, "Go empty board + komi = White (AI) win");
    CHECK(!p.reason().empty(), "Go pass ending has a score reason");

    // AI self-play on the full 19x19 board.
    GoEngine s;
    std::mt19937 rng(7);
    for (int ply = 0; ply < 24 && !s.isOver(); ++ply) {
        if (s.humanTurn()) {
            auto places = s.placements();
            if (places.empty() || (rng() % 30) == 0) {
                Move ps; ps.pass = true;
                CHECK(s.playHuman(ps), "Go random self-play human pass");
            } else {
                int cell = places[rng() % places.size()];
                CHECK(s.playHuman(mk(cell, cell)), "Go random self-play human move");
            }
        } else {
            Move m = s.chooseAI();
            CHECK(s.playAI(m), "Go self-play AI move on 19x19");
        }
    }
}

static void testGoRules() {
    auto empty = GoEngineTestAccess::emptyRows();
    auto b = GoEngineTestAccess::boardFromRows(empty);
    const int r0 = 9, c0 = 9;
    b[(size_t)((r0 - 1) * 19 + c0)] = GoEngine::BLACK;
    b[(size_t)(r0 * 19 + c0)] = GoEngine::WHITE;
    b[(size_t)(r0 * 19 + c0 + 1)] = GoEngine::BLACK;
    b[(size_t)((r0 + 1) * 19 + c0)] = GoEngine::BLACK;
    const int capturePoint = r0 * 19 + c0 - 1;
    const int whitePoint = r0 * 19 + c0;
    GoEngine g;
    GoEngineTestAccess::setup(g, b, GoEngine::BLACK);
    CHECK(g.playHuman(mk(capturePoint, capturePoint)), "Go capture move accepted on 19x19");
    CHECK(g.pieceAt(capturePoint) == GoEngine::BLACK && g.pieceAt(whitePoint) == 0 && g.blackCaptures() == 1,
          "Go capture removes the surrounded white stone on 19x19");
    GoEngine k;
    GoEngineTestAccess::setup(k, b, GoEngine::BLACK);
    auto after = b;
    after[(size_t)capturePoint] = GoEngine::BLACK;
    after[(size_t)whitePoint] = 0;
    GoEngineTestAccess::addSeen(k, after);
    CHECK(!k.playHuman(mk(capturePoint, capturePoint)), "Go superko forbids recreating a previous position");
    auto suicideRows = GoEngineTestAccess::emptyRows();
    suicideRows[0][1] = 'W';
    suicideRows[1][0] = 'W';
    auto suicide = GoEngineTestAccess::boardFromRows(suicideRows);
    GoEngine s;
    GoEngineTestAccess::setup(s, suicide, GoEngine::BLACK);
    CHECK(!s.playHuman(mk(0, 0)), "Go rejects a suicidal placement");
    CHECK(s.playHuman(Move{-1, -1, 0, true}), "Go still allows passing when a suicide point is the only nearby idea");
}

static void testGomoku() {
    GomokuEngine g;
    CHECK(g.rows() == 15 && g.cols() == 15, "Gomoku board is 15x15");
    CHECK(g.history().empty() && g.humanTurn(), "Gomoku starts with human (Black) to move");
    CHECK(g.placements().size() == 225, "Gomoku placement list on an empty board has every point");
    const int center = 7 * 15 + 7;
    CHECK(!g.canSelect(center), "Gomoku does not use piece selection");
    CHECK(g.targets(center).empty(), "Gomoku target list is empty (direct placement)");
    CHECK(g.playHuman(mk(center, center)), "Gomoku human plays centre");
    CHECK(!contains(g.placements(), center), "Gomoku placement list drops occupied points");
    CHECK(!g.playHuman(mk(center + 1, center + 1)), "Gomoku rejects a second human move in a row");
    Move ai = g.chooseAI();
    CHECK(ai.from >= 0 && ai.to >= 0, "Gomoku AI returns a move");
    CHECK(g.playAI(ai), "Gomoku AI move accepted");
    CHECK(g.history().size() == 2, "Gomoku history after two plies");
    CHECK(g.humanTurn(), "Gomoku human turn after AI reply");
    CHECK(g.undo(), "Gomoku undo works");
    CHECK(g.history().empty() && g.humanTurn(), "Gomoku undo removes both plies");
}

static void testGomokuRules() {
    auto empty = GomokuTestAccess::emptyBoard();
    GomokuEngine g;

    auto b = empty;
    for (int c = 3; c <= 6; ++c) b[(size_t)(7 * 15 + c)] = GomokuEngine::BLACK;
    GomokuTestAccess::setup(g, b, GomokuEngine::BLACK);
    CHECK(g.playHuman(mk(7 * 15 + 7, 7 * 15 + 7)), "Gomoku horizontal fifth stone accepted");
    CHECK(g.isOver() && g.result() == GameResult::HumanWin && g.reason() == L"五子连珠", "Gomoku horizontal five wins");
    CHECK(g.winningLine().size() >= 5, "Gomoku winning line is exposed for highlighting");
    CHECK(g.history().back().notation == L"H8", "Gomoku coordinate notation");

    b = empty;
    for (int r = 0; r <= 3; ++r) b[(size_t)(r * 15)] = GomokuEngine::WHITE;
    GomokuTestAccess::setup(g, b, GomokuEngine::WHITE);
    CHECK(g.playAI(mk(4 * 15, 4 * 15)), "Gomoku vertical AI fifth stone accepted");
    CHECK(g.isOver() && g.result() == GameResult::AIWin, "Gomoku vertical five wins for AI");

    b = empty;
    for (int k = 0; k <= 3; ++k) b[(size_t)((4 + k) * 15 + (4 + k))] = GomokuEngine::BLACK;
    GomokuTestAccess::setup(g, b, GomokuEngine::BLACK);
    CHECK(g.playHuman(mk(8 * 15 + 8, 8 * 15 + 8)), "Gomoku diagonal fifth stone accepted");
    CHECK(g.isOver() && g.result() == GameResult::HumanWin, "Gomoku diagonal five wins");

    b = empty;
    for (int c = 3; c <= 5; ++c) b[(size_t)(7 * 15 + c)] = GomokuEngine::BLACK;
    GomokuTestAccess::setup(g, b, GomokuEngine::BLACK);
    CHECK(g.playHuman(mk(7 * 15 + 6, 7 * 15 + 6)), "Gomoku fourth stone accepted");
    CHECK(!g.isOver(), "Gomoku four in a row is not yet a win");

    b = empty;
    for (int c = 3; c <= 7; ++c) b[(size_t)(7 * 15 + c)] = GomokuEngine::BLACK;
    GomokuTestAccess::setup(g, b, GomokuEngine::BLACK);
    CHECK(g.playHuman(mk(7 * 15 + 8, 7 * 15 + 8)), "Gomoku sixth stone accepted");
    CHECK(g.isOver() && g.result() == GameResult::HumanWin && g.winningLine().size() >= 6, "Gomoku overline also wins (freestyle)");

    // A full board with no five: colour by ((row + 2*col) mod 4 < 2); runs are at most two.
    b = empty;
    for (int r = 0; r < 15; ++r)
        for (int c = 0; c < 15; ++c)
            if (!(r == 14 && c == 14)) b[(size_t)(r * 15 + c)] = ((r + 2 * c) % 4 < 2) ? GomokuEngine::BLACK : GomokuEngine::WHITE;
    GomokuTestAccess::setup(g, b, GomokuEngine::WHITE);
    CHECK(g.playAI(mk(224, 224)), "Gomoku final empty point accepted");
    CHECK(g.isOver() && g.result() == GameResult::Draw && g.reason() == L"棋盘已满，和棋", "Gomoku full-board draw is detected");

    // AI takes an immediate win.
    b = empty;
    for (int c = 3; c <= 6; ++c) b[(size_t)(5 * 15 + c)] = GomokuEngine::WHITE;
    GomokuTestAccess::setup(g, b, GomokuEngine::WHITE);
    Move win = g.chooseAI();
    CHECK(win.to == 5 * 15 + 2 || win.to == 5 * 15 +7, "Gomoku AI completes its own five when possible");

    // AI blocks the human's immediate five.
    b = empty;
    for (int c = 3; c <= 6; ++c) b[(size_t)(8 * 15 + c)] = GomokuEngine::BLACK;
    b[(size_t)(7 * 15 + 7)] = GomokuEngine::WHITE;
    GomokuTestAccess::setup(g, b, GomokuEngine::WHITE);
    Move block = g.chooseAI();
    CHECK(block.to == 8 * 15 + 2 || block.to == 8 * 15 + 7, "Gomoku AI blocks an immediate human five");
    CHECK(g.playAI(block), "Gomoku AI blocking move accepted");
}

static void testDifficulty() {
    const auto& order = gameTypeOrder();
    for (GameType gt : order) {
        for (AiDifficulty d : {AiDifficulty::Easy, AiDifficulty::Normal, AiDifficulty::Hard}) {
            auto e = createEngine(gt);
            e->setDifficulty(d);
            CHECK(e->difficulty() == d, "Engine stores the selected AI difficulty");
            e->newGame();
            if (e->inSetup()) CHECK(e->setupStart(), "Junqi setup starts before difficulty test");
            bool humanOk = false;
            if (gt == GameType::Go) {
                auto* go = static_cast<GoEngine*>(e.get());
                auto places = go->placements();
                if (!places.empty()) humanOk = e->playHuman(mk(places[0], places[0]));
            } else if (gt == GameType::Gomoku) {
                humanOk = e->playHuman(mk(7 * 15 + 7, 7 * 15 + 7));
            } else if (gt == GameType::Xiangqi) {
                humanOk = e->playHuman(mk(54, 45));
            } else if (gt == GameType::Chess) {
                humanOk = e->playHuman(mk(52, 36));
            } else if (gt == GameType::Junqi) {
                humanOk = e->playHuman(mk(30, 25));
            }
            CHECK(humanOk, "Opening move works for every difficulty");
            Move ai = e->chooseAI();
            CHECK(ai.from >= 0, "AI returns a move for every game and difficulty");
            CHECK(e->playAI(ai), "AI move is accepted for every game and difficulty");
        }
    }
}

static void testXiangqi() {
    XiangqiEngine x;
    CHECK(x.rows() == 10 && x.cols() == 9, "Xiangqi board is 9x10");
    CHECK(x.history().empty() && x.humanTurn(), "Xiangqi starts with Red");
    auto rook = x.targets(81); // red rook at a1
    CHECK(rook.size() == 2 && contains(rook, 72) && contains(rook, 63), "Xiangqi rook initial moves");
    auto horse = x.targets(82); // red horse at b1
    CHECK(horse.size() == 2 && contains(horse, 63) && contains(horse, 65), "Xiangqi horse initial moves and leg");
    auto cannon = x.targets(64); // red cannon at b3
    CHECK(cannon.size() == 12 && contains(cannon, 1), "Xiangqi cannon initial moves include screen capture");
    auto pawn = x.targets(54); // red pawn at a4
    CHECK(pawn.size() == 1 && pawn[0] == 45, "Xiangqi pawn moves forward before river");

    // Black pieces are not selectable and illegal moves are rejected.
    CHECK(!x.canSelect(0), "Xiangqi cannot select black pieces");
    CHECK(!x.playHuman(mk(0, 9)), "Xiangqi rejects moving a black piece");

    CHECK(x.playHuman(mk(64, 67)), "Xiangqi red cannon b3-e3");
    CHECK(!x.humanTurn(), "Xiangqi AI turn after red move");
    Move ai = x.chooseAI();
    CHECK(ai.from >= 0 && ai.to >= 0, "Xiangqi AI returns a move");
    CHECK(x.playAI(ai), "Xiangqi AI move accepted");
    CHECK(x.history().size() == 2, "Xiangqi history after two plies");
    CHECK(x.humanTurn(), "Xiangqi human turn after AI reply");
    CHECK(x.undo(), "Xiangqi undo returns");
    CHECK(x.history().empty() && x.humanTurn(), "Xiangqi undo removes both plies");

    // AI self-play smoke test, with an arbitrary legal human move each turn.
    XiangqiEngine s;
    std::mt19937 rng(11);
    for (int ply = 0; ply < 10 && !s.isOver(); ++ply) {
        if (s.humanTurn()) {
            std::vector<Move> moves;
            for (int i = 0; i < XiangqiEngine::CELLS; ++i) {
                if (!s.canSelect(i)) continue;
                for (int t : s.targets(i)) moves.push_back(mk(i, t));
            }
            if (moves.empty()) break;
            CHECK(s.playHuman(moves[rng() % moves.size()]), "Xiangqi self-play human move");
        } else {
            Move m = s.chooseAI();
            CHECK(s.playAI(m), "Xiangqi self-play AI move");
        }
    }
}

static void testXiangqiChecks() {
    XiangqiEngine x;
    XiangqiTestAccess::load(x, {
        "....k....", ".........", "....r....", ".........", ".........",
        ".........", ".........", ".........", ".........", "....K...."
    });
    CHECK(x.inCheck(0) && !x.inCheck(1), "Xiangqi rook check is detected");
    auto evasions = x.targets(85);
    CHECK(contains(evasions, 84) && contains(evasions, 86), "Xiangqi general can step sideways out of a file check");
    XiangqiTestAccess::load(x, {
        "....k....", ".........", ".........", "....c....", ".........",
        ".........", "....P....", ".........", ".........", "....K...."
    });
    CHECK(x.inCheck(0) && !x.inCheck(1), "Xiangqi cannon check with exactly one screen is detected");
    XiangqiTestAccess::load(x, {
        "...k.....", ".........", ".........", ".........", ".........",
        ".........", ".........", "...n.....", ".........", "....K...."
    });
    CHECK(x.inCheck(0), "Xiangqi horse check is detected");
    XiangqiTestAccess::load(x, {
        "...k.....", ".........", ".........", ".........", ".........",
        ".........", ".........", "...n.....", "...P.....", "....K...."
    });
    CHECK(!x.inCheck(0), "Xiangqi horse leg block stops a horse check");
    XiangqiTestAccess::load(x, {
        "....k....", ".........", ".........", ".........", ".........",
        ".........", ".........", ".........", ".........", "....K...."
    });
    CHECK(x.inCheck(0) && x.inCheck(1), "Xiangqi flying general rule makes both generals check each other");
    XiangqiTestAccess::load(x, {
        "....k....", ".........", ".........", ".........", ".........",
        ".........", ".........", ".........", "R........", "K..R.R..."
    });
    CHECK(x.playHuman(mk(72, 76)), "Xiangqi mating rook move accepted");
    CHECK(x.isOver() && x.result() == GameResult::HumanWin && x.reason() == L"将死", "Xiangqi checkmate is detected");
}

static void testChess() {
    ChessEngine c;
    CHECK(c.rows() == 8 && c.cols() == 8, "Chess board is 8x8");
    auto e2 = c.targets(52);
    CHECK(e2.size() == 2 && contains(e2, 44) && contains(e2, 36), "Chess pawn initial moves");
    auto g1 = c.targets(62);
    CHECK(g1.size() == 2 && contains(g1, 45) && contains(g1, 47), "Chess knight initial moves");
    CHECK(!c.canSelect(12), "Chess cannot select a black pawn");

    // Castling test.
    ChessEngine k;
    CHECK(k.playHuman(mk(52, 36)), "Chess 1.e4");
    CHECK(k.playAI(mk(12, 28)), "Chess 1...e5");
    CHECK(k.playHuman(mk(62, 45)), "Chess 2.Nf3");
    CHECK(k.playAI(mk(1, 18)), "Chess 2...Nc6");
    CHECK(k.playHuman(mk(61, 34)), "Chess 3.Bc4");
    CHECK(k.playAI(mk(6, 21)), "Chess 3...Nf6");
    auto e1 = k.targets(60);
    CHECK(contains(e1, 62), "Chess castling target g1 is available");
    CHECK(k.playHuman(mk(60, 62)), "Chess 4.O-O");
    CHECK(k.pieceAt(62) == 6 && k.pieceAt(61) == 4 && k.pieceAt(63) == 0, "Chess castling moves king and rook");
    CHECK(k.undo(), "Chess undo castling");
    CHECK(k.pieceAt(60) == 6 && k.pieceAt(63) == 4 && k.pieceAt(61) == 0, "Chess undo restores king and rook");

    // En passant test.
    ChessEngine ep;
    CHECK(ep.playHuman(mk(52, 36)), "Chess ep 1.e4");
    CHECK(ep.playAI(mk(8, 16)), "Chess ep 1...a6");
    CHECK(ep.playHuman(mk(36, 28)), "Chess ep 2.e5");
    CHECK(ep.playAI(mk(11, 27)), "Chess ep 2...d5");
    CHECK(contains(ep.targets(28), 19), "Chess en passant target d6 is available");
    CHECK(ep.playHuman(mk(28, 19)), "Chess 3.exd6 e.p.");
    CHECK(ep.pieceAt(19) == 1 && ep.pieceAt(27) == 0, "Chess en passant removes the passed pawn");

    // Fool's mate -> AI wins by checkmate.
    ChessEngine m;
    CHECK(m.playHuman(mk(53, 45)), "Chess mate 1.f3");
    CHECK(m.playAI(mk(12, 28)), "Chess mate 1...e5");
    CHECK(m.playHuman(mk(54, 38)), "Chess mate 2.g4");
    CHECK(m.playAI(mk(3, 39)), "Chess mate 2...Qh4#");
    CHECK(m.isOver() && m.result() == GameResult::AIWin && m.reason() == L"将死", "Chess fool's mate detected");
    CHECK(m.history().size() == 4 && m.history().back().notation == L"Qh4#", "Chess checkmate SAN");
    CHECK(m.targets(60).empty(), "Chess no selection after game over");

    // AI smoke test after a normal opening move.
    ChessEngine a;
    CHECK(a.playHuman(mk(52, 36)), "Chess AI test 1.e4");
    Move ai = a.chooseAI();
    CHECK(ai.from >= 0 && ai.to >= 0, "Chess AI returns an opening move");
    CHECK(a.playAI(ai), "Chess AI opening move accepted");
}

static void testChessRules() {
    ChessEngine e;
    ChessTestAccess::load(e, "4k3/P7/8/8/8/8/8/4K3 w - - 0 1");
    CHECK(e.needsPromotion(8, 0), "Chess detects a promotion move");
    CHECK(e.playHuman(mk(8, 0, 5)), "Chess quiet promotion to queen accepted");
    CHECK(e.pieceAt(0) == 5 && e.pieceAt(8) == 0, "Chess pawn becomes a queen on the last rank");
    CHECK(e.history().back().notation == L"a8=Q+", "Chess promotion SAN with check");

    ChessEngine n;
    ChessTestAccess::load(n, "4k3/P7/8/8/8/8/8/4K3 w - - 0 1");
    CHECK(n.playHuman(mk(8, 0, 2)), "Chess underpromotion to knight accepted");
    CHECK(n.pieceAt(0) == 2 && n.history().back().notation == L"a8=N", "Chess underpromotion to knight recorded");

    ChessEngine c;
    ChessTestAccess::load(c, "r3k3/1P6/8/8/8/8/8/4K3 w - - 0 1");
    CHECK(c.playHuman(mk(9, 0, 5)), "Chess capture-promotion accepted");
    CHECK(c.pieceAt(0) == 5 && c.pieceAt(1) == 0, "Chess capture-promotion replaces the captured rook");
    CHECK(c.history().back().notation == L"bxa8=Q+", "Chess capture-promotion SAN");

    ChessEngine s;
    ChessTestAccess::load(s, "k7/8/2K5/1Q6/8/8/8/8 w - - 0 1");
    CHECK(s.playHuman(mk(25, 17)), "Chess Qb6 move accepted");
    CHECK(s.isOver() && s.result() == GameResult::Draw && s.reason() == L"逼和（无子可动）", "Chess stalemate detected");
    CHECK(s.history().back().notation == L"Qb6", "Chess stalemate SAN has no check marker");

    ChessEngine r;
    ChessTestAccess::load(r, "4k3/8/8/8/8/8/8/4K2R w - - 0 1");
    CHECK(r.playHuman(mk(63, 55)), "Chess repetition 1.Rh2");
    CHECK(r.playAI(mk(4, 12)), "Chess repetition 1...Ke7");
    CHECK(r.playHuman(mk(55, 63)), "Chess repetition 2.Rh1");
    CHECK(r.playAI(mk(12, 4)), "Chess repetition 2...Ke8");
    CHECK(!r.isOver(), "Chess two occurrences are not yet a draw");
    CHECK(r.playHuman(mk(63, 55)), "Chess repetition 3.Rh2");
    CHECK(r.playAI(mk(4, 12)), "Chess repetition 3...Ke7");
    CHECK(r.playHuman(mk(55, 63)), "Chess repetition 4.Rh1");
    CHECK(r.playAI(mk(12, 4)), "Chess repetition 4...Ke8");
    CHECK(r.isOver() && r.result() == GameResult::Draw && r.reason() == L"三次重复局面，和棋", "Chess threefold repetition draw detected");

    ChessEngine f;
    ChessTestAccess::load(f, "4k3/8/8/8/8/8/8/4K2R w - - 99 1");
    CHECK(f.playHuman(mk(63, 55)), "Chess fifty-move test move");
    CHECK(f.isOver() && f.result() == GameResult::Draw && f.reason() == L"50 回合规则，和棋", "Chess fifty-move rule draw detected");

    ChessEngine m;
    ChessTestAccess::load(m, "4k3/8/8/8/8/8/8/4KB2 w - - 0 1");
    CHECK(m.playHuman(mk(61, 47)), "Chess insufficient-material test move");
    CHECK(m.isOver() && m.result() == GameResult::Draw && m.reason() == L"子力不足，和棋", "Chess insufficient material draw detected");
}

static void testJunqi() {
    JunqiEngine j;
    CHECK(j.rows() == 12 && j.cols() == 5, "Junqi board is 5x12");
    CHECK(j.humanRemaining() == 25 && j.aiRemaining() == 25, "Junqi setup has 25 pieces per side");
    int init[12] = {1, 2, 3, 3, 3, 3, 2, 2, 2, 2, 1, 1};
    for (int side = 0; side < 2; ++side) {
        int counts[12] = {};
        int flagCells = 0;
        for (int i = 0; i < 60; ++i) {
            auto c = j.cellAt(i);
            int r = i / 5;
            if (JunqiEngine::isCampNode(i)) {
                CHECK(c.owner == -1, "Junqi camps start empty");
            } else {
                bool ownHalf = side == 0 ? (r >= 6) : (r <= 5);
                if (ownHalf) {
                    if (side == 0) CHECK(c.owner == 0, "Junqi every human non-camp node occupied");
                    else CHECK(c.owner == 1, "Junqi every AI non-camp node occupied");
                }
            }
        }
        for (int i = 0; i < 60; ++i) {
            auto c = j.cellAt(i);
            if (c.owner != side) continue;
            ++counts[c.type];
            int r = i / 5, col = i % 5;
            if (c.type == JunqiEngine::FLAG) {
                CHECK(JunqiEngine::isHQNode(i), "Junqi flag is in a headquarters");
                ++flagCells;
            }
            if (c.type == JunqiEngine::MINE) {
                bool back = side == 0 ? (r == 10 || r == 11) : (r == 0 || r == 1);
                CHECK(back, "Junqi landmine is in the back two ranks");
            }
            if (c.type == JunqiEngine::BOMB) {
                int front = side == 0 ? 6 : 5;
                CHECK(r != front, "Junqi bomb is not on the front line");
            }
            (void)col;
        }
        for (int t = 0; t < 12; ++t) CHECK(counts[t] == init[t], "Junqi piece count matches rules");
        CHECK(flagCells == 1, "Junqi exactly one flag per side");
    }
    CHECK(j.inSetup(), "Junqi starts in the placement phase");
    CHECK(j.targets(30).empty() && !j.canSelect(30), "Junqi movement is disabled while placing pieces");
    CHECK(!j.playHuman(mk(30, 25)), "Junqi playHuman is rejected during setup");

    int flagCell = -1, otherHq = -1, frontCell = -1, mineCell = -1, bombCell = -1, nonHqCell = -1;
    int regA = -1, regB = -1, regAType = -1, regBType = -1;
    for (int i = 0; i < 60; ++i) {
        auto c = j.cellAt(i);
        if (c.owner != 0) continue;
        if (c.type == JunqiEngine::FLAG) flagCell = i;
        if (JunqiEngine::isHQNode(i) && c.type != JunqiEngine::FLAG) otherHq = i;
        if (i / 5 == 6) frontCell = i;
        if (c.type == JunqiEngine::MINE) mineCell = i;
        if (c.type == JunqiEngine::BOMB) bombCell = i;
        if (!JunqiEngine::isHQNode(i)) {
            if (nonHqCell < 0) nonHqCell = i;
            if (c.type >= JunqiEngine::ENGINEER && !JunqiEngine::isCampNode(i)) {
                if (regA < 0) { regA = i; regAType = c.type; }
                else if (regB < 0) { regB = i; regBType = c.type; }
            }
        }
    }
    CHECK(flagCell >= 0 && otherHq >= 0 && frontCell >= 0 && mineCell >= 0 && bombCell >= 0 && regA >= 0 && regB >= 0,
          "Junqi setup test finds the required piece kinds");
    CHECK(!j.setupSwap(flagCell, nonHqCell), "Junqi setup forbids moving the flag outside a headquarters");
    CHECK(j.setupSwap(flagCell, otherHq), "Junqi setup allows the flag to switch headquarters");
    CHECK(j.cellAt(otherHq).type == JunqiEngine::FLAG && j.cellAt(flagCell).type != JunqiEngine::FLAG, "Junqi flag swap moved the flag");
    CHECK(j.setupSwap(otherHq, flagCell), "Junqi setup swaps the flag back");
    CHECK(!j.setupSwap(mineCell, frontCell), "Junqi setup forbids a landmine on the front line");
    CHECK(!j.setupSwap(bombCell, frontCell), "Junqi setup forbids a bomb on the front line");
    CHECK(j.setupSwap(regA, regB), "Junqi setup allows swapping two ordinary pieces");
    CHECK(j.cellAt(regA).type == regBType && j.cellAt(regB).type == regAType, "Junqi setup swap exchanged piece types");
    CHECK(j.setupRandomize(), "Junqi setup can reroll the human formation");
    CHECK(j.inSetup(), "Junqi stays in setup after rerolling");
    CHECK(j.setupStart(), "Junqi setup starts the game");
    CHECK(!j.inSetup(), "Junqi setup phase ends when the game starts");

    CHECK(j.cellAt(30).owner == 0, "Junqi (6,0) initial position belongs to the human bottom half");
    // The front line's rail columns can attack directly across the mountain boundary.
    auto front = j.targets(30); // human (6,0)
    CHECK(contains(front, 25), "Junqi human front rail can attack AI (5,0)");
    CHECK(!j.canSelect(25), "Junqi cannot select AI pieces");

    CHECK(j.playHuman(mk(30, 25)), "Junqi human attacks across the front rail");
    CHECK(j.history().size() == 1, "Junqi history after human move");
    CHECK(!j.humanTurn(), "Junqi AI turn");
    Move ai = j.chooseAI();
    CHECK(ai.from >= 0 && ai.to >= 0, "Junqi AI returns a move");
    CHECK(j.playAI(ai), "Junqi AI move accepted");
    CHECK(j.history().size() == 2, "Junqi history after AI reply");
    CHECK(j.humanTurn(), "Junqi human turn after AI reply");
    CHECK(j.undo(), "Junqi undo returns");
    CHECK(j.history().empty() && j.humanTurn(), "Junqi undo removes both plies");
    CHECK(j.humanRemaining() == 25 && j.aiRemaining() == 25, "Junqi undo restores material");

    // Random self-play smoke test.
    JunqiEngine s;
    CHECK(s.setupStart(), "Junqi self-play starts after setup");
    std::mt19937 rng(23);
    for (int ply = 0; ply < 40 && !s.isOver(); ++ply) {
        if (s.humanTurn()) {
            std::vector<Move> moves;
            for (int i = 0; i < 60; ++i) {
                if (!s.canSelect(i)) continue;
                for (int t : s.targets(i)) moves.push_back(mk(i, t));
            }
            if (moves.empty()) break;
            CHECK(s.playHuman(moves[rng() % moves.size()]), "Junqi self-play human move");
        } else {
            Move m = s.chooseAI();
            CHECK(s.playAI(m), "Junqi self-play AI move");
        }
    }
}

static void testJunqiHiddenNotation() {
    bool tested = false;
    for (int attempt = 0; attempt < 40 && !tested; ++attempt) {
        JunqiEngine j;
        if (!j.setupStart()) continue;
        bool humanDone = false;
        for (int i = 0; i < 60 && !humanDone; ++i) {
            if (!j.canSelect(i)) continue;
            for (int t : j.targets(i)) {
                if (j.cellAt(t).owner == -1 && j.playHuman(mk(i, t))) { humanDone = true; break; }
            }
        }
        if (!humanDone) continue;
        for (int i = 0; i < 60 && !tested; ++i) {
            auto c = j.cellAt(i);
            if (c.owner != 1 || c.type == JunqiEngine::FLAG || c.type == JunqiEngine::MINE || JunqiEngine::isHQNode(i)) continue;
            for (int t = 0; t < 60; ++t) {
                if (j.cellAt(t).owner != -1 || !JunqiEngine::isAdjacentNode(i, t)) continue;
                if (j.playAI(mk(i, t))) {
                    const auto& h = j.history().back();
                    CHECK(h.notation.rfind(L"暗子", 0) == 0, "Junqi live history masks an unrevealed AI quiet move");
                    CHECK(h.archiveNotation.find(JunqiEngine::typeName(c.type)) != std::wstring::npos, "Junqi archive keeps the true AI piece on a quiet move");
                    tested = true;
                    break;
                }
            }
        }
    }
    CHECK(tested, "Junqi hidden-move masking scenario was exercised");
}

static void testDatabase() {
    Database db;
    std::wstring err;
    CHECK(db.open(":memory:", &err), "Database opens in memory");
    CHECK(db.available(), "Database available");
    long long id = db.createGame(L"chess", L"国际象棋", L"你 · 白棋", L"电脑 · 黑棋", L"hard", L"2026-12-26 17:00:00");
    CHECK(id > 0, "Database creates a game");
    CHECK(db.addMove(id, 1, true, L"e2", L"e4", L"e4"), "Database adds ply 1");
    CHECK(db.addMove(id, 2, false, L"e7", L"e5", L"e5"), "Database adds ply 2");
    auto mv = db.moves(id);
    CHECK(mv.size() == 2 && mv[0].human && !mv[1].human && mv[1].notation == L"e5", "Database reads moves in order");
    CHECK(db.finishGame(id, L"human_win", L"将死", L"human", L"2026-12-26 17:05:00", 300, 2), "Database finishes a game");
    auto games = db.listGames();
    CHECK(games.size() == 1 && games[0].result == L"human_win" && games[0].moveCount == 2 && games[0].durationSec == 300, "Database lists finished games");
    CHECK(games[0].difficulty == L"hard", "Database stores the AI difficulty of a game");
    CHECK(db.listGames(L"go").empty(), "Database filters by game type");
    Stats st = db.stats();
    CHECK(st.total == 1 && st.humanWins == 1 && st.aiWins == 0 && st.draws == 0, "Database statistics");
    CHECK(db.truncateMoves(id, 1), "Database truncates moves");
    CHECK(db.moves(id).size() == 1 && db.listGames()[0].moveCount == 1, "Database truncation updates move count");
    CHECK(db.deleteGame(id), "Database deletes a game");
    CHECK(db.listGames().empty(), "Database game deleted");
    CHECK(db.open(":memory:", &err), "Database reopens");
    long long gid = db.createGame(L"go", L"围棋", L"你 · 黑棋", L"电脑 · 白棋", L"normal", L"2026-12-26 17:00:00");
    CHECK(db.addMove(gid, 1, true, L"", L"", L"E5"), "Database adds Go move");
    CHECK(db.finishGame(gid, L"abandoned", L"对局中止", L"", L"2026-12-26 17:01:00", 60, 1), "Database marks abandoned");
    Stats st2 = db.stats(L"go");
    CHECK(st2.total == 1 && st2.unfinished == 1, "Database counts unfinished games");
    db.close();

    // v1.2 archive fields, raw moves, source metadata and reopen-for-resume.
    Database db2;
    CHECK(db2.open(":memory:", &err), "Archive database opens in memory");
    long long aid = db2.createGame(L"go", L"围棋", L"你 · 黑棋", L"电脑 · 白棋", L"hard",
                                   L"2027-01-01 10:00:00", 2, L"JQ1:test", 7, 3);
    CHECK(aid > 0, "Database creates a v1.2 archive game");
    GameRecord rec;
    CHECK(db2.gameById(aid, &rec), "Database reads a game by id");
    CHECK(rec.archiveVersion == 2 && rec.initialState == L"JQ1:test" && rec.sourceGameId == 7 && rec.sourcePly == 3,
          "Database stores replay initial state and branch metadata");
    CHECK(db2.addMove(aid, 1, true, L"", L"", L"停一手", -1, -1, 0, true), "Database adds a pass with raw fields");
    CHECK(db2.addMove(aid, 2, false, L"180", L"180", L"K10", 180, 180, 0, false), "Database adds a raw move");
    auto am = db2.moves(aid);
    CHECK(am.size() == 2 && am[0].pass && am[0].fromCell == -1 && am[1].fromCell == 180 && am[1].toCell == 180,
          "Database reads raw move fields");
    CHECK(db2.finishGame(aid, L"abandoned", L"对局中止", L"", L"2027-01-01 10:01:00", 60, 2), "Archive game can be marked unfinished");
    CHECK(db2.reopenGame(aid), "Database reopens an unfinished game");
    CHECK(db2.gameById(aid, &rec) && rec.result == L"ongoing" && rec.reason.empty() && rec.winner.empty() && rec.finishedAt.empty(),
          "Reopened game is ongoing again");
    db2.close();

    // Upgrade path: an archive created by v1.0 has no difficulty column.
    const char* oldPath = "build/test_old_schema.db";
    remove(oldPath);
    remove("build/test_old_schema.db-wal");
    remove("build/test_old_schema.db-shm");
    sqlite3* raw = nullptr;
    if (sqlite3_open(oldPath, &raw) == SQLITE_OK) {
        const char* oldSchema = "CREATE TABLE games (id INTEGER PRIMARY KEY AUTOINCREMENT, game_type TEXT NOT NULL, game_name TEXT NOT NULL, "
                                "human_label TEXT NOT NULL DEFAULT '', ai_label TEXT NOT NULL DEFAULT '', result TEXT NOT NULL DEFAULT 'ongoing', "
                                "reason TEXT NOT NULL DEFAULT '', winner TEXT NOT NULL DEFAULT '', started_at TEXT NOT NULL DEFAULT '', "
                                "finished_at TEXT NOT NULL DEFAULT '', duration_sec INTEGER NOT NULL DEFAULT 0, move_count INTEGER NOT NULL DEFAULT 0);"
                                "INSERT INTO games(game_type,game_name,human_label,ai_label,result,reason,winner,started_at,finished_at,duration_sec,move_count) "
                                "VALUES('go','围棋','你','电脑','ai_win','数子','ai','2026-01-01 10:00:00','2026-01-01 10:05:00',300,12);";
        sqlite3_exec(raw, oldSchema, nullptr, nullptr, nullptr);
        sqlite3_close(raw);
    }
    Database oldDb;
    CHECK(oldDb.open(oldPath, &err), "Database opens an archive created by the previous version");
    auto oldGames = oldDb.listGames();
    CHECK(oldGames.size() == 1 && oldGames[0].difficulty == L"normal", "Migrated archive records default to normal difficulty");
    CHECK(oldGames[0].archiveVersion == 2, "Legacy non-Junqi games are upgraded to the replayable archive version");
    oldDb.close();
    remove(oldPath);
    remove("build/test_old_schema.db-wal");
    remove("build/test_old_schema.db-shm");

    // Upgrade path for v1.1 moves: raw coordinates are backfilled for regular games.
    // Junqi is left at archive version 1 because the hidden initial setup was never saved.
    const char* oldMovePath = "build/test_old_moves.db";
    remove(oldMovePath);
    remove("build/test_old_moves.db-wal");
    remove("build/test_old_moves.db-shm");
    sqlite3* rawMoves = nullptr;
    if (sqlite3_open(oldMovePath, &rawMoves) == SQLITE_OK) {
        const char* schema = "CREATE TABLE games (id INTEGER PRIMARY KEY AUTOINCREMENT, game_type TEXT NOT NULL, game_name TEXT NOT NULL, "
                             "human_label TEXT NOT NULL DEFAULT '', ai_label TEXT NOT NULL DEFAULT '', difficulty TEXT NOT NULL DEFAULT 'normal', "
                             "result TEXT NOT NULL DEFAULT 'ongoing', reason TEXT NOT NULL DEFAULT '', winner TEXT NOT NULL DEFAULT '', "
                             "started_at TEXT NOT NULL DEFAULT '', finished_at TEXT NOT NULL DEFAULT '', duration_sec INTEGER NOT NULL DEFAULT 0, "
                             "move_count INTEGER NOT NULL DEFAULT 0);"
                             "CREATE TABLE moves (game_id INTEGER NOT NULL, ply INTEGER NOT NULL, side TEXT NOT NULL, move_no INTEGER NOT NULL, "
                             "from_sq TEXT NOT NULL DEFAULT '', to_sq TEXT NOT NULL DEFAULT '', notation TEXT NOT NULL DEFAULT '', "
                             "PRIMARY KEY (game_id, ply));"
                             "INSERT INTO games(game_type,game_name,human_label,ai_label,difficulty,result,started_at,move_count) "
                             "VALUES('xiangqi','中国象棋','你 · 红棋','电脑 · 黑棋','normal','ongoing','2027-01-01 09:00:00',2);"
                             "INSERT INTO games(game_type,game_name,human_label,ai_label,difficulty,result,started_at,move_count) "
                             "VALUES('junqi','军棋','你 · 红方','电脑 · 蓝方','normal','ongoing','2027-01-01 09:00:00',1);"
                             "INSERT INTO moves(game_id,ply,side,move_no,from_sq,to_sq,notation) VALUES(1,1,'H',1,'54','45','兵 a4-a5');"
                             "INSERT INTO moves(game_id,ply,side,move_no,from_sq,to_sq,notation) VALUES(1,2,'A',1,'4','13','卒 e10-e6');"
                             "INSERT INTO moves(game_id,ply,side,move_no,from_sq,to_sq,notation) VALUES(2,1,'H',1,'30','25','排长 a7-a6');";
        sqlite3_exec(rawMoves, schema, nullptr, nullptr, nullptr);
        sqlite3_close(rawMoves);
    }
    Database oldMoveDb;
    CHECK(oldMoveDb.open(oldMovePath, &err), "Database opens a v1.1 archive with moves");
    GameRecord migrated;
    CHECK(oldMoveDb.gameById(1, &migrated), "Legacy Xiangqi game can be loaded by id");
    CHECK(migrated.archiveVersion == 2, "Legacy Xiangqi game is upgraded for replay");
    auto migratedMoves = oldMoveDb.moves(1);
    CHECK(migratedMoves.size() == 2 && migratedMoves[0].fromCell == 54 && migratedMoves[0].toCell == 45 &&
          migratedMoves[1].fromCell == 4 && migratedMoves[1].toCell == 13, "Legacy moves get raw coordinates");
    GameRecord migratedJunqi;
    CHECK(oldMoveDb.gameById(2, &migratedJunqi) && migratedJunqi.archiveVersion == 1,
          "Legacy Junqi remains unsupported because its hidden setup is unrecoverable");
    oldMoveDb.close();
    remove(oldMovePath);
    remove("build/test_old_moves.db-wal");
    remove("build/test_old_moves.db-shm");
}

int main() {
    testGo();
    testGoRules();
    testGomoku();
    testGomokuRules();
    testXiangqi();
    testXiangqiChecks();
    testChess();
    testChessRules();
    testJunqi();
    testJunqiHiddenNotation();
    testDifficulty();
    testArchiveReplay();
    testDatabase();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
