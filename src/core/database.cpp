#include "database.h"
#include "../util.h"

#include <sqlite3.h>

namespace {

std::string U8(const std::wstring& s) { return util::toUtf8(s); }
std::wstring W(const unsigned char* p) { return p ? util::fromUtf8(reinterpret_cast<const char*>(p)) : L""; }

class Stmt {
public:
    Stmt(sqlite3* db, const char* sql) {
        if (sqlite3_prepare_v2(db, sql, -1, &st_, nullptr) != SQLITE_OK) st_ = nullptr;
    }
    ~Stmt() { if (st_) sqlite3_finalize(st_); }
    sqlite3_stmt* get() const { return st_; }
    bool ok() const { return st_ != nullptr; }
    void bindText(int i, const std::wstring& s) {
        std::string u = U8(s);
        sqlite3_bind_text(st_, i, u.c_str(), (int)u.size(), SQLITE_TRANSIENT);
    }
    void bindText(int i, const char* s) { sqlite3_bind_text(st_, i, s, -1, SQLITE_TRANSIENT); }
    void bindInt(int i, int v) { sqlite3_bind_int(st_, i, v); }
    void bindInt64(int i, long long v) { sqlite3_bind_int64(st_, i, v); }
    std::wstring colText(int i) const { return W(sqlite3_column_text(st_, i)); }
    int colInt(int i) const { return sqlite3_column_int(st_, i); }
    long long colInt64(int i) const { return sqlite3_column_int64(st_, i); }
private:
    sqlite3_stmt* st_ = nullptr;
};

} // namespace

Database::Database() = default;

Database::~Database() { close(); }

bool Database::exec(const char* sql) {
    return db_ && sqlite3_exec(db_, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
}

bool Database::initSchema() {
    const char* schema = R"SQL(
        CREATE TABLE IF NOT EXISTS games (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            game_type TEXT NOT NULL,
            game_name TEXT NOT NULL,
            human_label TEXT NOT NULL DEFAULT '',
            ai_label TEXT NOT NULL DEFAULT '',
            difficulty TEXT NOT NULL DEFAULT 'normal',
            result TEXT NOT NULL DEFAULT 'ongoing',
            reason TEXT NOT NULL DEFAULT '',
            winner TEXT NOT NULL DEFAULT '',
            started_at TEXT NOT NULL DEFAULT '',
            finished_at TEXT NOT NULL DEFAULT '',
            duration_sec INTEGER NOT NULL DEFAULT 0,
            move_count INTEGER NOT NULL DEFAULT 0
        );
        CREATE TABLE IF NOT EXISTS moves (
            game_id INTEGER NOT NULL,
            ply INTEGER NOT NULL,
            side TEXT NOT NULL,
            move_no INTEGER NOT NULL,
            from_sq TEXT NOT NULL DEFAULT '',
            to_sq TEXT NOT NULL DEFAULT '',
            notation TEXT NOT NULL DEFAULT '',
            PRIMARY KEY (game_id, ply),
            FOREIGN KEY (game_id) REFERENCES games(id) ON DELETE CASCADE
        );
        CREATE INDEX IF NOT EXISTS idx_games_type ON games(game_type);
        CREATE INDEX IF NOT EXISTS idx_games_started ON games(started_at);
        CREATE INDEX IF NOT EXISTS idx_moves_game ON moves(game_id, ply);
    )SQL";
    return exec(schema);
}

bool Database::ensureDifficultyColumn() {
    bool found = false;
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_, "PRAGMA table_info(games)", -1, &st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st) == SQLITE_ROW) {
            const unsigned char* name = sqlite3_column_text(st, 1);
            if (name && std::string(reinterpret_cast<const char*>(name)) == "difficulty") { found = true; break; }
        }
        sqlite3_finalize(st);
    }
    if (found) return true;
    return exec("ALTER TABLE games ADD COLUMN difficulty TEXT NOT NULL DEFAULT 'normal';");
}

