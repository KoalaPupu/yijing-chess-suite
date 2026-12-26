#include "go_engine.h"
#include "../util.h"

#include <chrono>
#include <cmath>
#include <algorithm>
#include <cstdint>

GoEngine::GoEngine() : GameEngine(GameType::Go) {
    rng_.seed((uint32_t)std::chrono::high_resolution_clock::now().time_since_epoch().count() ^ (uint32_t)(uintptr_t)this);
    newGame();
}

bool GoEngine::inside(int r, int c) {
    return r >= 0 && r < N && c >= 0 && c < N;
}

std::string GoEngine::keyOf(const Board& b) {
    std::string s((size_t)CELLS, '0');
    for (int i = 0; i < CELLS; ++i) s[(size_t)i] = (char)('0' + b[(size_t)i]);
    return s;
}

void GoEngine::collectGroup(const Board& b, int idx, std::vector<int>& stones, std::vector<int>* liberties) {
    stones.clear();
    if (liberties) liberties->clear();
    if (idx < 0 || idx >= CELLS || b[(size_t)idx] == 0) return;
    const int color = b[(size_t)idx];
    bool vis[CELLS] = {};
    bool libSeen[CELLS] = {};
    std::vector<int> stack;
    stack.push_back(idx);
    vis[idx] = true;
    while (!stack.empty()) {
        int cur = stack.back();
        stack.pop_back();
        stones.push_back(cur);
        int r = cur / N, c = cur % N;
        static const int dr[4] = {-1, 1, 0, 0};
        static const int dc[4] = {0, 0, -1, 1};
        for (int k = 0; k < 4; ++k) {
            int nr = r + dr[k], nc = c + dc[k];
            if (!inside(nr, nc)) continue;
            int ni = nr * N + nc;
            if (b[(size_t)ni] == 0) {
                if (liberties && !libSeen[ni]) {
                    libSeen[ni] = true;
                    liberties->push_back(ni);
                }
            } else if (b[(size_t)ni] == color && !vis[ni]) {
                vis[ni] = true;
                stack.push_back(ni);
            }
        }
    }
}

bool GoEngine::applyOnBoard(const Board& before, int color, int idx, Board& after, int& captured) {
    captured = 0;
    after = before;
    if (idx < 0 || idx >= CELLS || before[(size_t)idx] != 0) return false;
    after[(size_t)idx] = (int8_t)color;
    const int opp = other(color);
    bool seenOpp[CELLS] = {};
    static const int dr[4] = {-1, 1, 0, 0};
    static const int dc[4] = {0, 0, -1, 1};
    int r0 = idx / N, c0 = idx % N;
    for (int k = 0; k < 4; ++k) {
        int nr = r0 + dr[k], nc = c0 + dc[k];
        if (!inside(nr, nc)) continue;
        int ni = nr * N + nc;
        if (after[(size_t)ni] != opp || seenOpp[ni]) continue;
        std::vector<int> stones, libs;
        collectGroup(after, ni, stones, &libs);
        for (int s : stones) seenOpp[s] = true;
        if (libs.empty()) {
            for (int s : stones) after[(size_t)s] = 0;
            captured += (int)stones.size();
        }
    }
    std::vector<int> ownStones, ownLibs;
    collectGroup(after, idx, ownStones, &ownLibs);
    if (ownLibs.empty()) {
        after = before;
        captured = 0;
        return false;
    }
    return true;
}

int GoEngine::groupLibertyCount(const Board& b, int idx) {
    std::vector<int> stones, libs;
    collectGroup(b, idx, stones, &libs);
    return (int)libs.size();
}

int GoEngine::atariStoneCount(const Board& b, int color) {
    bool vis[CELLS] = {};
    int total = 0;
    for (int i = 0; i < CELLS; ++i) {
        if (vis[i] || b[(size_t)i] != color) continue;
        std::vector<int> stones, libs;
        collectGroup(b, i, stones, &libs);
        for (int s : stones) vis[s] = true;
        if (libs.size() == 1) total += (int)stones.size();
    }
    return total;
}

