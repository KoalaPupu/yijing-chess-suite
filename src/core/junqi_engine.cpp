#include "junqi_engine.h"
#include "../util.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace {

constexpr bool isInside(int r, int c) { return r >= 0 && r < 12 && c >= 0 && c < 5; }
constexpr int idxOf(int r, int c) { return r * 5 + c; }

bool campTable(int r, int c) {
    static const int camps[10][2] = {
        {2, 1}, {2, 3}, {3, 2}, {4, 1}, {4, 3},
        {7, 1}, {7, 3}, {8, 2}, {9, 1}, {9, 3}
    };
    for (const auto& p : camps) if (p[0] == r && p[1] == c) return true;
    return false;
}

bool hqTable(int r, int c) {
    return (r == 0 || r == 11) && (c == 1 || c == 3);
}

inline int ownerOfPiece(int p) { return p == 0 ? -1 : (p > 0 ? p : p); }

const wchar_t* kTypeNames[12] = {
    L"军旗", L"炸弹", L"地雷", L"工兵", L"排长", L"连长",
    L"营长", L"团长", L"旅长", L"师长", L"军长", L"司令"
};

// Initial piece counts per side (total 25).
const int kInitialCount[12] = {1, 2, 3, 3, 3, 3, 2, 2, 2, 2, 1, 1};

// Values used by the AI's expected-exchange calculation.
const double kUnitValue[12] = {1000.0, 45.0, 30.0, 18.0, 12.0, 16.0, 22.0, 28.0, 36.0, 46.0, 60.0, 80.0};

void shuffleVec(std::vector<int>& v, std::mt19937_64& rng) {
    std::shuffle(v.begin(), v.end(), rng);
}

} // namespace

const wchar_t* JunqiEngine::typeName(int type) {
    if (type < 0 || type > 11) return L"";
    return kTypeNames[type];
}

bool JunqiEngine::isCampNode(int idx) {
    if (idx < 0 || idx >= CELLS) return false;
    return campTable(idx / 5, idx % 5);
}

bool JunqiEngine::isHQNode(int idx) {
    if (idx < 0 || idx >= CELLS) return false;
    return hqTable(idx / 5, idx % 5);
}

bool JunqiEngine::isRailNode(int idx) {
    if (idx < 0 || idx >= CELLS) return false;
    int r = idx / 5, c = idx % 5;
    if (r == 1 || r == 5 || r == 6 || r == 10) return true;
    if ((c == 0 || c == 4) && r >= 1 && r <= 10) return true;
    return false;
}

bool JunqiEngine::railEdge(int a, int b) {
    if (a < 0 || a >= CELLS || b < 0 || b >= CELLS) return false;
    int r1 = a / 5, c1 = a % 5, r2 = b / 5, c2 = b % 5;
    if (std::abs(r1 - r2) + std::abs(c1 - c2) != 1) return false;
    if (r1 == r2) return r1 == 1 || r1 == 5 || r1 == 6 || r1 == 10;
    if (c1 == c2) {
        if ((c1 == 0 || c1 == 4) && std::min(r1, r2) >= 1 && std::max(r1, r2) <= 10) return true;
        if (c1 == 2 && ((r1 == 5 && r2 == 6) || (r1 == 6 && r2 == 5))) return true;
    }
    return false;
}

bool JunqiEngine::roadEdge(int a, int b) {
    if (a < 0 || a >= CELLS || b < 0 || b >= CELLS) return false;
    int r1 = a / 5, c1 = a % 5, r2 = b / 5, c2 = b % 5;
    int dr = std::abs(r1 - r2), dc = std::abs(c1 - c2);
    if (railEdge(a, b)) return false;
    if (dr + dc == 1) {
        // Within one half all orthogonal neighbours are connected by road.
        if ((r1 <= 5 && r2 <= 5) || (r1 >= 6 && r2 >= 6)) return true;
        return false; // across the mountain boundary only railways connect
    }
    if (dr == 1 && dc == 1) return isCampNode(a) || isCampNode(b);
    return false;
}