bool Database::open(const std::string& path, std::wstring* error) {
    close();
    sqlite3* db = nullptr;
    int rc = sqlite3_open_v2(path.c_str(), &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nullptr);
    if (rc != SQLITE_OK) {
        if (error) *error = util::fromUtf8(db ? sqlite3_errmsg(db) : "无法打开数据库");
        if (db) sqlite3_close(db);
        return false;
    }
    db_ = db;
    sqlite3_busy_timeout(db_, 3000);
    exec("PRAGMA foreign_keys = ON;");
    exec("PRAGMA journal_mode = WAL;");
    exec("PRAGMA synchronous = NORMAL;");
    if (!initSchema()) {
        if (error) *error = util::fromUtf8(sqlite3_errmsg(db_));
        close();
        return false;
    }
    if (!ensureDifficultyColumn()) {
        if (error) *error = util::fromUtf8(sqlite3_errmsg(db_));
        close();
        return false;
    }
    available_ = true;
    return true;
}

void Database::close() {
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
    available_ = false;
}

long long Database::createGame(const std::wstring& typeKey, const std::wstring& gameName,
                               const std::wstring& humanLabel, const std::wstring& aiLabel,
                               const std::wstring& difficulty, const std::wstring& startedAt) {
    if (!available_) return 0;
    Stmt st(db_, "INSERT INTO games(game_type,game_name,human_label,ai_label,difficulty,result,started_at) VALUES(?,?,?,?,?, 'ongoing', ?)");
    if (!st.ok()) return 0;
    st.bindText(1, typeKey);
    st.bindText(2, gameName);
    st.bindText(3, humanLabel);
    st.bindText(4, aiLabel);
    st.bindText(5, difficulty);
    st.bindText(6, startedAt);
    if (sqlite3_step(st.get()) != SQLITE_DONE) return 0;
    return sqlite3_last_insert_rowid(db_);
}

bool Database::addMove(long long gameId, int ply, bool human, const std::wstring& fromSq,
                       const std::wstring& toSq, const std::wstring& notation) {
    if (!available_ || gameId <= 0) return false;
    Stmt st(db_, "INSERT OR REPLACE INTO moves(game_id,ply,side,move_no,from_sq,to_sq,notation) VALUES(?,?,?,?,?,?,?)");
    if (!st.ok()) return false;
    st.bindInt64(1, gameId);
    st.bindInt(2, ply);
    st.bindText(3, human ? "H" : "A");
    st.bindInt(4, (ply + 1) / 2);
    st.bindText(5, fromSq);
    st.bindText(6, toSq);
    st.bindText(7, notation);
    if (sqlite3_step(st.get()) != SQLITE_DONE) return false;
    Stmt up(db_, "UPDATE games SET move_count=? WHERE id=? AND move_count<?");
    if (up.ok()) {
        up.bindInt(1, ply);
        up.bindInt64(2, gameId);
        up.bindInt(3, ply);
        sqlite3_step(up.get());
    }
    return true;
}

bool Database::finishGame(long long gameId, const std::wstring& result, const std::wstring& reason,
                          const std::wstring& winner, const std::wstring& finishedAt,
                          int durationSec, int moveCount) {
    if (!available_ || gameId <= 0) return false;
    Stmt st(db_, "UPDATE games SET result=?,reason=?,winner=?,finished_at=?,duration_sec=?,move_count=? WHERE id=?");
    if (!st.ok()) return false;
    st.bindText(1, result);
    st.bindText(2, reason);
    st.bindText(3, winner);
    st.bindText(4, finishedAt);
    st.bindInt(5, durationSec);
    st.bindInt(6, moveCount);
    st.bindInt64(7, gameId);
    return sqlite3_step(st.get()) == SQLITE_DONE;
}

