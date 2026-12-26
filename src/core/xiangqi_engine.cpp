#include "xiangqi_engine.h"
#include "../util.h"

#include <algorithm>
#include <chrono>
#include <cstdint>

namespace {

constexpr int INF_SCORE = 2000000;
constexpr int MATE_SCORE = 1000000;

const int kTypeValue[7] = {10000, 200, 200, 420, 950, 460, 100};

// Piece-square tables are written for Red with rank 0 (top) first; Black mirrors ranks.
const int kRookPst[10][9] = {
    {14, 14, 12, 18, 16, 18, 12, 14, 14},
    {16, 20, 18, 24, 26, 24, 18, 20, 16},
    {12, 12, 12, 18, 18, 18, 12, 12, 12},
    {12, 18, 16, 22, 22, 22, 16, 18, 12},
    {12, 14, 12, 18, 18, 18, 12, 14, 12},
    {12, 16, 14, 20, 20, 20, 14, 16, 12},
    {6, 10, 8, 14, 14, 14, 8, 10, 6},
    {4, 8, 6, 14, 16, 14, 6, 8, 4},
    {8, 4, 8, 16, 8, 16, 8, 4, 8},
    {-2, 10, 6, 14, 12, 14, 6, 10, -2},
};
const int kHorsePst[10][9] = {
    {4, 8, 16, 12, 4, 12, 16, 8, 4},
    {4, 10, 28, 16, 8, 16, 28, 10, 4},
    {12, 14, 16, 20, 18, 20, 16, 14, 12},
    {8, 24, 18, 24, 20, 24, 18, 24, 8},
    {6, 16, 14, 18, 16, 18, 14, 16, 6},
    {4, 12, 16, 14, 12, 14, 16, 12, 4},
    {2, 6, 8, 6, 10, 6, 8, 6, 2},
    {4, 2, 8, 8, 4, 8, 8, 2, 4},
    {0, 2, 4, 4, -2, 4, 4, 2, 0},
    {0, -4, 0, 0, 0, 0, 0, -4, 0},
};
const int kCannonPst[10][9] = {
    {6, 4, 0, -10, -12, -10, 0, 4, 6},
    {2, 2, 0, -4, -14, -4, 0, 2, 2},
    {2, 2, 0, -10, -8, -10, 0, 2, 2},
    {0, 0, -2, 4, 10, 4, -2, 0, 0},
    {0, 0, 0, 2, 8, 2, 0, 0, 0},
    {-2, 0, 4, 2, 6, 2, 4, 0, -2},
    {0, 0, 0, 2, 4, 2, 0, 0, 0},
    {4, 0, 8, 6, 10, 6, 8, 0, 4},
    {0, 2, 4, 6, 6, 6, 4, 2, 0},
    {0, 0, 2, 6, 6, 6, 2, 0, 0},
};
const int kPawnPst[10][9] = {
    {0, 20, 30, 40, 50, 40, 30, 20, 0},
    {10, 30, 40, 50, 60, 50, 40, 30, 10},
    {6, 20, 30, 40, 50, 40, 30, 20, 6},
    {4, 14, 24, 34, 44, 34, 24, 14, 4},
    {2, 10, 16, 24, 30, 24, 16, 10, 2},
    {0, 0, 4, 8, 12, 8, 4, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0},
};

const wchar_t* kRedNames[7] = {L"帅", L"仕", L"相", L"马", L"车", L"炮", L"兵"};
const wchar_t* kBlackNames[7] = {L"将", L"士", L"象", L"马", L"车", L"炮", L"卒"};

const int kDirR[4] = {-1, 1, 0, 0};
const int kDirC[4] = {0, 0, -1, 1};
const int kHorseR[8] = {-2, -2, -1, -1, 1, 1, 2, 2};
const int kHorseC[8] = {-1, 1, -2, 2, -2, 2, -1, 1};

inline int sideFromPiece(int p) {
    return p <= 0 ? -1 : (p <= 7 ? 0 : 1);
}
inline int typeFromPiece(int p) { return (p - 1) % 7; }
inline int pieceOf(int side, int type) { return side == 0 ? 1 + type : 8 + type; }
inline bool insideBoard(int r, int c) { return r >= 0 && r < 10 && c >= 0 && c < 9; }
inline bool inPalace(int side, int r, int c) {
    if (c < 3 || c > 5) return false;
    return side == 0 ? (r >= 7 && r <= 9) : (r >= 0 && r <= 2);
}
inline bool ownSide(int side, int r) { return side == 0 ? r >= 5 : r <= 4; }

} // namespace

