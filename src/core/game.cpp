#include "game.h"

#include "go_engine.h"
#include "xiangqi_engine.h"
#include "chess_engine.h"
#include "junqi_engine.h"
#include "gomoku_engine.h"

const wchar_t* gameTypeName(GameType t) {
    switch (t) {
    case GameType::Go: return L"围棋";
    case GameType::Gomoku: return L"五子棋";
    case GameType::Xiangqi: return L"中国象棋";
    case GameType::Chess: return L"国际象棋";
    case GameType::Junqi: return L"军棋";
    }
    return L"棋";
}

const wchar_t* gameTypeKey(GameType t) {
    switch (t) {
    case GameType::Go: return L"go";
    case GameType::Gomoku: return L"gomoku";
    case GameType::Xiangqi: return L"xiangqi";
    case GameType::Chess: return L"chess";
    case GameType::Junqi: return L"junqi";
    }
    return L"unknown";
}

const wchar_t* gameTypeTagline(GameType t) {
    switch (t) {
    case GameType::Go: return L"十九路棋盘 · 数子法 · 贴目 7.5";
    case GameType::Gomoku: return L"十五路棋盘 · 五子连珠 · 自由规则";
    case GameType::Xiangqi: return L"楚河汉界 · 将帅对垒 · 完整棋规";
    case GameType::Chess: return L"王车易位 · 吃过路兵 · 升变";
    case GameType::Junqi: return L"排兵布阵 · 行营铁路 · 工兵拐弯";
    }
    return L"";
}

const wchar_t* difficultyName(AiDifficulty d) {
    switch (d) {
    case AiDifficulty::Easy: return L"简单";
    case AiDifficulty::Normal: return L"普通";
    case AiDifficulty::Hard: return L"困难";
    }
    return L"普通";
}

std::wstring difficultyKey(AiDifficulty d) {
    switch (d) {
    case AiDifficulty::Easy: return L"easy";
    case AiDifficulty::Normal: return L"normal";
    case AiDifficulty::Hard: return L"hard";
    }
    return L"normal";
}

AiDifficulty difficultyFromKey(const std::wstring& key) {
    if (key == L"easy") return AiDifficulty::Easy;
    if (key == L"hard") return AiDifficulty::Hard;
    return AiDifficulty::Normal;
}

const std::array<GameType, 5>& gameTypeOrder() {
    static const std::array<GameType, 5> order = {GameType::Go, GameType::Gomoku, GameType::Xiangqi, GameType::Chess, GameType::Junqi};
    return order;
}

std::wstring resultKey(GameResult r) {
    switch (r) {
    case GameResult::Ongoing: return L"ongoing";
    case GameResult::HumanWin: return L"human_win";
    case GameResult::AIWin: return L"ai_win";
    case GameResult::Draw: return L"draw";
    }
    return L"ongoing";
}

std::wstring resultTitle(GameResult r) {
    switch (r) {
    case GameResult::Ongoing: return L"进行中";
    case GameResult::HumanWin: return L"你胜";
    case GameResult::AIWin: return L"电脑胜";
    case GameResult::Draw: return L"和棋";
    }
    return L"";
}

std::wstring resultHeadline(GameResult r) {
    switch (r) {
    case GameResult::Ongoing: return L"对局进行中";
    case GameResult::HumanWin: return L"你赢了";
    case GameResult::AIWin: return L"电脑获胜";
    case GameResult::Draw: return L"握手言和";
    }
    return L"";
}

void GameEngine::resign() {
    if (over_) return;
    over_ = true;
    result_ = GameResult::AIWin;
    reason_ = L"你选择认输";
}

void GameEngine::forceResult(GameResult r, const std::wstring& why) {
    over_ = true;
    result_ = r;
    reason_ = why;
}

std::unique_ptr<GameEngine> createEngine(GameType type) {
    switch (type) {
    case GameType::Go: return std::make_unique<GoEngine>();
    case GameType::Gomoku: return std::make_unique<GomokuEngine>();
    case GameType::Xiangqi: return std::make_unique<XiangqiEngine>();
    case GameType::Chess: return std::make_unique<ChessEngine>();
    case GameType::Junqi: return std::make_unique<JunqiEngine>();
    }
    return nullptr;
}

bool gameTypeFromKey(const std::wstring& key, GameType& out) {
    if (key == L"go") { out = GameType::Go; return true; }
    if (key == L"gomoku") { out = GameType::Gomoku; return true; }
    if (key == L"xiangqi") { out = GameType::Xiangqi; return true; }
    if (key == L"chess") { out = GameType::Chess; return true; }
    if (key == L"junqi") { out = GameType::Junqi; return true; }
    return false;
}

std::unique_ptr<GameEngine> buildEngineFromArchive(GameType type, AiDifficulty difficulty,
                                                   const std::wstring& initialState,
                                                   const std::vector<ArchiveMove>& moves, int count,
                                                   std::wstring* error) {
    if (error) error->clear();
    if (count < 0 || count > (int)moves.size()) {
        if (error) *error = L"棋谱步数超出范围";
        return nullptr;
    }
    auto engine = createEngine(type);
    if (!engine) {
        if (error) *error = L"未知的棋种";
        return nullptr;
    }
    engine->setDifficulty(difficulty);
    engine->newGame();
    if (!engine->restoreArchiveInitial(initialState)) {
        if (error) *error = L"该棋谱缺少可用的初始局面";
        return nullptr;
    }
    if (engine->inSetup()) {
        if (error) *error = L"该棋谱缺少初始布阵";
        return nullptr;
    }
    for (int i = 0; i < count; ++i) {
        const ArchiveMove& am = moves[(size_t)i];
        bool ok = am.human ? engine->playHuman(am.move) : engine->playAI(am.move);
        if (!ok) {
            if (error) *error = L"棋谱第 " + std::to_wstring(i + 1) + L" 手无法还原";
            return nullptr;
        }
    }
    return engine;
}