bool Database::truncateMoves(long long gameId, int remaining) {
    if (!available_ || gameId <= 0) return false;
    if (remaining < 0) remaining = 0;
    Stmt del(db_, "DELETE FROM moves WHERE game_id=? AND ply>?");
    if (!del.ok()) return false;
    del.bindInt64(1, gameId);
    del.bindInt(2, remaining);
    if (sqlite3_step(del.get()) != SQLITE_DONE) return false;
    Stmt up(db_, "UPDATE games SET move_count=? WHERE id=?");
    if (!up.ok()) return false;
    up.bindInt(1, remaining);
    up.bindInt64(2, gameId);
    return sqlite3_step(up.get()) == SQLITE_DONE;
}

bool Database::deleteGame(long long gameId) {
    if (!available_ || gameId <= 0) return false;
    exec("BEGIN IMMEDIATE;");
    Stmt dm(db_, "DELETE FROM moves WHERE game_id=?");
    if (dm.ok()) { dm.bindInt64(1, gameId); sqlite3_step(dm.get()); }
    Stmt dg(db_, "DELETE FROM games WHERE id=?");
    if (dg.ok()) { dg.bindInt64(1, gameId); sqlite3_step(dg.get()); }
    exec("COMMIT;");
    return true;
}

std::vector<GameRecord> Database::listGames(const std::wstring& typeFilter, int limit) const {
    std::vector<GameRecord> out;
    if (!available_) return out;
    std::string sql = "SELECT id,game_type,game_name,human_label,ai_label,result,reason,winner,difficulty,started_at,finished_at,move_count,duration_sec FROM games";
    if (!typeFilter.empty()) sql += " WHERE game_type=?";
    sql += " ORDER BY id DESC LIMIT ?";
    Stmt st(db_, sql.c_str());
    if (!st.ok()) return out;
    int idx = 1;
    if (!typeFilter.empty()) st.bindText(idx++, typeFilter);
    st.bindInt(idx, limit);
    while (sqlite3_step(st.get()) == SQLITE_ROW) {
        GameRecord r;
        r.id = st.colInt64(0);
        r.typeKey = st.colText(1);
        r.gameName = st.colText(2);
        r.humanLabel = st.colText(3);
        r.aiLabel = st.colText(4);
        r.result = st.colText(5);
        r.reason = st.colText(6);
        r.winner = st.colText(7);
        r.difficulty = st.colText(8);
        r.startedAt = st.colText(9);
        r.finishedAt = st.colText(10);
        r.moveCount = st.colInt(11);
        r.durationSec = st.colInt(12);
        out.push_back(std::move(r));
    }
    return out;
}

std::vector<MoveRecord> Database::moves(long long gameId) const {
    std::vector<MoveRecord> out;
    if (!available_) return out;
    Stmt st(db_, "SELECT ply,side,from_sq,to_sq,notation FROM moves WHERE game_id=? ORDER BY ply ASC");
    if (!st.ok()) return out;
    st.bindInt64(1, gameId);
    while (sqlite3_step(st.get()) == SQLITE_ROW) {
        MoveRecord m;
        m.ply = st.colInt(0);
        m.human = st.colText(1) == L"H";
        m.fromSq = st.colText(2);
        m.toSq = st.colText(3);
        m.notation = st.colText(4);
        out.push_back(std::move(m));
    }
    return out;
}

Stats Database::stats(const std::wstring& typeFilter) const {
    Stats s;
    if (!available_) return s;
    std::string sql = "SELECT result, COUNT(*) FROM games";
    if (!typeFilter.empty()) sql += " WHERE game_type=?";
    sql += " GROUP BY result";
    Stmt st(db_, sql.c_str());
    if (!st.ok()) return s;
    if (!typeFilter.empty()) st.bindText(1, typeFilter);
    while (sqlite3_step(st.get()) == SQLITE_ROW) {
        std::wstring result = st.colText(0);
        int n = st.colInt(1);
        s.total += n;
        if (result == L"human_win") s.humanWins += n;
        else if (result == L"ai_win") s.aiWins += n;
        else if (result == L"draw") s.draws += n;
        else s.unfinished += n;
    }
    return s;
}