bool JunqiEngine::isAdjacentNode(int a, int b) {
    return railEdge(a, b) || roadEdge(a, b);
}

JunqiEngine::JunqiEngine() : GameEngine(GameType::Junqi) {
    rng_.seed((uint64_t)std::chrono::high_resolution_clock::now().time_since_epoch().count() ^ (uint64_t)(uintptr_t)this);
    newGame();
}

JunqiEngine::Cell JunqiEngine::cellAt(int cell) const {
    if (cell < 0 || cell >= CELLS) return Cell{};
    return board_[(size_t)cell];
}

int JunqiEngine::pieceAt(int cell) const {
    Cell c = cellAt(cell);
    if (c.owner < 0) return 0;
    return c.owner == 0 ? c.type + 1 : -(c.type + 1);
}

std::wstring JunqiEngine::coordName(int idx) {
    int r = idx / 5, c = idx % 5;
    return std::wstring(1, (wchar_t)(L'a' + c)) + std::to_wstring(r + 1);
}

void JunqiEngine::setupSide(int owner) {
    int firstRow = owner == 0 ? 6 : 0;
    int lastRow = owner == 0 ? 11 : 5;
    if (owner == 0) {
        for (int r = 6; r <= 11; ++r) for (int c = 0; c < 5; ++c) board_[(size_t)idxOf(r, c)] = Cell{};
    } else {
        for (int r = 0; r <= 5; ++r) for (int c = 0; c < 5; ++c) board_[(size_t)idxOf(r, c)] = Cell{};
    }
    (void)firstRow; (void)lastRow;

    std::vector<int> nonCamp;
    for (int r = (owner == 0 ? 6 : 0); r <= (owner == 0 ? 11 : 5); ++r) {
        for (int c = 0; c < 5; ++c) {
            int idx = idxOf(r, c);
            if (!isCampNode(idx)) nonCamp.push_back(idx);
        }
    }
    // 1) Flag in one of the two headquarters.
    int hqRow = owner == 0 ? 11 : 0;
    int hqs[2] = {idxOf(hqRow, 1), idxOf(hqRow, 3)};
    int flagCell = hqs[rng_() % 2];
    board_[(size_t)flagCell] = Cell{(int8_t)owner, (int8_t)FLAG, false};

    // 2) Three landmines in the back two ranks.
    std::vector<int> mineCand;
    for (int idx : nonCamp) {
        int r = idx / 5;
        bool back = owner == 0 ? (r == 10 || r == 11) : (r == 0 || r == 1);
        if (back && idx != flagCell) mineCand.push_back(idx);
    }
    shuffleVec(mineCand, rng_);
    for (int i = 0; i < 3 && i < (int)mineCand.size(); ++i) {
        board_[(size_t)mineCand[(size_t)i]] = Cell{(int8_t)owner, (int8_t)MINE, false};
    }

    // 3) Two bombs; they may not stand on the front line.
    int frontRow = owner == 0 ? 6 : 5;
    std::vector<int> bombCand;
    for (int idx : nonCamp) {
        if (board_[(size_t)idx].owner != -1) continue;
        if (idx / 5 == frontRow) continue;
        bombCand.push_back(idx);
    }
    shuffleVec(bombCand, rng_);
    for (int i = 0; i < 2 && i < (int)bombCand.size(); ++i) {
        board_[(size_t)bombCand[(size_t)i]] = Cell{(int8_t)owner, (int8_t)BOMB, false};
    }

    // 4) Remaining mobile pieces, shuffled over the remaining stations.
    std::vector<int> pieces = {
        COMMANDER, ARMY, DIVISION, DIVISION, BRIGADE, BRIGADE, REGIMENT, REGIMENT,
        BATTALION, BATTALION, COMPANY, COMPANY, COMPANY, PLATOON, PLATOON, PLATOON,
        ENGINEER, ENGINEER, ENGINEER
    };
    shuffleVec(pieces, rng_);
    std::vector<int> empties;
    for (int idx : nonCamp) if (board_[(size_t)idx].owner == -1) empties.push_back(idx);
    shuffleVec(empties, rng_);
    size_t n = std::min(pieces.size(), empties.size());
    for (size_t i = 0; i < n; ++i) {
        board_[(size_t)empties[i]] = Cell{(int8_t)owner, (int8_t)pieces[i], false};
    }
}