bool GoEngine::isTrueEye(const Board& b, int idx, int color) {
    if (b[(size_t)idx] != 0) return false;
    int r = idx / N, c = idx % N;
    static const int dr[4] = {-1, 1, 0, 0};
    static const int dc[4] = {0, 0, -1, 1};
    for (int k = 0; k < 4; ++k) {
        int nr = r + dr[k], nc = c + dc[k];
        if (!inside(nr, nc)) continue;
        if (b[(size_t)(nr * N + nc)] != color) return false;
    }
    static const int ddr[4] = {-1, -1, 1, 1};
    static const int ddc[4] = {-1, 1, -1, 1};
    for (int k = 0; k < 4; ++k) {
        int nr = r + ddr[k], nc = c + ddc[k];
        if (!inside(nr, nc)) continue;
        if (b[(size_t)(nr * N + nc)] == other(color)) return false;
    }
    return true;
}

void GoEngine::areaOn(const Board& b, double komi, double& black, double& white) {
    black = 0;
    white = komi;
    bool vis[CELLS] = {};
    for (int i = 0; i < CELLS; ++i) {
        if (b[(size_t)i] == BLACK) ++black;
        else if (b[(size_t)i] == WHITE) ++white;
    }
    static const int dr[4] = {-1, 1, 0, 0};
    static const int dc[4] = {0, 0, -1, 1};
    for (int i = 0; i < CELLS; ++i) {
        if (b[(size_t)i] != 0 || vis[i]) continue;
        int count = 0;
        bool touchBlack = false, touchWhite = false;
        std::vector<int> stack;
        stack.push_back(i);
        vis[i] = true;
        while (!stack.empty()) {
            int cur = stack.back();
            stack.pop_back();
            ++count;
            int r = cur / N, c = cur % N;
            for (int k = 0; k < 4; ++k) {
                int nr = r + dr[k], nc = c + dc[k];
                if (!inside(nr, nc)) continue;
                int ni = nr * N + nc;
                if (vis[ni]) continue;
                if (b[(size_t)ni] == BLACK) touchBlack = true;
                else if (b[(size_t)ni] == WHITE) touchWhite = true;
                else {
                    vis[ni] = true;
                    stack.push_back(ni);
                }
            }
        }
        if (touchBlack && !touchWhite) black += count;
        else if (touchWhite && !touchBlack) white += count;
    }
}

std::wstring GoEngine::coordName(int idx) {
    static const wchar_t letters[N + 1] = L"ABCDEFGHJKLMNOPQRST";
    int c = idx % N, r = idx / N;
    return std::wstring(1, letters[c]) + std::to_wstring(N - r);
}

bool GoEngine::legalOn(const Board& before, int color, int idx, Board& after, int& captured) const {
    if (!applyOnBoard(before, color, idx, after, captured)) return false;
    return seen_.find(keyOf(after)) == seen_.end();
}

bool GoEngine::nearExistingStone(int idx) const {
    int r = idx / N, c = idx % N;
    for (int rr = std::max(0, r - 2); rr <= std::min(N - 1, r + 2); ++rr)
        for (int cc = std::max(0, c - 2); cc <= std::min(N - 1, c + 2); ++cc)
            if (board_[(size_t)(rr * N + cc)] != 0) return true;
    return false;
}

void GoEngine::newGame() {
    board_.fill(0);
    turn_ = BLACK;
    captures_[0] = captures_[1] = captures_[2] = 0;
    prevPass_ = false;
    seen_.clear();
    seen_.insert(keyOf(board_));
    snaps_.clear();
    history_.clear();
    over_ = false;
    result_ = GameResult::Ongoing;
    reason_.clear();
}

int GoEngine::pieceAt(int cell) const {
    if (cell < 0 || cell >= CELLS) return 0;
    return board_[(size_t)cell];
}

std::vector<int> GoEngine::targets(int from) const {
    std::vector<int> out;
    if (!canSelect(from)) return out;
    for (int i = 0; i < CELLS; ++i) {
        if (board_[(size_t)i] != 0) continue;
        Board after;
        int cap = 0;
        if (legalOn(board_, BLACK, i, after, cap)) out.push_back(i);
    }
    (void)from;
    return out;
}

