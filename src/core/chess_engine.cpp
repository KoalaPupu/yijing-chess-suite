#include "chess_engine.h"
#include "../util.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cmath>

namespace {

constexpr int INF_SCORE = 2000000;
constexpr int MATE_SCORE = 1000000;

// index 0 = pawn, 1 = knight, 2 = bishop, 3 = rook, 4 = queen, 5 = king
const int kVal[6] = {100, 320, 330, 500, 900, 0};

// Simplified evaluation tables, written for White with index 0 = a8 (top-left); Black mirrors.
const int kPawnPst[64] = {
    0, 0, 0, 0, 0, 0, 0, 0,
    50, 50, 50, 50, 50, 50, 50, 50,
    10, 10, 20, 30, 30, 20, 10, 10,
    5, 5, 10, 25, 25, 10, 5, 5,
    0, 0, 0, 20, 20, 0, 0, 0,
    5, -5, -10, 0, 0, -10, -5, 5,
    5, 10, 10, -20, -20, 10, 10, 5,
    0, 0, 0, 0, 0, 0, 0, 0,
};
const int kKnightPst[64] = {
    -50, -40, -30, -30, -30, -30, -40, -50,
    -40, -20, 0, 0, 0, 0, -20, -40,
    -30, 0, 10, 15, 15, 10, 0, -30,
    -30, 5, 15, 20, 20, 15, 5, -30,
    -30, 0, 15, 20, 20, 15, 0, -30,
    -30, 5, 10, 15, 15, 10, 5, -30,
    -40, -20, 0, 5, 5, 0, -20, -40,
    -50, -40, -30, -30, -30, -30, -40, -50,
};
const int kBishopPst[64] = {
    -20, -10, -10, -10, -10, -10, -10, -20,
    -10, 0, 0, 0, 0, 0, 0, -10,
    -10, 0, 5, 10, 10, 5, 0, -10,
    -10, 5, 5, 10, 10, 5, 5, -10,
    -10, 0, 10, 10, 10, 10, 0, -10,
    -10, 10, 10, 10, 10, 10, 10, -10,
    -10, 5, 0, 0, 0, 0, 5, -10,
    -20, -10, -10, -10, -10, -10, -10, -20,
};
const int kRookPst[64] = {
    0, 0, 0, 0, 0, 0, 0, 0,
    5, 10, 10, 10, 10, 10, 10, 5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    0, 0, 0, 5, 5, 0, 0, 0,
};
const int kQueenPst[64] = {
    -20, -10, -10, -5, -5, -10, -10, -20,
    -10, 0, 0, 0, 0, 0, 0, -10,
    -10, 0, 5, 5, 5, 5, 0, -10,
    -5, 0, 5, 5, 5, 5, 0, -5,
    0, 0, 5, 5, 5, 5, 0, -5,
    -10, 5, 5, 5, 5, 5, 0, -10,
    -10, 0, 5, 0, 0, 0, 0, -10,
    -20, -10, -10, -5, -5, -10, -10, -20,
};
const int kKingMidPst[64] = {
    -30, -40, -40, -50, -50, -40, -40, -30,
    -30, -40, -40, -50, -50, -40, -40, -30,
    -30, -40, -40, -50, -50, -40, -40, -30,
    -30, -40, -40, -50, -50, -40, -40, -30,
    -20, -30, -30, -40, -40, -30, -30, -20,
    -10, -20, -20, -20, -20, -20, -20, -10,
    20, 20, 0, 0, 0, 0, 20, 20,
    20, 30, 10, 0, 0, 10, 30, 20,
};
const int kKingEndPst[64] = {
    -50, -40, -30, -20, -20, -30, -40, -50,
    -30, -20, -10, 0, 0, -10, -20, -30,
    -30, -10, 20, 30, 30, 20, -10, -30,
    -30, -10, 30, 40, 40, 30, -10, -30,
    -30, -10, 30, 40, 40, 30, -10, -30,
    -30, -10, 20, 30, 30, 20, -10, -30,
    -30, -30, 0, 0, 0, 0, -30, -30,
    -50, -30, -30, -30, -30, -30, -30, -50,
};

inline int sideOf(int p) { return p > 0 ? 0 : (p < 0 ? 1 : -1); }
inline int typeOf(int p) { return p < 0 ? -p : p; }
inline int absType(int p) { return p < 0 ? -p : p; }
inline bool inside(int r, int c) { return r >= 0 && r < 8 && c >= 0 && c < 8; }

const int kKnightDr[8] = {-2, -2, -1, -1, 1, 1, 2, 2};
const int kKnightDc[8] = {-1, 1, -2, 2, -2, 2, -1, 1};
const int kKingDr[8] = {-1, -1, -1, 0, 0, 1, 1, 1};
const int kKingDc[8] = {-1, 0, 1, -1, 1, -1, 0, 1};
const int kRookDr[4] = {-1, 1, 0, 0};
const int kRookDc[4] = {0, 0, -1, 1};
const int kBishopDr[4] = {-1, -1, 1, 1};
const int kBishopDc[4] = {-1, 1, -1, 1};

} // namespace