const wchar_t* JunqiEngine::setupInstruction() {
    return L"点击两枚己方棋子交换位置";
}

void JunqiEngine::newGame() {
    board_.fill(Cell{});
    setupSide(1); // AI at the top
    setupSide(0); // human at the bottom
    setup_ = true;
    setupMessage_ = setupInstruction();
    turn_ = 0;
    noBattlePlies_ = 0;
    for (int& v : humanKnown_) v = 0;
    lastEvent_.clear();
    snaps_.clear();
    history_.clear();
    over_ = false;
    result_ = GameResult::Ongoing;
    reason_.clear();
}

bool JunqiEngine::setupSwapAllowed(int cell, int newType) const {
    if (newType == FLAG) return isHQNode(cell);
    int r = cell / 5;
    if (newType == MINE) return r == 10 || r == 11;
    if (newType == BOMB) return r != 6; // human front line is row 6
    return true;
}

bool JunqiEngine::setupPositionValid() const {
    if (humanRemaining() != 25) return false;
    int counts[12] = {};
    for (int i = 0; i < CELLS; ++i) {
        const Cell& c = board_[(size_t)i];
        if (isCampNode(i) && c.owner != -1) return false;
        if (c.owner != 0) continue;
        ++counts[c.type];
        int r = i / 5;
        if (c.type == FLAG && !isHQNode(i)) return false;
        if (c.type == MINE && !(r == 10 || r == 11)) return false;
        if (c.type == BOMB && r == 6) return false;
    }
    for (int t = 0; t < 12; ++t) if (counts[t] != kInitialCount[t]) return false;
    return true;
}

bool JunqiEngine::setupSwap(int a, int b) {
    if (!setup_ || a < 0 || a >= CELLS || b < 0 || b >= CELLS || a == b) return false;
    Cell ca = board_[(size_t)a], cb = board_[(size_t)b];
    if (ca.owner != 0 || cb.owner != 0) return false;
    if (isCampNode(a) || isCampNode(b)) {
        setupMessage_ = L"不能交换：行营必须保持为空";
        return false;
    }
    auto badMessage = [](int type) -> const wchar_t* {
        if (type == FLAG) return L"不能交换：军旗必须放在大本营";
        if (type == MINE) return L"不能交换：地雷只能放在最后两排";
        if (type == BOMB) return L"不能交换：炸弹不能放在第一排";
        return L"不能这样交换";
    };
    if (!setupSwapAllowed(a, cb.type)) { setupMessage_ = badMessage(cb.type); return false; }
    if (!setupSwapAllowed(b, ca.type)) { setupMessage_ = badMessage(ca.type); return false; }
    std::swap(ca.type, cb.type);
    board_[(size_t)a] = ca;
    board_[(size_t)b] = cb;
    setupMessage_ = setupInstruction();
    return true;
}

bool JunqiEngine::setupRandomize() {
    if (!setup_) return false;
    setupSide(0);
    setupMessage_ = setupInstruction();
    return true;
}

bool JunqiEngine::setupStart() {
    if (!setup_) return false;
    if (!setupPositionValid()) {
        setupMessage_ = L"布阵不合法，请检查军旗、地雷和炸弹的位置";
        return false;
    }
    setup_ = false;
    setupMessage_.clear();
    turn_ = 0;
    noBattlePlies_ = 0;
    for (int& v : humanKnown_) v = 0;
    lastEvent_.clear();
    snaps_.clear();
    history_.clear();
    over_ = false;
    result_ = GameResult::Ongoing;
    reason_.clear();
    return true;
}