XiangqiEngine::XiangqiEngine() : GameEngine(GameType::Xiangqi) {
    rng_.seed((uint32_t)std::chrono::high_resolution_clock::now().time_since_epoch().count() ^ (uint32_t)(uintptr_t)this);
    newGame();
}

std::string XiangqiEngine::keyOf(const Board& b, int side) {
    std::string s;
    s.resize(91);
    for (int i = 0; i < 90; ++i) s[(size_t)i] = (char)('a' + b[(size_t)i]);
    s[90] = side == 0 ? 'R' : 'B';
    return s;
}

int XiangqiEngine::pieceAt(int cell) const {
    if (cell < 0 || cell >= CELLS) return 0;
    return board_[(size_t)cell];
}

int XiangqiEngine::generalCell(const Board& b, int side) {
    int g = pieceOf(side, 0);
    for (int i = 0; i < CELLS; ++i) if (b[(size_t)i] == g) return i;
    return -1;
}

int XiangqiEngine::checkedKingCell() const {
    if (inCheckBoard(board_, turn_)) return generalCell(board_, turn_);
    return -1;
}

bool XiangqiEngine::inCheck(int side) const {
    return inCheckBoard(board_, side);
}

bool XiangqiEngine::inCheckBoard(const Board& b, int side) {
    int g = generalCell(b, side);
    if (g < 0) return true;
    return attacked(b, g, 1 - side);
}

bool XiangqiEngine::attacked(const Board& b, int sq, int bySide) {
    int r = sq / 9, c = sq % 9;
    const int enemy = 1 - bySide;
    // Pawns
    if (bySide == 0) {
        if (insideBoard(r + 1, c) && b[(size_t)((r + 1) * 9 + c)] == pieceOf(0, 6)) return true;
        if (r <= 4) {
            if (insideBoard(r, c - 1) && b[(size_t)(r * 9 + c - 1)] == pieceOf(0, 6)) return true;
            if (insideBoard(r, c + 1) && b[(size_t)(r * 9 + c + 1)] == pieceOf(0, 6)) return true;
        }
    } else {
        if (insideBoard(r - 1, c) && b[(size_t)((r - 1) * 9 + c)] == pieceOf(1, 6)) return true;
        if (r >= 5) {
            if (insideBoard(r, c - 1) && b[(size_t)(r * 9 + c - 1)] == pieceOf(1, 6)) return true;
            if (insideBoard(r, c + 1) && b[(size_t)(r * 9 + c + 1)] == pieceOf(1, 6)) return true;
        }
    }
    // Horses
    for (int k = 0; k < 8; ++k) {
        int ar = r + kHorseR[k], ac = c + kHorseC[k];
        if (!insideBoard(ar, ac)) continue;
        if (b[(size_t)(ar * 9 + ac)] != pieceOf(bySide, 3)) continue;
        int lr, lc;
        if (abs(kHorseR[k]) == 2) { lr = r + kHorseR[k] / 2; lc = c + kHorseC[k]; }
        else { lr = r + kHorseR[k]; lc = c + kHorseC[k] / 2; }
        if (b[(size_t)(lr * 9 + lc)] == 0) return true;
    }
    // Rooks, cannons and the flying general along orthogonal lines.
    for (int d = 0; d < 4; ++d) {
        int dr = kDirR[d], dc = kDirC[d];
        int nr = r + dr, nc = c + dc;
        while (insideBoard(nr, nc) && b[(size_t)(nr * 9 + nc)] == 0) { nr += dr; nc += dc; }
        if (insideBoard(nr, nc)) {
            int p = b[(size_t)(nr * 9 + nc)];
            int pc = sideFromPiece(p);
            int pt = typeFromPiece(p);
            if (pc == bySide && pt == 4) return true;                 // rook
            if (pc == bySide && pt == 0) return true;                 // flying general
            // cannon: this piece is the screen, find the next occupied point
            nr += dr; nc += dc;
            while (insideBoard(nr, nc) && b[(size_t)(nr * 9 + nc)] == 0) { nr += dr; nc += dc; }
            if (insideBoard(nr, nc)) {
                int q = b[(size_t)(nr * 9 + nc)];
                if (sideFromPiece(q) == bySide && typeFromPiece(q) == 5) return true;
            }
        }
    }
    (void)enemy;
    return false;
}

