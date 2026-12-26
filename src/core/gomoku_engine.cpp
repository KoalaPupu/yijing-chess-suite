#include "gomoku_engine.h"
#include "../util.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace {

constexpr double kWinScore = 10000000.0;
constexpr double kOpenFour = 250000.0;
constexpr double kFour = 25000.0;
constexpr double kOpenThree = 9000.0;
constexpr double kClosedThree = 900.0;
constexpr double kOpenTwo = 350.0;
constexpr double kClosedTwo = 70.0;
constexpr double kSingle = 12.0;

// The four axes examined from a point: vertical, horizontal, and both diagonals.
constexpr int kAxisDr[4] = {1, 0, 1, 1};
constexpr int kAxisDc[4] = {0, 1, 1, -1};

// All five-cell windows containing idx, for broken-three / broken-four detection.
constexpr int kWindowStart[5] = {-4, -3, -2, -1, 0};

} // namespace

GomokuEngine::GomokuEngine() : GameEngine(GameType::Gomoku) {
    rng_.seed((uint32_t)std::chrono::high_resolution_clock::now().time_since_epoch().count() ^ (uint32_t)(uintptr_t)this);
    newGame();
}

bool GomokuEngine::inside(int r, int c) {
    return r >= 0 && r < N && c >= 0 && c < N;
}

int GomokuEngine::pieceAt(int cell) const {
    if (cell < 0 || cell >= CELLS) return 0;
    return board_[(size_t)cell];
}

std::wstring GomokuEngine::coordName(int idx) {
    static const wchar_t letters[N + 1] = L"ABCDEFGHIJKLMNO";
    int r = idx / N, c = idx % N;
    return std::wstring(1, letters[c]) + std::to_wstring(N - r);
}

std::vector<int> GomokuEngine::findWinningLine(const Board& b, int idx, int color) {
    std::vector<int> line;
    if (!inside(idx / N, idx % N) || b[(size_t)idx] != color) return line;
    bool seen[CELLS] = {};
    int r0 = idx / N, c0 = idx % N;
    for (int d = 0; d < 4; ++d) {
        int dr = kAxisDr[d], dc = kAxisDc[d];
        std::vector<int> cells;
        cells.push_back(idx);
        for (int sign = -1; sign <= 1; sign += 2) {
            int r = r0 + sign * dr, c = c0 + sign * dc;
            while (inside(r, c) && b[(size_t)(r * N + c)] == color) {
                cells.push_back(r * N + c);
                r += sign * dr;
                c += sign * dc;
            }
        }
        if (cells.size() >= 5) {
            for (int cell : cells) {
                if (!seen[cell]) {
                    seen[cell] = true;
                    line.push_back(cell);
                }
            }
        }
    }
    return line;
}