ChessEngine::ChessEngine() : GameEngine(GameType::Chess) {
    rng_.seed((uint32_t)std::chrono::high_resolution_clock::now().time_since_epoch().count() ^ (uint32_t)(uintptr_t)this);
    newGame();
}

int ChessEngine::pieceAt(int cell) const {
    if (cell < 0 || cell >= CELLS) return 0;
    return board_[(size_t)cell];
}

std::wstring ChessEngine::squareName(int idx) {
    return std::wstring(1, (wchar_t)(L'a' + idx % 8)) + std::wstring(1, (wchar_t)(L'8' - idx / 8));
}

wchar_t ChessEngine::fileChar(int col) {
    return (wchar_t)(L'a' + col);
}

std::string ChessEngine::keyOf(const Board& b, int turn, int castling, int ep) {
    std::string s;
    s.reserve(80);
    static const char* letters = " PNBRQK  pnbrqk";
    for (int i = 0; i < 64; ++i) {
        int p = b[(size_t)i];
        char ch = '?';
        if (p == 0) ch = '.';
        else {
            int t = absType(p);
            char c = " PNBRQK"[t];
            ch = p > 0 ? c : (char)(c - 'A' + 'a');
        }
        (void)letters;
        s.push_back(ch);
    }
    s.push_back(turn == 0 ? 'w' : 'b');
    s.push_back((char)('0' + castling));
    if (ep >= 0) s.push_back((char)('a' + ep % 8));
    else s.push_back('-');
    return s;
}

int ChessEngine::kingCell(const Board& b, int side) {
    int k = side == 0 ? 6 : -6;
    for (int i = 0; i < 64; ++i) if (b[(size_t)i] == k) return i;
    return -1;
}

bool ChessEngine::attacked(const Board& b, int sq, int bySide) {
    int r = sq / 8, c = sq % 8;
    int sign = bySide == 0 ? 1 : -1;
    // pawns
    if (bySide == 0) {
        if (r + 1 < 8 && c > 0 && b[(size_t)((r + 1) * 8 + c - 1)] == 1) return true;
        if (r + 1 < 8 && c < 7 && b[(size_t)((r + 1) * 8 + c + 1)] == 1) return true;
    } else {
        if (r - 1 >= 0 && c > 0 && b[(size_t)((r - 1) * 8 + c - 1)] == -1) return true;
        if (r - 1 >= 0 && c < 7 && b[(size_t)((r - 1) * 8 + c + 1)] == -1) return true;
    }
    // knights
    for (int k = 0; k < 8; ++k) {
        int nr = r + kKnightDr[k], nc = c + kKnightDc[k];
        if (inside(nr, nc) && b[(size_t)(nr * 8 + nc)] == sign * 2) return true;
    }
    // king
    for (int k = 0; k < 8; ++k) {
        int nr = r + kKingDr[k], nc = c + kKingDc[k];
        if (inside(nr, nc) && b[(size_t)(nr * 8 + nc)] == sign * 6) return true;
    }
    // rook / queen
    for (int k = 0; k < 4; ++k) {
        int nr = r + kRookDr[k], nc = c + kRookDc[k];
        while (inside(nr, nc) && b[(size_t)(nr * 8 + nc)] == 0) { nr += kRookDr[k]; nc += kRookDc[k]; }
        if (inside(nr, nc)) {
            int p = b[(size_t)(nr * 8 + nc)];
            if (p == sign * 4 || p == sign * 5) return true;
        }
    }
    // bishop / queen
    for (int k = 0; k < 4; ++k) {
        int nr = r + kBishopDr[k], nc = c + kBishopDc[k];
        while (inside(nr, nc) && b[(size_t)(nr * 8 + nc)] == 0) { nr += kBishopDr[k]; nc += kBishopDc[k]; }
        if (inside(nr, nc)) {
            int p = b[(size_t)(nr * 8 + nc)];
            if (p == sign * 3 || p == sign * 5) return true;
        }
    }
    return false;
}