void XiangqiEngine::generatePseudo(const Board& b, int side, std::vector<Move>& out) {
    out.clear();
    for (int idx = 0; idx < CELLS; ++idx) {
        int p = b[(size_t)idx];
        if (p == 0 || sideFromPiece(p) != side) continue;
        int r = idx / 9, c = idx % 9;
        int t = typeFromPiece(p);
        auto addTarget = [&](int nr, int nc) {
            if (!insideBoard(nr, nc)) return;
            int ni = nr * 9 + nc;
            int q = b[(size_t)ni];
            if (q == 0 || sideFromPiece(q) != side) out.push_back(Move{idx, ni, 0, false});
        };
        if (t == 0) { // general
            for (int d = 0; d < 4; ++d) {
                int nr = r + kDirR[d], nc = c + kDirC[d];
                if (inPalace(side, nr, nc)) addTarget(nr, nc);
            }
            // flying general capture
            for (int vertical = 0; vertical < 2; ++vertical) {
                int dr = vertical == 0 ? -1 : 1, dc = 0;
                int nr = r + dr, nc = c + dc;
                while (insideBoard(nr, nc) && b[(size_t)(nr * 9 + nc)] == 0) { nr += dr; nc += dc; }
                if (insideBoard(nr, nc)) {
                    int q = b[(size_t)(nr * 9 + nc)];
                    if (sideFromPiece(q) == 1 - side && typeFromPiece(q) == 0) {
                        out.push_back(Move{idx, nr * 9 + nc, 0, false});
                    }
                }
            }
        } else if (t == 1) { // advisor
            for (int dr = -1; dr <= 1; dr += 2)
                for (int dc = -1; dc <= 1; dc += 2) {
                    int nr = r + dr, nc = c + dc;
                    if (inPalace(side, nr, nc)) addTarget(nr, nc);
                }
        } else if (t == 2) { // elephant
            for (int dr = -2; dr <= 2; dr += 4)
                for (int dc = -2; dc <= 2; dc += 4) {
                    int nr = r + dr, nc = c + dc;
                    if (!insideBoard(nr, nc) || !ownSide(side, nr)) continue;
                    if (b[(size_t)((r + dr / 2) * 9 + (c + dc / 2))] != 0) continue;
                    addTarget(nr, nc);
                }
        } else if (t == 3) { // horse
            for (int k = 0; k < 8; ++k) {
                int nr = r + kHorseR[k], nc = c + kHorseC[k];
                if (!insideBoard(nr, nc)) continue;
                int lr, lc;
                if (abs(kHorseR[k]) == 2) { lr = r + kHorseR[k] / 2; lc = c; }
                else { lr = r; lc = c + kHorseC[k] / 2; }
                if (b[(size_t)(lr * 9 + lc)] != 0) continue;
                addTarget(nr, nc);
            }
        } else if (t == 4) { // rook
            for (int d = 0; d < 4; ++d) {
                int nr = r + kDirR[d], nc = c + kDirC[d];
                while (insideBoard(nr, nc)) {
                    int ni = nr * 9 + nc;
                    int q = b[(size_t)ni];
                    if (q == 0) out.push_back(Move{idx, ni, 0, false});
                    else {
                        if (sideFromPiece(q) != side) out.push_back(Move{idx, ni, 0, false});
                        break;
                    }
                    nr += kDirR[d]; nc += kDirC[d];
                }
            }
        } else if (t == 5) { // cannon
            for (int d = 0; d < 4; ++d) {
                int nr = r + kDirR[d], nc = c + kDirC[d];
                while (insideBoard(nr, nc) && b[(size_t)(nr * 9 + nc)] == 0) {
                    out.push_back(Move{idx, nr * 9 + nc, 0, false});
                    nr += kDirR[d]; nc += kDirC[d];
                }
                if (!insideBoard(nr, nc)) continue;
                nr += kDirR[d]; nc += kDirC[d];
                while (insideBoard(nr, nc) && b[(size_t)(nr * 9 + nc)] == 0) { nr += kDirR[d]; nc += kDirC[d]; }
                if (insideBoard(nr, nc) && sideFromPiece(b[(size_t)(nr * 9 + nc)]) != side) {
                    out.push_back(Move{idx, nr * 9 + nc, 0, false});
                }
            }
        } else if (t == 6) { // pawn
            int fwd = side == 0 ? -1 : 1;
            addTarget(r + fwd, c);
            bool crossed = side == 0 ? (r <= 4) : (r >= 5);
            if (crossed) { addTarget(r, c - 1); addTarget(r, c + 1); }
        }
    }
}