std::wstring JunqiEngine::archiveInitialState() const {
    static const wchar_t* hex = L"0123456789AB";
    std::wstring code = L"JQ1:";
    code.reserve(4 + CELLS * 2);
    for (const Cell& c : board_) {
        if (c.owner < 0) {
            code += L"--";
        } else {
            code += (c.owner == 0 ? L'H' : L'A');
            if (c.type >= 0 && c.type < 12) code += hex[c.type];
            else code += L'?';
        }
    }
    return code;
}

bool JunqiEngine::restoreArchiveInitial(const std::wstring& code) {
    if (code.rfind(L"JQ1:", 0) != 0) return false;
    if (code.size() != (size_t)(4 + CELLS * 2)) return false;
    std::array<Cell, CELLS> parsed{};
    int counts[2][12] = {};
    int totals[2] = {};
    for (int i = 0; i < CELLS; ++i) {
        wchar_t a = code[(size_t)(4 + i * 2)];
        wchar_t b = code[(size_t)(5 + i * 2)];
        if (a == L'-' && b == L'-') {
            parsed[(size_t)i] = Cell{};
            continue;
        }
        int owner = a == L'H' ? 0 : (a == L'A' ? 1 : -1);
        if (owner < 0) return false;
        int type = -1;
        if (b >= L'0' && b <= L'9') type = (int)(b - L'0');
        else if (b == L'A') type = 10;
        else if (b == L'B') type = 11;
        if (type < 0 || type > 11) return false;
        parsed[(size_t)i] = Cell{(int8_t)owner, (int8_t)type, false};
        ++counts[owner][type];
        ++totals[owner];
        int r = i / 5;
        if (isCampNode(i)) return false;
        if (owner == 0) {
            if (r < 6) return false;
            if (type == FLAG && !isHQNode(i)) return false;
            if (type == MINE && !(r == 10 || r == 11)) return false;
            if (type == BOMB && r == 6) return false;
        } else {
            if (r > 5) return false;
            if (type == FLAG && !isHQNode(i)) return false;
            if (type == MINE && !(r == 0 || r == 1)) return false;
            if (type == BOMB && r == 5) return false;
        }
    }
    for (int owner = 0; owner < 2; ++owner) {
        if (totals[owner] != 25) return false;
        for (int t = 0; t < 12; ++t) if (counts[owner][t] != kInitialCount[t]) return false;
    }
    board_ = parsed;
    setup_ = false;
    setupMessage_.clear();
    turn_ = 0;
    noBattlePlies_ = 0;
    for (int& v : humanKnown_) v = 0;
    lastEvent_.clear();
    snaps_.clear();
    history_.clear();
    over_ = false;
    result_ = GameResult::Ongoing;
    reason_.clear();
    return true;
}

int JunqiEngine::humanRemaining() const {
    int n = 0;
    for (const Cell& c : board_) if (c.owner == 0) ++n;
    return n;
}

int JunqiEngine::aiRemaining() const {
    int n = 0;
    for (const Cell& c : board_) if (c.owner == 1) ++n;
    return n;
}

bool JunqiEngine::canSelect(int cell) const {
    if (setup_ || over_ || turn_ != 0 || cell < 0 || cell >= CELLS) return false;
    const Cell& c = board_[(size_t)cell];
    if (c.owner != 0) return false;
    if (c.type == FLAG || c.type == MINE) return false;
    if (isHQNode(cell)) return false;
    return true;
}