std::vector<int> GomokuEngine::neighbours(const Board& b) {
    std::vector<int> out;
    bool any = false;
    for (int i = 0; i < CELLS; ++i) {
        if (b[(size_t)i] == 0) continue;
        any = true;
        int r = i / N, c = i % N;
        for (int rr = std::max(0, r - 2); rr <= std::min(N - 1, r + 2); ++rr) {
            for (int cc = std::max(0, c - 2); cc <= std::min(N - 1, c + 2); ++cc) {
                int ni = rr * N + cc;
                if (b[(size_t)ni] == 0) out.push_back(ni);
            }
        }
    }
    if (!any) {
        out.push_back((N / 2) * N + N / 2);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

// Heuristic value of placing a stone of `color` at idx. A return value >= kWinScore means an immediate five.
double GomokuEngine::evaluatePoint(const Board& b, int idx, int color) const {
    if (b[(size_t)idx] != 0) return 0.0;
    int r0 = idx / N, c0 = idx % N;
    double total = 0.0;
    for (int d = 0; d < 4; ++d) {
        int dr = kAxisDr[d], dc = kAxisDc[d];

        int plus = 0, minus = 0;
        while (inside(r0 + (plus + 1) * dr, c0 + (plus + 1) * dc) && b[(size_t)((r0 + (plus + 1) * dr) * N + (c0 + (plus + 1) * dc))] == color) ++plus;
        while (inside(r0 - (minus + 1) * dr, c0 - (minus + 1) * dc) && b[(size_t)((r0 - (minus + 1) * dr) * N + (c0 - (minus + 1) * dc))] == color) ++minus;
        int len = 1 + plus + minus;

        int pr = r0 + (plus + 1) * dr, pc = c0 + (plus + 1) * dc;
        int mr = r0 - (minus + 1) * dr, mc = c0 - (minus + 1) * dc;
        int openEnds = 0;
        if (inside(pr, pc) && b[(size_t)(pr * N + pc)] == 0) ++openEnds;
        if (inside(mr, mc) && b[(size_t)(mr * N + mc)] == 0) ++openEnds;

        if (len >= 5) return kWinScore;
        if (len == 4) total += (openEnds == 2 ? kOpenFour : (openEnds == 1 ? kFour : 0.0));
        else if (len == 3) total += (openEnds == 2 ? kOpenThree : (openEnds == 1 ? kClosedThree : 0.0));
        else if (len == 2) total += (openEnds == 2 ? kOpenTwo : (openEnds == 1 ? kClosedTwo : 0.0));
        else total += openEnds == 2 ? kSingle : (openEnds == 1 ? 3.0 : 0.0);

        // Broken patterns such as XX_XX, X_XXX and X_XX are visible in five-cell windows.
        for (int start : kWindowStart) {
            int own = 0;
            bool ok = true;
            for (int k = 0; k < 5; ++k) {
                int r = r0 + (start + k) * dr, c = c0 + (start + k) * dc;
                if (!inside(r, c)) { ok = false; break; }
                if (r == r0 && c == c0) {
                    // The candidate point itself counts as our stone.
                    ++own;
                    continue;
                }
                int v = b[(size_t)(r * N + c)];
                if (v == color) ++own;
                else if (v != 0) { ok = false; break; }
            }
            if (!ok) continue;
            if (own == 4) total += 12000.0;
            else if (own == 3) total += 300.0;
            else if (own == 2) total += 18.0;
        }
    }
    return total;
}

std::vector<int> GomokuEngine::targets(int from) const {
    (void)from;
    return {};
}

bool GomokuEngine::canSelect(int cell) const {
    (void)cell;
    return false;
}

std::vector<int> GomokuEngine::placements() const {
    std::vector<int> out;
    if (over_) return out;
    for (int i = 0; i < CELLS; ++i) if (board_[(size_t)i] == 0) out.push_back(i);
    return out;
}

void GomokuEngine::newGame() {
    board_.fill(0);
    turn_ = BLACK;
    winningLine_.clear();
    snaps_.clear();
    history_.clear();
    over_ = false;
    result_ = GameResult::Ongoing;
    reason_.clear();
}

bool GomokuEngine::commit(bool human, int idx) {
    const int color = human ? BLACK : WHITE;
    if (over_ || turn_ != color || idx < 0 || idx >= CELLS || board_[(size_t)idx] != 0) return false;
    Snap snap;
    snap.board = board_;
    snap.turn = turn_;
    snap.winningLine = winningLine_;
    snaps_.push_back(std::move(snap));
    board_[(size_t)idx] = (int8_t)color;
    turn_ = color == BLACK ? WHITE : BLACK;
    winningLine_ = findWinningLine(board_, idx, color);
    if (!winningLine_.empty()) {
        over_ = true;
        result_ = human ? GameResult::HumanWin : GameResult::AIWin;
        reason_ = L"五子连珠";
    } else {
        bool full = true;
        for (int i = 0; i < CELLS; ++i) if (board_[(size_t)i] == 0) { full = false; break; }
        if (full) {
            over_ = true;
            result_ = GameResult::Draw;
            reason_ = L"棋盘已满，和棋";
        }
    }
    history_.push_back({human, Move{idx, idx, 0, false}, coordName(idx)});
    return true;
}

bool GomokuEngine::playHuman(Move m) {
    if (over_ || turn_ != BLACK) return false;
    return commit(true, m.to);
}

bool GomokuEngine::playAI(Move m) {
    if (over_ || turn_ != WHITE) return false;
    return commit(false, m.to);
}

bool GomokuEngine::undo() {
    if (history_.empty()) return false;
    while (!history_.empty()) {
        Snap snap = std::move(snaps_.back());
        snaps_.pop_back();
        board_ = snap.board;
        turn_ = snap.turn;
        winningLine_ = std::move(snap.winningLine);
        bool wasHuman = history_.back().human;
        history_.pop_back();
        over_ = false;
        result_ = GameResult::Ongoing;
        reason_.clear();
        if (wasHuman) break;
    }
    return true;
}

Move GomokuEngine::chooseAI() {
    Move invalid{-1, -1, 0, false};
    if (over_ || turn_ != WHITE) return invalid;
    std::vector<int> cand = neighbours(board_);
    if (cand.empty()) return invalid;

    // 1) Win immediately when possible.
    for (int idx : cand) {
        if (evaluatePoint(board_, idx, WHITE) >= kWinScore) return Move{idx, idx, 0, false};
    }
    // 2) Block an immediate five by the human.
    std::vector<int> blocks;
    for (int idx : cand) {
        if (evaluatePoint(board_, idx, BLACK) >= kWinScore) blocks.push_back(idx);
    }
    if (!blocks.empty()) {
        if (blocks.size() == 1) return Move{blocks[0], blocks[0], 0, false};
        double best = -1.0;
        int bestIdx = blocks[0];
        for (int idx : blocks) {
            double v = evaluatePoint(board_, idx, WHITE);
            if (v > best) { best = v; bestIdx = idx; }
        }
        return Move{bestIdx, bestIdx, 0, false};
    }

    double defenseWeight = 0.95;
    if (difficulty_ == AiDifficulty::Easy) defenseWeight = 0.55;
    else if (difficulty_ == AiDifficulty::Hard) defenseWeight = 1.15;

    struct Scored { double score; int idx; };
    std::vector<Scored> scored;
    scored.reserve(cand.size());
    for (int idx : cand) {
        double attack = evaluatePoint(board_, idx, WHITE);
        double defense = evaluatePoint(board_, idx, BLACK);
        double s = attack + defenseWeight * defense;
        if (difficulty_ == AiDifficulty::Easy) s += (double)(rng_() % 9000);
        scored.push_back({s, idx});
    }
    std::sort(scored.begin(), scored.end(), [](const Scored& a, const Scored& b) { return a.score > b.score; });

    if (difficulty_ == AiDifficulty::Easy) {
        int topN = std::min<int>(4, (int)scored.size());
        int pick = (int)(rng_() % (uint32_t)topN);
        return Move{scored[(size_t)pick].idx, scored[(size_t)pick].idx, 0, false};
    }

    int chosen = scored.front().idx;
    if (difficulty_ == AiDifficulty::Hard) {
        // Look one move ahead: avoid a move that leaves the human an unstoppable four.
        double bestAdjusted = -1e100;
        int topK = std::min<int>(10, (int)scored.size());
        for (int i = 0; i < topK; ++i) {
            int idx = scored[(size_t)i].idx;
            Board temp = board_;
            temp[(size_t)idx] = (int8_t)WHITE;
            std::vector<int> replies = neighbours(temp);
            double humanBest = 0.0;
            for (int rc : replies) humanBest = std::max(humanBest, evaluatePoint(temp, rc, BLACK));
            double adjusted = scored[(size_t)i].score - humanBest * 0.55;
            if (adjusted > bestAdjusted) {
                bestAdjusted = adjusted;
                chosen = idx;
            }
        }
    }
    return Move{chosen, chosen, 0, false};
}

std::wstring GomokuEngine::statusLine() const {
    if (over_) return resultHeadline(result_) + L" · " + reason_;
    if (humanTurn()) return L"轮到你落子";
    return L"电脑思考中…";
}

std::vector<std::wstring> GomokuEngine::infoLines() const {
    std::vector<std::wstring> lines;
    lines.push_back(L"自由五子棋 · 你执黑先行");
    lines.push_back(L"横、竖、斜任意方向五子连珠即胜（长连亦胜）");
    if (over_) lines.push_back(L"总手数：" + std::to_wstring(history_.size()));
    return lines;
}