void XiangqiEngine::makeRaw(Board& b, Move m, int& captured) {
    captured = b[(size_t)m.to];
    b[(size_t)m.to] = b[(size_t)m.from];
    b[(size_t)m.from] = 0;
}

void XiangqiEngine::unmakeRaw(Board& b, Move m, int captured) {
    b[(size_t)m.from] = b[(size_t)m.to];
    b[(size_t)m.to] = (int8_t)captured;
}

void XiangqiEngine::generateLegal(const Board& b, int side, std::vector<Move>& out) {
    std::vector<Move> pseudo;
    generatePseudo(b, side, pseudo);
    out.clear();
    Board work = b;
    for (const Move& m : pseudo) {
        int cap = 0;
        makeRaw(work, m, cap);
        if (!inCheckBoard(work, side)) out.push_back(m);
        unmakeRaw(work, m, cap);
    }
}

std::wstring XiangqiEngine::pieceName(int piece) {
    if (piece <= 0) return L"";
    int t = typeFromPiece(piece);
    if (t < 0 || t > 6) return L"";
    return piece <= 7 ? kRedNames[t] : kBlackNames[t];
}

std::wstring XiangqiEngine::squareName(int idx) {
    int c = idx % 9, r = idx / 9;
    return std::wstring(1, (wchar_t)(L'a' + c)) + std::to_wstring(10 - r);
}

void XiangqiEngine::newGame() {
    board_.fill(0);
    static const int backRow[9] = {4, 3, 2, 1, 0, 1, 2, 3, 4};
    for (int c = 0; c < 9; ++c) {
        board_[(size_t)(0 * 9 + c)] = (int8_t)makePiece(1, backRow[c]);
        board_[(size_t)(9 * 9 + c)] = (int8_t)makePiece(0, backRow[c]);
    }
    board_[(size_t)(2 * 9 + 1)] = (int8_t)makePiece(1, 5);
    board_[(size_t)(2 * 9 + 7)] = (int8_t)makePiece(1, 5);
    board_[(size_t)(7 * 9 + 1)] = (int8_t)makePiece(0, 5);
    board_[(size_t)(7 * 9 + 7)] = (int8_t)makePiece(0, 5);
    for (int c = 0; c < 9; c += 2) {
        board_[(size_t)(3 * 9 + c)] = (int8_t)makePiece(1, 6);
        board_[(size_t)(6 * 9 + c)] = (int8_t)makePiece(0, 6);
    }
    turn_ = 0;
    noCapturePlies_ = 0;
    capturesByHuman_ = capturesByAI_ = 0;
    keys_.clear();
    keys_.push_back(keyOf(board_, turn_));
    snaps_.clear();
    history_.clear();
    over_ = false;
    result_ = GameResult::Ongoing;
    reason_.clear();
}