std::vector<int> JunqiEngine::movesFrom(int from) const {
    std::vector<int> out;
    if (from < 0 || from >= CELLS) return out;
    const Cell& mover = board_[(size_t)from];
    if (mover.owner == -1) return out;
    if (mover.type == FLAG || mover.type == MINE) return out;
    if (isHQNode(from)) return out;

    bool seen[CELLS] = {};
    auto add = [&](int to) {
        if (to < 0 || to >= CELLS || to == from || seen[to]) return;
        const Cell& t = board_[(size_t)to];
        if (t.owner == mover.owner) return;
        if (t.owner != -1 && isCampNode(to)) return; // camps protect their occupants
        seen[to] = true;
        out.push_back(to);
    };

    int r = from / 5, c = from % 5;
    static const int dr8[8] = {-1, 1, 0, 0, -1, -1, 1, 1};
    static const int dc8[8] = {0, 0, -1, 1, -1, 1, -1, 1};
    for (int k = 0; k < 8; ++k) {
        int nr = r + dr8[k], nc = c + dc8[k];
        if (!isInside(nr, nc)) continue;
        int ni = idxOf(nr, nc);
        if (isAdjacentNode(from, ni)) add(ni);
    }

    if (!isRailNode(from)) return out;
    static const int dr4[4] = {-1, 1, 0, 0};
    static const int dc4[4] = {0, 0, -1, 1};
    if (mover.type == ENGINEER) {
        // Engineers may turn corners on the railway network.
        bool vis[CELLS] = {};
        std::vector<int> queue;
        vis[from] = true;
        queue.push_back(from);
        for (size_t qi = 0; qi < queue.size(); ++qi) {
            int cur = queue[qi];
            int cr = cur / 5, cc = cur % 5;
            for (int k = 0; k < 4; ++k) {
                int nr = cr + dr4[k], nc = cc + dc4[k];
                if (!isInside(nr, nc)) continue;
                int ni = idxOf(nr, nc);
                if (!railEdge(cur, ni) || vis[ni]) continue;
                const Cell& t = board_[(size_t)ni];
                if (t.owner == -1) {
                    vis[ni] = true;
                    add(ni);
                    queue.push_back(ni);
                } else if (t.owner != mover.owner) {
                    add(ni); // stop at the first enemy; do not continue through it
                }
            }
        }
    } else {
        // Other pieces slide along one straight railway line without turning.
        for (int k = 0; k < 4; ++k) {
            int prev = from;
            int nr = r + dr4[k], nc = c + dc4[k];
            while (isInside(nr, nc)) {
                int ni = idxOf(nr, nc);
                if (!railEdge(prev, ni)) break;
                const Cell& t = board_[(size_t)ni];
                if (t.owner == -1) {
                    add(ni);
                    prev = ni;
                    nr += dr4[k]; nc += dc4[k];
                } else {
                    if (t.owner != mover.owner) add(ni);
                    break;
                }
            }
        }
    }
    return out;
}

std::vector<Move> JunqiEngine::allMoves(int side) const {
    std::vector<Move> out;
    for (int i = 0; i < CELLS; ++i) {
        if (board_[(size_t)i].owner != side) continue;
        std::vector<int> tg = movesFrom(i);
        for (int t : tg) out.push_back(Move{i, t, 0, false});
    }
    return out;
}

std::vector<int> JunqiEngine::targets(int from) const {
    if (!canSelect(from)) return {};
    return movesFrom(from);
}

void JunqiEngine::recordHumanSeen(const Cell& c) {
    if (c.owner == 0 && !c.revealed) ++humanKnown_[c.type];
}

bool JunqiEngine::playHuman(Move m) {
    if (setup_ || over_ || turn_ != 0) return false;
    if (m.from < 0 || m.from >= CELLS || m.to < 0 || m.to >= CELLS) return false;
    if (board_[(size_t)m.from].owner != 0) return false;
    std::vector<int> tg = movesFrom(m.from);
    if (std::find(tg.begin(), tg.end(), m.to) == tg.end()) return false;
    Snap snap;
    snap.board = board_;
    snap.turn = turn_;
    snap.noBattlePlies = noBattlePlies_;
    for (int i = 0; i < 12; ++i) snap.known[i] = humanKnown_[i];
    snap.lastEvent = lastEvent_;
    snaps_.push_back(std::move(snap));
    return applyReal(true, m);
}