bool ChessEngine::inCheckBoard(const Board& b, int side) {
    int k = kingCell(b, side);
    if (k < 0) return true;
    return attacked(b, k, 1 - side);
}

void ChessEngine::generatePseudo(const Board& b, int side, int castling, int ep, std::vector<Move>& out) {
    out.clear();
    const int sign = side == 0 ? 1 : -1;
    for (int idx = 0; idx < 64; ++idx) {
        int p = b[(size_t)idx];
        if (sideOf(p) != side) continue;
        int r = idx / 8, c = idx % 8;
        int t = typeOf(p);
        auto add = [&](int nr, int nc, int promo) {
            if (!inside(nr, nc)) return;
            int ni = nr * 8 + nc;
            int q = b[(size_t)ni];
            if (q != 0) {
                if (sideOf(q) == side) return;
                if (typeOf(q) == 6) return; // never generate king captures
            }
            out.push_back(Move{idx, ni, promo, false});
        };
        if (t == 1) { // pawn
            int dir = side == 0 ? -1 : 1;
            int startRow = side == 0 ? 6 : 1;
            int promoRow = side == 0 ? 0 : 7;
            int nr = r + dir;
            if (inside(nr, c) && b[(size_t)(nr * 8 + c)] == 0) {
                if (nr == promoRow) {
                    static const int promos[4] = {5, 4, 3, 2};
                    for (int pr : promos) out.push_back(Move{idx, nr * 8 + c, pr, false});
                } else {
                    out.push_back(Move{idx, nr * 8 + c, 0, false});
                }
                if (r == startRow && b[(size_t)((r + 2 * dir) * 8 + c)] == 0) {
                    out.push_back(Move{idx, (r + 2 * dir) * 8 + c, 0, false});
                }
            }
            for (int dc = -1; dc <= 1; dc += 2) {
                int nc = c + dc;
                if (!inside(nr, nc)) continue;
                int ni = nr * 8 + nc;
                int q = b[(size_t)ni];
                if (q != 0) {
                    if (sideOf(q) == side || typeOf(q) == 6) continue;
                    if (nr == promoRow) {
                        static const int promos[4] = {5, 4, 3, 2};
                        for (int pr : promos) out.push_back(Move{idx, ni, pr, false});
                    } else {
                        out.push_back(Move{idx, ni, 0, false});
                    }
                } else if (ni == ep) {
                    int capSq = ni + (side == 0 ? 8 : -8);
                    if (inside(capSq / 8, capSq % 8) && b[(size_t)capSq] == -sign) {
                        out.push_back(Move{idx, ni, 0, false});
                    }
                }
            }
        } else if (t == 2) { // knight
            for (int k = 0; k < 8; ++k) add(r + kKnightDr[k], c + kKnightDc[k], 0);
        } else if (t == 3 || t == 4 || t == 5) { // bishop / rook / queen
            const int (*dr)[2] = nullptr; // unused
            (void)dr;
            if (t == 3 || t == 5) {
                for (int k = 0; k < 4; ++k) {
                    int nr = r + kBishopDr[k], nc = c + kBishopDc[k];
                    while (inside(nr, nc)) {
                        int ni = nr * 8 + nc;
                        if (b[(size_t)ni] == 0) {
                            out.push_back(Move{idx, ni, 0, false});
                        } else {
                            if (sideOf(b[(size_t)ni]) != side && typeOf(b[(size_t)ni]) != 6) out.push_back(Move{idx, ni, 0, false});
                            break;
                        }
                        nr += kBishopDr[k]; nc += kBishopDc[k];
                    }
                }
            }
            if (t == 4 || t == 5) {
                for (int k = 0; k < 4; ++k) {
                    int nr = r + kRookDr[k], nc = c + kRookDc[k];
                    while (inside(nr, nc)) {
                        int ni = nr * 8 + nc;
                        if (b[(size_t)ni] == 0) {
                            out.push_back(Move{idx, ni, 0, false});
                        } else {
                            if (sideOf(b[(size_t)ni]) != side && typeOf(b[(size_t)ni]) != 6) out.push_back(Move{idx, ni, 0, false});
                            break;
                        }
                        nr += kRookDr[k]; nc += kRookDc[k];
                    }
                }
            }
        } else if (t == 6) { // king
            for (int k = 0; k < 8; ++k) add(r + kKingDr[k], c + kKingDc[k], 0);
            if (side == 0 && idx == 60) {
                if ((castling & 1) && b[63] == 4 && b[61] == 0 && b[62] == 0 &&
                    !attacked(b, 60, 1) && !attacked(b, 61, 1) && !attacked(b, 62, 1)) {
                    out.push_back(Move{60, 62, 0, false});
                }
                if ((castling & 2) && b[56] == 4 && b[57] == 0 && b[58] == 0 && b[59] == 0 &&
                    !attacked(b, 60, 1) && !attacked(b, 59, 1) && !attacked(b, 58, 1)) {
                    out.push_back(Move{60, 58, 0, false});
                }
            } else if (side == 1 && idx == 4) {
                if ((castling & 4) && b[7] == -4 && b[5] == 0 && b[6] == 0 &&
                    !attacked(b, 4, 0) && !attacked(b, 5, 0) && !attacked(b, 6, 0)) {
                    out.push_back(Move{4, 6, 0, false});
                }
                if ((castling & 8) && b[0] == -4 && b[1] == 0 && b[2] == 0 && b[3] == 0 &&
                    !attacked(b, 4, 0) && !attacked(b, 3, 0) && !attacked(b, 2, 0)) {
                    out.push_back(Move{4, 2, 0, false});
                }
            }
        }
    }
}