bool XiangqiEngine::canSelect(int cell) const {
    return !over_ && turn_ == 0 && cell >= 0 && cell < CELLS && sideFromPiece(board_[(size_t)cell]) == 0;
}

std::vector<int> XiangqiEngine::targets(int from) const {
    std::vector<int> out;
    if (!canSelect(from)) return out;
    std::vector<Move> legal;
    generateLegal(board_, 0, legal);
    bool seen[CELLS] = {};
    for (const Move& m : legal) {
        if (m.from == from && !seen[m.to]) { seen[m.to] = true; out.push_back(m.to); }
    }
    return out;
}

bool XiangqiEngine::applyReal(bool human, Move m) {
    int mover = sideFromPiece(board_[(size_t)m.from]);
    int capturedPiece = board_[(size_t)m.to];
    std::wstring text = pieceName(board_[(size_t)m.from]) + L" " + squareName(m.from) + L"→" + squareName(m.to);
    if (capturedPiece != 0) text += L" 吃" + pieceName(capturedPiece);

    int cap = 0;
    makeRaw(board_, m, cap);
    if (cap != 0) {
        if (mover == 0) ++capturesByHuman_; else ++capturesByAI_;
        noCapturePlies_ = 0;
    } else {
        ++noCapturePlies_;
    }
    turn_ = 1 - turn_;
    keys_.push_back(keyOf(board_, turn_));
    std::vector<Move> next;
    generateLegal(board_, turn_, next);
    bool chk = inCheckBoard(board_, turn_);
    if (next.empty()) {
        over_ = true;
        if (turn_ == 0) { result_ = GameResult::AIWin; reason_ = chk ? L"将死" : L"困毙"; }
        else { result_ = GameResult::HumanWin; reason_ = chk ? L"将死" : L"困毙"; }
        text += chk ? L" 将死" : L" 困毙";
    } else if (noCapturePlies_ >= 120) {
        over_ = true;
        result_ = GameResult::Draw;
        reason_ = L"60 回合无吃子，和棋";
    } else {
        int count = 0;
        for (const auto& k : keys_) if (k == keys_.back()) ++count;
        if (count >= 3) {
            over_ = true;
            result_ = GameResult::Draw;
            reason_ = L"三次重复局面，和棋";
        } else if (chk) {
            text += L" 将军";
        }
    }
    history_.push_back({human, m, text});
    return true;
}

bool XiangqiEngine::playHuman(Move m) {
    if (over_ || turn_ != 0) return false;
    std::vector<Move> legal;
    generateLegal(board_, 0, legal);
    bool ok = false;
    for (const Move& x : legal) if (x.from == m.from && x.to == m.to) { ok = true; break; }
    if (!ok) return false;
    Snap snap;
    snap.board = board_;
    snap.turn = turn_;
    snap.noCapturePlies = noCapturePlies_;
    snap.captures[0] = capturesByHuman_;
    snap.captures[1] = capturesByAI_;
    snap.keys = keys_;
    snaps_.push_back(std::move(snap));
    return applyReal(true, m);
}

bool XiangqiEngine::playAI(Move m) {
    if (over_ || turn_ != 1) return false;
    std::vector<Move> legal;
    generateLegal(board_, 1, legal);
    bool ok = false;
    for (const Move& x : legal) if (x.from == m.from && x.to == m.to) { ok = true; break; }
    if (!ok) return false;
    Snap snap;
    snap.board = board_;
    snap.turn = turn_;
    snap.noCapturePlies = noCapturePlies_;
    snap.captures[0] = capturesByHuman_;
    snap.captures[1] = capturesByAI_;
    snap.keys = keys_;
    snaps_.push_back(std::move(snap));
    return applyReal(false, m);
}