bool JunqiEngine::playAI(Move m) {
    if (setup_ || over_ || turn_ != 1) return false;
    if (m.from < 0 || m.from >= CELLS || m.to < 0 || m.to >= CELLS) return false;
    if (board_[(size_t)m.from].owner != 1) return false;
    std::vector<int> tg = movesFrom(m.from);
    if (std::find(tg.begin(), tg.end(), m.to) == tg.end()) return false;
    Snap snap;
    snap.board = board_;
    snap.turn = turn_;
    snap.noBattlePlies = noBattlePlies_;
    for (int i = 0; i < 12; ++i) snap.known[i] = humanKnown_[i];
    snap.lastEvent = lastEvent_;
    snaps_.push_back(std::move(snap));
    return applyReal(false, m);
}

bool JunqiEngine::applyReal(bool human, Move m) {
    Cell attacker = board_[(size_t)m.from];
    Cell defender = board_[(size_t)m.to];
    int attackerOwner = attacker.owner;
    std::wstring archiveText = std::wstring(typeName(attacker.type)) + L" " + coordName(m.from) + L"→" + coordName(m.to);
    std::wstring text = archiveText;
    board_[(size_t)m.from] = Cell{};

    if (defender.owner == -1) {
        // An unrevealed piece stays unrevealed to the opponent; a revealed piece stays revealed.
        // The live panel must not leak the type of a hidden AI piece on a quiet move.
        if (attackerOwner == 1 && !attacker.revealed) text = L"暗子 " + coordName(m.from) + L"→" + coordName(m.to);
        board_[(size_t)m.to] = attacker;
        ++noBattlePlies_;
    } else {
        noBattlePlies_ = 0;
        const std::wstring an = typeName(attacker.type);
        const std::wstring dn = typeName(defender.type);
        const std::wstring sideA = attackerOwner == 0 ? L"你的 " : L"电脑的 ";
        const std::wstring sideD = defender.owner == 0 ? L"你的 " : L"电脑的 ";

        if (defender.type == FLAG) {
            Cell cap = attacker;
            cap.revealed = true;
            board_[(size_t)m.to] = cap;
            over_ = true;
            if (attackerOwner == 0) {
                result_ = GameResult::HumanWin;
                reason_ = L"夺得电脑军旗";
            } else {
                result_ = GameResult::AIWin;
                reason_ = L"你的军旗被夺";
            }
            std::wstring ev = sideA + an + (attackerOwner == 0 ? L" 攻入电脑大本营，夺得军旗！" : L" 攻入你的大本营，夺得军旗！");
            lastEvent_ = ev;
            text += (attackerOwner == 0 ? L"（夺得电脑军旗）" : L"（夺得你的军旗）");
            archiveText += (attackerOwner == 0 ? L"（夺得电脑军旗）" : L"（夺得你的军旗）");
        } else {
            // Observe both pieces for the AI's knowledge pool.
            recordHumanSeen(attacker);
            recordHumanSeen(defender);

            int outcome; // 0 attacker survives, 1 defender survives, 2 both die
            if (attacker.type == BOMB || defender.type == BOMB) outcome = 2;
            else if (defender.type == MINE) outcome = attacker.type == ENGINEER ? 0 : 1;
            else if (attacker.type > defender.type) outcome = 0;
            else if (attacker.type < defender.type) outcome = 1;
            else outcome = 2;

            if (outcome == 0) {
                attacker.revealed = true;
                board_[(size_t)m.to] = attacker;
                lastEvent_ = sideA + an + L" 击败 " + sideD + dn;
                text += L"，击败 " + dn;
                archiveText += L"，击败 " + dn;
            } else if (outcome == 1) {
                defender.revealed = true;
                board_[(size_t)m.to] = defender;
                lastEvent_ = sideD + dn + L" 击败 " + sideA + an;
                text += L"，被 " + dn + L" 击败";
                archiveText += L"，被 " + dn + L" 击败";
            } else {
                board_[(size_t)m.to] = Cell{};
                lastEvent_ = sideA + an + L" 与 " + sideD + dn + L" 同归于尽";
                text += L"，与 " + dn + L" 同归于尽";
                archiveText += L"，与 " + dn + L" 同归于尽";
            }
        }
    }

    turn_ = 1 - turn_;
    if (!over_) {
        if (allMoves(turn_).empty()) {
            over_ = true;
            if (turn_ == 0) { result_ = GameResult::AIWin; reason_ = L"你无子可动"; }
            else { result_ = GameResult::HumanWin; reason_ = L"电脑无子可动"; }
        } else if (noBattlePlies_ >= 240) {
            over_ = true;
            result_ = GameResult::Draw;
            reason_ = L"长时间无战斗，和棋";
        }
    }
    history_.push_back({human, m, text, archiveText});
    return true;
}