void ChessEngine::makeMove(Board& b, int side, Move m, int& castling, int& ep, int& half, int& full, Undo& u) {
    u.castling = castling;
    u.ep = ep;
    u.half = half;
    u.full = full;
    int p = b[(size_t)m.from];
    int fr = m.from / 8, fc = m.from % 8, tr = m.to / 8, tc = m.to % 8;
    bool isPawn = typeOf(p) == 1;
    bool isKing = typeOf(p) == 6;
    bool epCap = isPawn && fc != tc && b[(size_t)m.to] == 0 && m.to == ep;
    int capSq = epCap ? m.to + (side == 0 ? 8 : -8) : m.to;
    u.moved = (int8_t)p;
    u.captured = b[(size_t)capSq];
    u.capturedSq = capSq;
    bool isCapture = u.captured != 0;
    if (epCap) b[(size_t)capSq] = 0;
    b[(size_t)m.from] = 0;
    b[(size_t)m.to] = (int8_t)p;
    if (isPawn && (tr == 0 || tr == 7)) {
        int promo = (m.promo >= 2 && m.promo <= 5) ? m.promo : 5;
        b[(size_t)m.to] = (int8_t)((side == 0 ? 1 : -1) * promo);
    }
    if (isKing && std::abs(m.to - m.from) == 2) {
        if (side == 0) {
            if (m.to == 62) { b[63] = 0; b[61] = 4; }
            else if (m.to == 58) { b[56] = 0; b[59] = 4; }
        } else {
            if (m.to == 6) { b[7] = 0; b[5] = -4; }
            else if (m.to == 2) { b[0] = 0; b[3] = -4; }
        }
    }
    int cr = castling;
    if (isKing) cr &= side == 0 ? ~3 : ~12;
    if (m.from == 63 || capSq == 63) cr &= ~1;
    if (m.from == 56 || capSq == 56) cr &= ~2;
    if (m.from == 7 || capSq == 7) cr &= ~4;
    if (m.from == 0 || capSq == 0) cr &= ~8;
    castling = cr;
    ep = -1;
    if (isPawn && std::abs(m.to - m.from) == 16) ep = (m.from + m.to) / 2;
    if (isPawn || isCapture) half = 0; else ++half;
    if (side == 1) ++full;
    u.capturedSq = capSq;
    (void)fr;
}