bool XiangqiEngine::undo() {
    if (history_.empty()) return false;
    while (!history_.empty()) {
        Snap snap = std::move(snaps_.back());
        snaps_.pop_back();
        board_ = snap.board;
        turn_ = snap.turn;
        noCapturePlies_ = snap.noCapturePlies;
        capturesByHuman_ = snap.captures[0];
        capturesByAI_ = snap.captures[1];
        keys_ = std::move(snap.keys);
        bool wasHuman = history_.back().human;
        history_.pop_back();
        over_ = false;
        result_ = GameResult::Ongoing;
        reason_.clear();
        if (wasHuman) break;
    }
    return true;
}

std::wstring XiangqiEngine::statusLine() const {
    if (over_) return resultHeadline(result_) + L" · " + reason_;
    if (humanTurn()) return inCheckBoard(board_, 0) ? L"你被将军，请应将" : L"轮到你走棋";
    return L"电脑思考中…";
}

std::vector<std::wstring> XiangqiEngine::infoLines() const {
    std::vector<std::wstring> lines;
    lines.push_back(L"吃子：你 " + std::to_wstring(capturesByHuman_) + L" · 电脑 " + std::to_wstring(capturesByAI_));
    lines.push_back(L"规则：完整棋规 · 三次重复和棋");
    if (inCheckBoard(board_, 0) && turn_ == 0 && !over_) lines.push_back(L"提示：红帅正被将军");
    return lines;
}

void XiangqiEngine::orderMoves(const Board& b, std::vector<Move>& moves) const {
    std::stable_sort(moves.begin(), moves.end(), [&](const Move& a, const Move& c) {
        int va = 0, vc = 0;
        int pa = b[(size_t)a.to], pc = b[(size_t)c.to];
        if (pa != 0) va = kTypeValue[typeFromPiece(pa)] * 10 - kTypeValue[typeFromPiece(b[(size_t)a.from])];
        if (pc != 0) vc = kTypeValue[typeFromPiece(pc)] * 10 - kTypeValue[typeFromPiece(b[(size_t)c.from])];
        return va > vc;
    });
}

int XiangqiEngine::evaluateRed(const Board& b) const {
    int score = 0;
    for (int i = 0; i < CELLS; ++i) {
        int p = b[(size_t)i];
        if (p == 0) continue;
        int side = sideFromPiece(p);
        int t = typeFromPiece(p);
        int r = i / 9, c = i % 9;
        int tr = side == 0 ? r : 9 - r;
        int pst = 0;
        switch (t) {
        case 3: pst = kHorsePst[tr][c]; break;
        case 4: pst = kRookPst[tr][c]; break;
        case 5: pst = kCannonPst[tr][c]; break;
        case 6: pst = kPawnPst[tr][c]; break;
        default: break;
        }
        int v = kTypeValue[t] + pst;
        score += side == 0 ? v : -v;
    }
    return score;
}

int XiangqiEngine::evalForTurn(const Board& b, int side) const {
    int s = evaluateRed(b);
    return side == 0 ? s : -s;
}

int XiangqiEngine::negamax(Board& b, int side, int depth, int alpha, int beta, int ply) {
    if ((++searchNodes_ & 511u) == 0 && std::chrono::steady_clock::now() >= searchDeadline_) searchStop_ = true;
    if (searchStop_) return 0;
    std::vector<Move> moves;
    generateLegal(b, side, moves);
    if (moves.empty()) return -MATE_SCORE + ply;
    if (depth <= 0) return quiesce(b, side, alpha, beta, ply, 3);
    orderMoves(b, moves);
    int best = -INF_SCORE;
    for (const Move& m : moves) {
        int cap = 0;
        makeRaw(b, m, cap);
        int v = -negamax(b, 1 - side, depth - 1, -beta, -alpha, ply + 1);
        unmakeRaw(b, m, cap);
        if (searchStop_) return 0;
        if (v > best) best = v;
        if (v > alpha) alpha = v;
        if (alpha >= beta) break;
    }
    return best;
}