bool JunqiEngine::undo() {
    if (setup_ || history_.empty()) return false;
    while (!history_.empty()) {
        Snap snap = std::move(snaps_.back());
        snaps_.pop_back();
        board_ = snap.board;
        turn_ = snap.turn;
        noBattlePlies_ = snap.noBattlePlies;
        for (int i = 0; i < 12; ++i) humanKnown_[i] = snap.known[i];
        lastEvent_ = snap.lastEvent;
        bool wasHuman = history_.back().human;
        history_.pop_back();
        over_ = false;
        result_ = GameResult::Ongoing;
        reason_.clear();
        if (wasHuman) break;
    }
    return true;
}

double JunqiEngine::combatValue(int ownType, int enemyType) const {
    if (enemyType == FLAG) return 5000.0;
    if (ownType == BOMB || enemyType == BOMB) return kUnitValue[enemyType] - kUnitValue[ownType];
    if (enemyType == MINE) return ownType == ENGINEER ? kUnitValue[enemyType] : -kUnitValue[ownType];
    if (ownType > enemyType) return kUnitValue[enemyType];
    if (ownType < enemyType) return -kUnitValue[ownType];
    return kUnitValue[enemyType] - kUnitValue[ownType];
}

double JunqiEngine::attackExpectation(int ownType, int targetCell) const {
    const Cell& target = board_[(size_t)targetCell];
    if (target.revealed) return combatValue(ownType, target.type);

    double unknown[12] = {};
    double unknownNonFlag = 0.0;
    for (int t = 1; t < 12; ++t) {
        int c = kInitialCount[t] - humanKnown_[t];
        if (c < 0) c = 0;
        unknown[t] = (double)c;
        unknownNonFlag += (double)c;
    }
    double pFlag = 0.0;
    if (isHQNode(targetCell)) {
        int hqCells[2] = {idxOf(11, 1), idxOf(11, 3)};
        int unrevealed = 0;
        for (int h : hqCells) {
            const Cell& c = board_[(size_t)h];
            if (c.owner == 0 && !c.revealed) ++unrevealed;
        }
        if (unrevealed > 0) pFlag = 1.0 / (double)unrevealed;
    }
    double score = pFlag * 5000.0;
    double rem = 1.0 - pFlag;
    if (unknownNonFlag > 0.0) {
        for (int t = 1; t < 12; ++t) {
            if (unknown[t] > 0.0) score += rem * (unknown[t] / unknownNonFlag) * combatValue(ownType, t);
        }
    } else if (pFlag == 0.0) {
        // The AI should not reach this branch, but use a neutral prior as a safeguard.
        double sum = 0.0;
        for (int t = 1; t < 12; ++t) sum += (double)kInitialCount[t] * combatValue(ownType, t);
        score += rem * sum / 24.0;
    }
    return score;
}