void ChessEngine::unmakeMove(Board& b, int side, Move m, int& castling, int& ep, int& half, int& full, const Undo& u) {
    b[(size_t)m.from] = u.moved;
    b[(size_t)m.to] = 0;
    b[(size_t)u.capturedSq] = u.captured;
    int p = u.moved;
    if (typeOf(p) == 6 && std::abs(m.to - m.from) == 2) {
        if (side == 0) {
            if (m.to == 62) { b[63] = 4; b[61] = 0; }
            else if (m.to == 58) { b[56] = 4; b[59] = 0; }
        } else {
            if (m.to == 6) { b[7] = -4; b[5] = 0; }
            else if (m.to == 2) { b[0] = -4; b[3] = 0; }
        }
    }
    castling = u.castling;
    ep = u.ep;
    half = u.half;
    full = u.full;
}

void ChessEngine::generateLegal(const Board& b, int side, int castling, int ep, std::vector<Move>& out) {
    std::vector<Move> pseudo;
    generatePseudo(b, side, castling, ep, pseudo);
    out.clear();
    Board work = b;
    int cr = castling, e = ep, h = 0, f = 1;
    for (const Move& m : pseudo) {
        Undo u;
        makeMove(work, side, m, cr, e, h, f, u);
        if (!inCheckBoard(work, side)) out.push_back(m);
        unmakeMove(work, side, m, cr, e, h, f, u);
    }
}

bool ChessEngine::insufficientMaterial(const Board& b) {
    int knights = 0, bishops = 0;
    bool bishopColor[2] = {false, false};
    for (int i = 0; i < 64; ++i) {
        int p = b[(size_t)i];
        if (p == 0) continue;
        int t = typeOf(p);
        if (t == 1 || t == 4 || t == 5) return false;
        if (t == 2) ++knights;
        if (t == 3) {
            ++bishops;
            bishopColor[((i / 8) + (i % 8)) & 1] = true;
        }
    }
    if (knights + bishops <= 1) return true;
    if (knights == 0 && !(bishopColor[0] && bishopColor[1])) return true;
    return false;
}

void ChessEngine::newGame() {
    board_.fill(0);
    static const int back[8] = {4, 2, 3, 5, 6, 3, 2, 4};
    for (int c = 0; c < 8; ++c) {
        board_[(size_t)c] = (int8_t)(-back[c]);
        board_[(size_t)(8 + c)] = -1;
        board_[(size_t)(48 + c)] = 1;
        board_[(size_t)(56 + c)] = (int8_t)back[c];
    }
    turn_ = 0;
    castling_ = 15;
    ep_ = -1;
    halfmove_ = 0;
    fullmove_ = 1;
    capturesByHuman_ = capturesByAI_ = 0;
    keys_.clear();
    keys_.push_back(keyOf(board_, turn_, castling_, ep_));
    snaps_.clear();
    history_.clear();
    over_ = false;
    result_ = GameResult::Ongoing;
    reason_.clear();
}

bool ChessEngine::canSelect(int cell) const {
    return !over_ && turn_ == 0 && cell >= 0 && cell < CELLS && board_[(size_t)cell] > 0;
}

std::vector<int> ChessEngine::targets(int from) const {
    std::vector<int> out;
    if (!canSelect(from)) return out;
    std::vector<Move> legal;
    generateLegal(board_, 0, castling_, ep_, legal);
    bool seen[CELLS] = {};
    for (const Move& m : legal) {
        if (m.from == from && !seen[m.to]) { seen[m.to] = true; out.push_back(m.to); }
    }
    return out;
}

int ChessEngine::checkedKingCell() const {
    if (inCheckBoard(board_, turn_)) return kingCell(board_, turn_);
    return -1;
}

bool ChessEngine::needsPromotion(int from, int to) const {
    if (from < 0 || from >= CELLS || to < 0 || to >= CELLS) return false;
    return board_[(size_t)from] == 1 && to / 8 == 0;
}