int XiangqiEngine::quiesce(Board& b, int side, int alpha, int beta, int ply, int qdepth) {
    if ((++searchNodes_ & 511u) == 0 && std::chrono::steady_clock::now() >= searchDeadline_) searchStop_ = true;
    if (searchStop_) return 0;
    bool chk = inCheckBoard(b, side);
    int stand = evalForTurn(b, side);
    if (!chk) {
        if (stand >= beta) return beta;
        if (stand > alpha) alpha = stand;
        if (qdepth <= 0) return alpha;
    } else if (qdepth <= 0) {
        return stand;
    }
    std::vector<Move> moves;
    generateLegal(b, side, moves);
    if (moves.empty()) return chk ? -MATE_SCORE + ply : stand;
    std::vector<Move> filtered;
    filtered.reserve(moves.size());
    for (const Move& m : moves) if (chk || b[(size_t)m.to] != 0) filtered.push_back(m);
    if (filtered.empty()) return alpha;
    orderMoves(b, filtered);
    for (const Move& m : filtered) {
        int cap = 0;
        makeRaw(b, m, cap);
        int v = -quiesce(b, 1 - side, -beta, -alpha, ply + 1, qdepth - 1);
        unmakeRaw(b, m, cap);
        if (searchStop_) return 0;
        if (v >= beta) return beta;
        if (v > alpha) alpha = v;
    }
    return alpha;
}

Move XiangqiEngine::findSearchMove() {
    Move invalid{-1, -1, 0, false};
    if (over_ || turn_ != 1) return invalid;
    std::vector<Move> rootMoves;
    generateLegal(board_, 1, rootMoves);
    if (rootMoves.empty()) return invalid;
    orderMoves(board_, rootMoves);
    Move best = rootMoves.front();
    if (rootMoves.size() == 1) return best;

    Board b = board_;
    searchNodes_ = 0;
    searchStop_ = false;
    int searchMs = 850, maxDepth = 5;
    if (difficulty_ == AiDifficulty::Easy) { searchMs = 220; maxDepth = 2; }
    else if (difficulty_ == AiDifficulty::Hard) { searchMs = 1600; maxDepth = 6; }
    searchDeadline_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(searchMs);

    for (int depth = 1; depth <= maxDepth; ++depth) {
        // Put the previous iteration's best move first for better pruning.
        std::vector<Move> ordered = rootMoves;
        for (size_t i = 0; i < ordered.size(); ++i) {
            if (ordered[i].from == best.from && ordered[i].to == best.to) {
                std::swap(ordered[0], ordered[i]);
                break;
            }
        }
        int alpha = -INF_SCORE;
        int beta = INF_SCORE;
        int iterBestScore = -INF_SCORE;
        Move iterBest = best;
        bool aborted = false;
        bool found = false;
        for (const Move& m : ordered) {
            int cap = 0;
            makeRaw(b, m, cap);
            int v = -negamax(b, 0, depth - 1, -beta, -alpha, 1);
            unmakeRaw(b, m, cap);
            if (searchStop_) { aborted = true; break; }
            int pickScore = v;
            if (difficulty_ == AiDifficulty::Easy && v < MATE_SCORE - 1000) {
                pickScore += (int)(rng_() % 241) - 120;
            }
            if (!found || pickScore > iterBestScore) {
                iterBestScore = pickScore;
                iterBest = m;
                found = true;
            }
            if (v > alpha) alpha = v;
        }
        if (aborted) break;
        if (found) best = iterBest;
        if (iterBestScore > MATE_SCORE - 1000) break;
    }
    return best;
}

Move XiangqiEngine::chooseAI() {
    return findSearchMove();
}