double JunqiEngine::moveHeuristic(int from, int to, int ownType) {
    static const double line = 0.0;
    (void)line;
    double s = 0.0;
    const Cell& target = board_[(size_t)to];
    int fr = from / 5, fc = from % 5, tr = to / 5, tc = to % 5;
    (void)fc; (void)tc;

    int hqRow = 11;
    int dFrom = std::min(std::abs(fr - hqRow) + std::abs(fc - 1), std::abs(fr - hqRow) + std::abs(fc - 3));
    int dTo = std::min(std::abs(tr - hqRow) + std::abs(tc - 1), std::abs(tr - hqRow) + std::abs(tc - 3));
    double progress = (double)(dFrom - dTo);
    double strength = 0.50 + 0.012 * kUnitValue[ownType];
    double attackScale = 1.0, progressScale = 1.0, noiseHalf = 0.10;
    if (difficulty_ == AiDifficulty::Easy) { attackScale = 0.80; progressScale = 0.85; noiseHalf = 1.4; }
    else if (difficulty_ == AiDifficulty::Hard) { attackScale = 1.15; progressScale = 1.15; noiseHalf = 0.02; }
    strength *= progressScale;

    if (target.owner == -1) {
        if (isHQNode(to)) {
            // Moving into an empty headquarters freezes the piece; an empty enemy HQ cannot hold the flag.
            s -= 55.0;
        }
        s += progress * strength;
        if (isRailNode(to)) s += 0.45;
        if (isCampNode(to)) s += 0.65 + 0.018 * kUnitValue[ownType];
        if (isCampNode(from)) s -= 0.35;
    } else {
        s += attackExpectation(ownType, to) * attackScale;
        if (isHQNode(to)) s -= 4.0;
        s += progress * strength * 0.25;
    }
    std::uniform_real_distribution<double> noise(-noiseHalf, noiseHalf);
    s += noise(rng_);
    return s;
}

Move JunqiEngine::chooseAI() {
    Move invalid{-1, -1, 0, false};
    if (setup_ || over_ || turn_ != 1) return invalid;
    std::vector<Move> moves = allMoves(1);
    if (moves.empty()) return invalid;
    std::vector<std::pair<double, Move>> scored;
    scored.reserve(moves.size());
    for (const Move& m : moves) {
        const Cell& a = board_[(size_t)m.from];
        scored.push_back({moveHeuristic(m.from, m.to, a.type), m});
    }
    std::sort(scored.begin(), scored.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
    if (difficulty_ == AiDifficulty::Easy) {
        int topN = std::min<int>(4, (int)scored.size());
        int pick = (int)(rng_() % (uint64_t)topN);
        return scored[(size_t)pick].second;
    }
    return scored.front().second;
}

void JunqiEngine::resign() {
    if (setup_) return;
    GameEngine::resign();
}

std::wstring JunqiEngine::statusLine() const {
    if (setup_) return setupMessage_.empty() ? std::wstring(setupInstruction()) : setupMessage_;
    if (over_) return resultHeadline(result_) + L" · " + reason_;
    if (humanTurn()) return L"轮到你行棋";
    return L"电脑思考中…";
}

std::vector<std::wstring> JunqiEngine::infoLines() const {
    std::vector<std::wstring> lines;
    if (setup_) {
        lines.push_back(L"点击两枚己方棋子即可交换位置");
        lines.push_back(L"军旗→大本营 · 地雷→后两排 · 炸弹≠第一排");
        return lines;
    }
    lines.push_back(L"存活：你 " + std::to_wstring(humanRemaining()) + L" · 电脑 " + std::to_wstring(aiRemaining()));
    int knownAi = 0;
    for (const Cell& c : board_) if (c.owner == 1 && c.revealed) ++knownAi;
    lines.push_back(L"电脑已明牌 " + std::to_wstring(knownAi) + L" 枚 · 行营内棋子不可被攻击");
    if (!lastEvent_.empty()) lines.push_back(L"战报：" + lastEvent_);
    return lines;
}