std::wstring ChessEngine::sanBase(bool human, Move m) const {
    (void)human;
    int p = board_[(size_t)m.from];
    int t = typeOf(p);
    int fr = m.from / 8, fc = m.from % 8;
    std::wstring s;
    if (t == 6 && std::abs(m.to - m.from) == 2) {
        return m.to > m.from ? L"O-O" : L"O-O-O";
    }
    static const wchar_t letters[7] = {L' ', L' ', L'N', L'B', L'R', L'Q', L'K'};
    bool capture = board_[(size_t)m.to] != 0;
    if (t == 1) {
        if (capture || (fc != m.to % 8 && board_[(size_t)m.to] == 0 && m.to == ep_)) {
            if (m.to % 8 != fc) s += fileChar(fc);
            s += L"x";
        }
        s += squareName(m.to);
        if (m.promo != 0) {
            s += L"=";
            s += letters[m.promo];
        }
        return s;
    }
    s += letters[t];
    std::vector<Move> legal;
    generateLegal(board_, turn_, castling_, ep_, legal);
    bool anyOther = false;
    bool sameFile = false, sameRank = false;
    for (const Move& o : legal) {
        if (o.from == m.from || o.to != m.to) continue;
        if (typeOf(board_[(size_t)o.from]) != t) continue;
        anyOther = true;
        if (o.from % 8 == fc) sameFile = true;
        if (o.from / 8 == fr) sameRank = true;
    }
    if (anyOther) {
        if (!sameFile) s += fileChar(fc);
        else if (!sameRank) s += (wchar_t)(L'8' - fr);
        else { s += fileChar(fc); s += (wchar_t)(L'8' - fr); }
    }
    if (capture) s += L"x";
    s += squareName(m.to);
    return s;
}

bool ChessEngine::applyReal(bool human, Move m) {
    int mover = sideOf(board_[(size_t)m.from]);
    std::wstring text = sanBase(human, m);
    Undo u;
    makeMove(board_, mover, m, castling_, ep_, halfmove_, fullmove_, u);
    if (u.captured != 0) {
        if (mover == 0) ++capturesByHuman_; else ++capturesByAI_;
    }
    turn_ = 1 - turn_;
    keys_.push_back(keyOf(board_, turn_, castling_, ep_));
    std::vector<Move> next;
    generateLegal(board_, turn_, castling_, ep_, next);
    bool chk = inCheckBoard(board_, turn_);
    if (next.empty()) {
        over_ = true;
        if (chk) {
            result_ = turn_ == 0 ? GameResult::AIWin : GameResult::HumanWin;
            reason_ = L"将死";
            text += L"#";
        } else {
            result_ = GameResult::Draw;
            reason_ = L"逼和（无子可动）";
        }
    } else if (insufficientMaterial(board_)) {
        over_ = true;
        result_ = GameResult::Draw;
        reason_ = L"子力不足，和棋";
    } else if (halfmove_ >= 100) {
        over_ = true;
        result_ = GameResult::Draw;
        reason_ = L"50 回合规则，和棋";
    } else {
        int count = 0;
        for (const auto& k : keys_) if (k == keys_.back()) ++count;
        if (count >= 3) {
            over_ = true;
            result_ = GameResult::Draw;
            reason_ = L"三次重复局面，和棋";
        } else if (chk) {
            text += L"+";
        }
    }
    history_.push_back({human, m, text});
    return true;
}

bool ChessEngine::playHuman(Move m) {
    if (over_ || turn_ != 0) return false;
    if (m.from < 0 || m.from >= CELLS || m.to < 0 || m.to >= CELLS) return false;
    if (needsPromotion(m.from, m.to) && m.promo == 0) m.promo = 5;
    std::vector<Move> legal;
    generateLegal(board_, 0, castling_, ep_, legal);
    Move chosen{-1, -1, 0, false};
    for (const Move& x : legal) {
        if (x.from == m.from && x.to == m.to) {
            if (x.promo != 0) {
                if (x.promo == m.promo) { chosen = x; break; }
            } else {
                chosen = x;
                break;
            }
        }
    }
    if (chosen.from < 0) return false;
    Snap snap;
    snap.board = board_;
    snap.turn = turn_;
    snap.castling = castling_;
    snap.ep = ep_;
    snap.half = halfmove_;
    snap.full = fullmove_;
    snap.captures[0] = capturesByHuman_;
    snap.captures[1] = capturesByAI_;
    snap.keys = keys_;
    snaps_.push_back(std::move(snap));
    return applyReal(true, chosen);
}

