#pragma once

#include <string>
#include <vector>
#include <memory>
#include <cstdint>
#include <array>

enum class GameType { Go = 0, Xiangqi = 1, Chess = 2, Junqi = 3, Gomoku = 4 };

enum class AiDifficulty { Easy = 0, Normal = 1, Hard = 2 };

enum class GameResult { Ongoing = 0, HumanWin, AIWin, Draw };

struct Move {
    int from = -1;
    int to = -1;
    int promo = 0;       // chess promotion: 2=N, 3=B, 4=R, 5=Q
    bool pass = false;   // Go pass
};

struct HistoryEntry {
    bool human = true;
    Move move;
    std::wstring notation;        // shown in the live game panel (may hide secret enemy pieces)
    std::wstring archiveNotation; // written to the archive when non-empty (full information)
};

// A move as stored in the archive, used to rebuild a position for replay / resume.
struct ArchiveMove {
    bool human = true;
    Move move;
};

const wchar_t* gameTypeName(GameType t);   // 围棋 / 中国象棋 / 国际象棋 / 军棋 / 五子棋
const wchar_t* gameTypeKey(GameType t);    // go / xiangqi / chess / junqi / gomoku
bool gameTypeFromKey(const std::wstring& key, GameType& out);
const wchar_t* gameTypeTagline(GameType t);
const wchar_t* difficultyName(AiDifficulty d); // 简单 / 普通 / 困难
std::wstring difficultyKey(AiDifficulty d); // easy / normal / hard
AiDifficulty difficultyFromKey(const std::wstring& key);
const std::array<GameType, 5>& gameTypeOrder(); // welcome / filter display order
std::wstring resultKey(GameResult r);      // ongoing / human_win / ai_win / draw
std::wstring resultTitle(GameResult r);    // 进行中 / 你胜 / 电脑胜 / 和棋
std::wstring resultHeadline(GameResult r); // 对局进行中 / 你赢了 / 电脑获胜 / 握手言和

// Every game implements this small, UI-facing engine interface.
// Human always moves first and sits at the bottom / red / black side as appropriate.
class GameEngine {
public:
    explicit GameEngine(GameType type) : type_(type) {}
    virtual ~GameEngine() = default;

    GameType type() const { return type_; }

    // Difficulty is chosen before newGame()/setup and may be changed between games.
    void setDifficulty(AiDifficulty d) { difficulty_ = d; }
    AiDifficulty difficulty() const { return difficulty_; }

    virtual void newGame() = 0;

    virtual bool humanTurn() const = 0;
    bool isOver() const { return over_; }
    GameResult result() const { return result_; }
    const std::wstring& reason() const { return reason_; }

    const std::vector<HistoryEntry>& history() const { return history_; }

    // Squares the human piece at `from` may legally move to (index = row * cols + col).
    virtual std::vector<int> targets(int from) const = 0;
    virtual bool canSelect(int cell) const = 0;
    virtual bool needsPromotion(int from, int to) const { (void)from; (void)to; return false; }

    // All play methods fully validate the move, update the game, and append to history.
    virtual bool playHuman(Move m) = 0;
    virtual Move chooseAI() = 0;           // pure: computes but does not change state
    virtual bool playAI(Move m) = 0;

    // Undo the latest human move together with the AI reply (if any), returning to human's turn.
    virtual bool undo() = 0;
    virtual bool canUndo() const { return !history_.empty(); }

    virtual void resign();

    virtual std::wstring statusLine() const = 0;
    virtual std::wstring humanLabel() const = 0;
    virtual std::wstring aiLabel() const = 0;
    virtual std::vector<std::wstring> infoLines() const = 0;

    virtual int rows() const = 0;
    virtual int cols() const = 0;

    // Generic board inspection (meaning depends on the game, 0 = empty).
    virtual int pieceAt(int cell) const { (void)cell; return 0; }

    // Go only: pass is a legal human action.
    virtual bool isPassAvailable() const { return false; }

    // For UI check highlighting (-1 when not applicable / not in check).
    virtual int checkedKingCell() const { return -1; }

    int lastMoveFrom() const {
        if (history_.empty() || history_.back().move.pass) return -1;
        return history_.back().move.from;
    }
    int lastMoveTo() const {
        if (history_.empty() || history_.back().move.pass) return -1;
        return history_.back().move.to;
    }

    // Optional pre-game placement phase (Junqi). Default engines start directly in play.
    virtual bool inSetup() const { return false; }
    virtual bool setupSwap(int a, int b) { (void)a; (void)b; return false; }
    virtual bool setupRandomize() { return false; }
    virtual bool setupStart() { return false; }

    // Archive/replay support. Initial states are empty for games with a fixed opening
    // position and engine-specific text for games with a pre-game setup (Junqi).
    virtual std::wstring archiveInitialState() const { return L""; }
    virtual bool restoreArchiveInitial(const std::wstring& code) { return code.empty(); }

    // Defensive fallback used by the UI only if an engine fails to produce a legal AI move.
    void forceResult(GameResult r, const std::wstring& why);

protected:
    GameType type_;
    AiDifficulty difficulty_ = AiDifficulty::Normal;
    bool over_ = false;
    GameResult result_ = GameResult::Ongoing;
    std::wstring reason_;
    std::vector<HistoryEntry> history_;
};

std::unique_ptr<GameEngine> createEngine(GameType type);

// Build a fresh engine and replay the first `count` archived moves. On failure the
// returned pointer is null and `error` (if supplied) explains why.
std::unique_ptr<GameEngine> buildEngineFromArchive(GameType type, AiDifficulty difficulty,
                                                   const std::wstring& initialState,
                                                   const std::vector<ArchiveMove>& moves, int count,
                                                   std::wstring* error = nullptr);
