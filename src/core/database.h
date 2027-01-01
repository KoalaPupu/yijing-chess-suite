#pragma once

#include <string>
#include <vector>

struct sqlite3;

struct GameRecord {
    long long id = 0;
    std::wstring typeKey;
    std::wstring gameName;
    std::wstring humanLabel;
    std::wstring aiLabel;
    std::wstring result;      // ongoing / human_win / ai_win / draw / abandoned
    std::wstring reason;
    std::wstring winner;      // human / ai / draw
    std::wstring difficulty;  // easy / normal / hard
    std::wstring startedAt;
    std::wstring finishedAt;
    int moveCount = 0;
    int durationSec = 0;
    // v1.2 archive fields. archiveVersion 2 records carry raw moves and can be
    // replayed or resumed; version 1 records are the legacy text-only format.
    int archiveVersion = 1;
    std::wstring initialState;
    long long sourceGameId = 0;
    int sourcePly = 0;
};

struct MoveRecord {
    int ply = 0;
    bool human = true;
    std::wstring fromSq;
    std::wstring toSq;
    std::wstring notation;
    int fromCell = -1;
    int toCell = -1;
    int promo = 0;
    bool pass = false;
};

struct Stats {
    int total = 0;
    int humanWins = 0;
    int aiWins = 0;
    int draws = 0;
    int unfinished = 0;
};

// SQLite archive of every game and every move.
class Database {
public:
    Database();
    ~Database();

    bool open(const std::string& path, std::wstring* error = nullptr);
    void close();
    bool available() const { return available_; }

    long long createGame(const std::wstring& typeKey, const std::wstring& gameName,
                         const std::wstring& humanLabel, const std::wstring& aiLabel,
                         const std::wstring& difficulty, const std::wstring& startedAt,
                         int archiveVersion = 1, const std::wstring& initialState = L"",
                         long long sourceGameId = 0, int sourcePly = 0);
    bool addMove(long long gameId, int ply, bool human, const std::wstring& fromSq,
                 const std::wstring& toSq, const std::wstring& notation,
                 int fromCell = -1, int toCell = -1, int promo = 0, bool pass = false);
    bool finishGame(long long gameId, const std::wstring& result, const std::wstring& reason,
                    const std::wstring& winner, const std::wstring& finishedAt,
                    int durationSec, int moveCount);
    bool truncateMoves(long long gameId, int remaining);
    bool deleteGame(long long gameId);
    // Turn an unfinished record back into a live "ongoing" game (断点续下).
    bool reopenGame(long long gameId);

    std::vector<GameRecord> listGames(const std::wstring& typeFilter = L"", int limit = 500) const;
    bool gameById(long long gameId, GameRecord* out) const;
    std::vector<MoveRecord> moves(long long gameId) const;
    Stats stats(const std::wstring& typeFilter = L"") const;

private:
    sqlite3* db_ = nullptr;
    bool available_ = false;

    bool exec(const char* sql);
    bool initSchema();
    bool ensureDifficultyColumn();
    bool ensureArchiveColumns();
};