bool ChessEngine::playAI(Move m) {
    if (over_ || turn_ != 1) return false;
    std::vector<Move> legal;
    generateLegal(board_, 1, castling_, ep_, legal);
    Move chosen{-1, -1, 0, false};
    for (const Move& x : legal) {
        if (x.from == m.from && x.to == m.to) {
            if (x.promo != 0 && m.promo != 0 && x.promo != m.promo) continue;
            chosen = x;
            break;
        }
    }
    if (chosen.from < 0) return false;
    Snap snap;
    snap.board = board_;
    snap.turn = turn_;
    snap.castling = castling_;
    snap.ep = ep_;
    snap.half = halfmove_;
    snap.full = fullmove_;
    snap.captures[0] = capturesByHuman_;
    snap.captures[1] = capturesByAI_;
    snap.keys = keys_;
    snaps_.push_back(std::move(snap));
    return applyReal(false, chosen);
}

bool ChessEngine::undo() {
    if (history_.empty()) return false;
    while (!history_.empty()) {
        Snap snap = std::move(snaps_.back());
        snaps_.pop_back();
        board_ = snap.board;
        turn_ = snap.turn;
        castling_ = snap.castling;
        ep_ = snap.ep;
        halfmove_ = snap.half;
        fullmove_ = snap.full;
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

std::wstring ChessEngine::statusLine() const {
    if (over_) return resultHeadline(result_) + L" · " + reason_;
    if (humanTurn()) return inCheckBoard(board_, 0) ? L"你被将军，请应将" : L"轮到你走棋";
    return L"电脑思考中…";
}

std::vector<std::wstring> ChessEngine::infoLines() const {
    std::vector<std::wstring> lines;
    lines.push_back(L"吃子：你 " + std::to_wstring(capturesByHuman_) + L" · 电脑 " + std::to_wstring(capturesByAI_));
    lines.push_back(L"规则：易位 · 过路兵 · 升变 · 50 回合");
    if (inCheckBoard(board_, 0) && turn_ == 0 && !over_) lines.push_back(L"提示：白王正被将军");
    return lines;
}

void ChessEngine::orderMoves(const Board& b, std::vector<Move>& moves) const {
    auto score = [&](const Move& m) {
        int s = 0;
        int victim = b[(size_t)m.to];
        if (victim != 0) s += 1000 + kVal[typeOf(victim) - 1] - kVal[typeOf(b[(size_t)m.from]) - 1] / 10;
        if (m.promo != 0) s += 800 + kVal[m.promo - 1];
        return s;
    };
    std::stable_sort(moves.begin(), moves.end(), [&](const Move& a, const Move& c) { return score(a) > score(c); });
}

int ChessEngine::evaluateWhite(const Board& b) const {
    int score = 0;
    int nonPawnMaterial = 0;
    int whiteBishops = 0, blackBishops = 0;
    for (int i = 0; i < 64; ++i) {
        int p = b[(size_t)i];
        if (p == 0) continue;
        int t = typeOf(p);
        int side = sideOf(p);
        int sq = side == 0 ? i : 63 - i;
        int v = 0;
        if (t >= 2 && t <= 5) nonPawnMaterial += kVal[t - 1];
        switch (t) {
        case 1: v = kVal[0] + kPawnPst[sq]; break;
        case 2: v = kVal[1] + kKnightPst[sq]; break;
        case 3: v = kVal[2] + kBishopPst[sq]; break;
        case 4: v = kVal[3] + kRookPst[sq]; break;
        case 5: v = kVal[4] + kQueenPst[sq]; break;
        case 6: v = 0; break;
        default: break;
        }
        if (t == 3) { if (side == 0) ++whiteBishops; else ++blackBishops; }
        score += side == 0 ? v : -v;
    }
    bool endgame = nonPawnMaterial <= 2400;
    for (int i = 0; i < 64; ++i) {
        int p = b[(size_t)i];
        if (p == 0 || typeOf(p) != 6) continue;
        int side = sideOf(p);
        int sq = side == 0 ? i : 63 - i;
        int v = endgame ? kKingEndPst[sq] : kKingMidPst[sq];
        score += side == 0 ? v : -v;
    }
    if (whiteBishops >= 2) score += 25;
    if (blackBishops >= 2) score -= 25;
    return score;
}

int ChessEngine::evalForTurn(const Board& b, int side) const {
    int s = evaluateWhite(b);
    return side == 0 ? s : -s;
}

int ChessEngine::quiesce(Board& b, int side, int alpha, int beta, int ply, int qdepth) {
    if ((++searchNodes_ & 1023u) == 0 && std::chrono::steady_clock::now() >= searchDeadline_) searchStop_ = true;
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
    generateLegal(b, side, sCastling_, sEp_, moves);
    if (moves.empty()) return chk ? -MATE_SCORE + ply : 0;
    std::vector<Move> filtered;
    for (const Move& m : moves) {
        if (chk || b[(size_t)m.to] != 0 || m.promo != 0) filtered.push_back(m);
    }
    if (filtered.empty()) return chk ? stand : alpha;
    orderMoves(b, filtered);
    for (const Move& m : filtered) {
        Undo u;
        makeMove(b, side, m, sCastling_, sEp_, sHalf_, sFull_, u);
        int v = -quiesce(b, 1 - side, -beta, -alpha, ply + 1, qdepth - 1);
        unmakeMove(b, side, m, sCastling_, sEp_, sHalf_, sFull_, u);
        if (searchStop_) return 0;
        if (v >= beta) return beta;
        if (v > alpha) alpha = v;
    }
    return alpha;
}

int ChessEngine::negamax(Board& b, int side, int depth, int alpha, int beta, int ply) {
    if ((++searchNodes_ & 1023u) == 0 && std::chrono::steady_clock::now() >= searchDeadline_) searchStop_ = true;
    if (searchStop_) return 0;
    std::vector<Move> moves;
    generateLegal(b, side, sCastling_, sEp_, moves);
    if (moves.empty()) return inCheckBoard(b, side) ? -MATE_SCORE + ply : 0;
    if (depth <= 0) return quiesce(b, side, alpha, beta, ply, 4);
    orderMoves(b, moves);
    int best = -INF_SCORE;
    for (const Move& m : moves) {
        Undo u;
        makeMove(b, side, m, sCastling_, sEp_, sHalf_, sFull_, u);
        int v = -negamax(b, 1 - side, depth - 1, -beta, -alpha, ply + 1);
        unmakeMove(b, side, m, sCastling_, sEp_, sHalf_, sFull_, u);
        if (searchStop_) return 0;
        if (v > best) best = v;
        if (v > alpha) alpha = v;
        if (alpha >= beta) break;
    }
    return best;
}

Move ChessEngine::findSearchMove() {
    Move invalid{-1, -1, 0, false};
    if (over_ || turn_ != 1) return invalid;
    std::vector<Move> rootMoves;
    generateLegal(board_, 1, castling_, ep_, rootMoves);
    if (rootMoves.empty()) return invalid;
    orderMoves(board_, rootMoves);
    Move best = rootMoves.front();
    if (rootMoves.size() == 1) return best;

    Board b = board_;
    sCastling_ = castling_;
    sEp_ = ep_;
    sHalf_ = halfmove_;
    sFull_ = fullmove_;
    searchNodes_ = 0;
    searchStop_ = false;
    int searchMs = 900, maxDepth = 6;
    if (difficulty_ == AiDifficulty::Easy) { searchMs = 250; maxDepth = 2; }
    else if (difficulty_ == AiDifficulty::Hard) { searchMs = 1600; maxDepth = 7; }
    searchDeadline_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(searchMs);

    for (int depth = 1; depth <= maxDepth; ++depth) {
        std::vector<Move> ordered = rootMoves;
        for (size_t i = 0; i < ordered.size(); ++i) {
            if (ordered[i].from == best.from && ordered[i].to == best.to && ordered[i].promo == best.promo) {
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
            Undo u;
            makeMove(b, 1, m, sCastling_, sEp_, sHalf_, sFull_, u);
            int v = -negamax(b, 0, depth - 1, -beta, -alpha, 1);
            unmakeMove(b, 1, m, sCastling_, sEp_, sHalf_, sFull_, u);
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

Move ChessEngine::chooseAI() {
    return findSearchMove();
}