bool GoEngine::canSelect(int cell) const {
    return !over_ && turn_ == BLACK && cell >= 0 && cell < CELLS && board_[(size_t)cell] == BLACK;
}

std::vector<int> GoEngine::placements() const {
    std::vector<int> out;
    if (over_) return out;
    for (int i = 0; i < CELLS; ++i) {
        if (board_[(size_t)i] != 0) continue;
        Board after;
        int cap = 0;
        if (legalOn(board_, BLACK, i, after, cap)) out.push_back(i);
    }
    return out;
}

bool GoEngine::commit(bool human, Move m) {
    if (over_) return false;
    const int color = turn_;
    Snap snap;
    snap.board = board_;
    snap.turn = turn_;
    snap.captures[0] = captures_[0];
    snap.captures[1] = captures_[1];
    snap.captures[2] = captures_[2];
    snap.prevPass = prevPass_;
    snap.seen = seen_;

    bool endedByPass = false;
    std::wstring text;
    if (m.pass) {
        endedByPass = prevPass_;
        prevPass_ = true;
        text = L"停一手";
    } else {
        if (m.to < 0 || m.to >= CELLS) return false;
        Board after;
        int cap = 0;
        if (!legalOn(board_, color, m.to, after, cap)) return false;
        snaps_.push_back(snap);
        board_ = after;
        captures_[color] += cap;
        prevPass_ = false;
        seen_.insert(keyOf(board_));
        m.from = m.to;
        text = coordName(m.to);
        turn_ = other(color);
        history_.push_back({human, m, text});
        return true;
    }
    snaps_.push_back(snap);
    turn_ = other(color);
    history_.push_back({human, m, text});
    if (endedByPass) endByPasses();
    return true;
}

bool GoEngine::playHuman(Move m) {
    if (over_ || turn_ != BLACK) return false;
    return commit(true, m);
}

bool GoEngine::playAI(Move m) {
    if (over_ || turn_ != WHITE) return false;
    return commit(false, m);
}

void GoEngine::endByPasses() {
    double black = 0, white = 0;
    areaOn(board_, komi_, black, white);
    bool blackWins = black > white;
    result_ = blackWins ? GameResult::HumanWin : GameResult::AIWin;
    over_ = true;
    std::wstring diff = util::formatScore(blackWins ? (black - white) : (white - black));
    reason_ = std::wstring(L"数子：黑 ") + util::formatScore(black) + L" 目，白 " + util::formatScore(white) +
              L" 目（含贴目 " + util::formatScore(komi_) + L"），" + (blackWins ? L"黑胜 " : L"白胜 ") + diff + L" 目";
}

std::pair<double, double> GoEngine::areaScore() const {
    double b = 0, w = 0;
    areaOn(board_, komi_, b, w);
    return {b, w};
}

Move GoEngine::chooseAI() {
    Move pass{-1, -1, 0, true};
    if (over_ || turn_ != WHITE) return pass;
    // If the human just passed, finish the game when we are ahead on the board.
    if (prevPass_) {
        auto sc = areaScore();
        if (sc.second >= sc.first) return pass;
    }

    bool anyStone = false;
    for (int i = 0; i < CELLS; ++i) if (board_[(size_t)i] != 0) { anyStone = true; break; }
    if (!anyStone) {
        int c = (N / 2) * N + N / 2;
        Board after;
        int cap = 0;
        if (legalOn(board_, WHITE, c, after, cap)) return Move{c, c, 0, false};
        return pass;
    }

    const int beforeOwnAtari = atariStoneCount(board_, WHITE);
    const int beforeOppAtari = atariStoneCount(board_, BLACK);
    int stoneCount = 0;
    for (int i = 0; i < CELLS; ++i) if (board_[(size_t)i] != 0) ++stoneCount;

    // Difficulty tunes tactical sharpness and the amount of exploration.
    double capWeight = 14.0, selfAtariPenalty = 24.0, saveWeight = 6.0, pressWeight = 4.5, noiseMax = 1.1;
    if (difficulty_ == AiDifficulty::Easy) {
        capWeight = 9.0; selfAtariPenalty = 9.0; saveWeight = 2.2; pressWeight = 1.6; noiseMax = 5.0;
    } else if (difficulty_ == AiDifficulty::Hard) {
        capWeight = 15.0; selfAtariPenalty = 30.0; saveWeight = 8.0; pressWeight = 6.0; noiseMax = 0.25;
    }
    const int center = N / 2;

    double bestScore = -1e18;
    int bestIdx = -1;
    std::uniform_real_distribution<double> noise(0.0, noiseMax);

    for (int idx = 0; idx < CELLS; ++idx) {
        if (board_[(size_t)idx] != 0) continue;
        if (!nearExistingStone(idx)) continue;
        if (isTrueEye(board_, idx, WHITE)) continue; // no adjacent enemy stone can be captured through a true eye
        Board after;
        int cap = 0;
        if (!legalOn(board_, WHITE, idx, after, cap)) continue;

        int r = idx / N, c = idx % N;
        int libs = groupLibertyCount(after, idx);
        double s = cap * capWeight;
        if (cap == 0) {
            if (libs <= 1) s -= selfAtariPenalty;
            else if (libs == 2) s -= 2.0;
            else s += std::min(libs, 6) * 0.35;
        } else {
            if (libs <= 1) s -= 5.0;
            s += std::min(libs, 6) * 0.2;
        }
        int afterOwnAtari = atariStoneCount(after, WHITE);
        int afterOppAtari = atariStoneCount(after, BLACK);
        s += (beforeOwnAtari - afterOwnAtari) * saveWeight; // saving own groups in atari
        s += (afterOppAtari - beforeOppAtari) * pressWeight; // putting opponent groups in atari

        static const int dr[4] = {-1, 1, 0, 0};
        static const int dc[4] = {0, 0, -1, 1};
        for (int k = 0; k < 4; ++k) {
            int nr = r + dr[k], nc = c + dc[k];
            if (!inside(nr, nc)) continue;
            int v = board_[(size_t)(nr * N + nc)];
            if (v == WHITE) s += 0.45;
            else if (v == BLACK) s += 0.35;
        }
        // Early-game influence: prefer the centre and the third/fourth line over the first line.
        int centerDist = std::max(std::abs(center - r), std::abs(center - c));
        s += (center - centerDist) * 0.28;
        if (stoneCount < 12) s += (center - centerDist) * 0.30;
        if (r == 0 || r == N - 1 || c == 0 || c == N - 1) s -= 1.0;
        s += noise(rng_);

        if (s > bestScore) {
            bestScore = s;
            bestIdx = idx;
        }
    }
    if (bestIdx < 0) return pass;
    return Move{bestIdx, bestIdx, 0, false};
}

bool GoEngine::undo() {
    if (history_.empty()) return false;
    while (!history_.empty()) {
        Snap snap = snaps_.back();
        snaps_.pop_back();
        board_ = snap.board;
        turn_ = snap.turn;
        captures_[0] = snap.captures[0];
        captures_[1] = snap.captures[1];
        captures_[2] = snap.captures[2];
        prevPass_ = snap.prevPass;
        seen_ = std::move(snap.seen);
        bool wasHuman = history_.back().human;
        history_.pop_back();
        over_ = false;
        result_ = GameResult::Ongoing;
        reason_.clear();
        if (wasHuman) break;
    }
    return true;
}

std::wstring GoEngine::statusLine() const {
    if (over_) return resultHeadline(result_) + L" · " + reason_;
    if (humanTurn()) return L"轮到你落子";
    return L"电脑思考中…";
}

std::vector<std::wstring> GoEngine::infoLines() const {
    std::vector<std::wstring> lines;
    lines.push_back(L"提子：你 " + std::to_wstring(captures_[BLACK]) + L" · 电脑 " + std::to_wstring(captures_[WHITE]));
    lines.push_back(L"贴目：电脑 +" + util::formatScore(komi_) + L" 目");
    if (over_) {
        auto sc = areaScore();
        lines.push_back(L"数子：黑 " + util::formatScore(sc.first) + L" · 白 " + util::formatScore(sc.second));
    } else {
        lines.push_back(L"规则：数子法 · 禁止全局同形");
    }
    return lines;
}
