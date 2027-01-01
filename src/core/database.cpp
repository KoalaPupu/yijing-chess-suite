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

bool ColumnExists(sqlite3* db, const char* table, const char* column) {
    if (!db) return false;
    std::string sql = std::string("PRAGMA table_info(") + table + ")";
    sqlite3_stmt* st = nullptr;
    bool found = false;
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st) == SQLITE_ROW) {
            const unsigned char* name = sqlite3_column_text(st, 1);
            if (name && std::string(reinterpret_cast<const char*>(name)) == column) { found = true; break; }
        }
        sqlite3_finalize(st);
    }
    return found;
}

bool AddColumnIfMissing(sqlite3* db, const char* table, const char* column, const char* ddl) {
    if (ColumnExists(db, table, column)) return true;
    return sqlite3_exec(db, ddl, nullptr, nullptr, nullptr) == SQLITE_OK;
}

bool ParseCellText(const std::wstring& text, int& out) {
    if (text.empty()) return false;
    long long value = 0;
    for (wchar_t ch : text) {
        if (ch < L'0' || ch > L'9') return false;
        value = value * 10 + (ch - L'0');
        if (value > 100000) return false;
    }
    out = (int)value;
    return true;
}

int PromoFromNotation(const std::wstring& notation) {
    size_t pos = notation.find(L'=');
    if (pos == std::wstring::npos) return 0;
    if (pos + 1 >= notation.size()) return -1;
    switch (notation[pos + 1]) {
    case L'N': return 2;
    case L'B': return 3;
    case L'R': return 4;
    case L'Q': return 5;
    default: return -1;
    }
}

GameRecord ReadGameRow(sqlite3_stmt* st) {
    GameRecord r;
    r.id = sqlite3_column_int64(st, 0);
    r.typeKey = W(sqlite3_column_text(st, 1));
    r.gameName = W(sqlite3_column_text(st, 2));
    r.humanLabel = W(sqlite3_column_text(st, 3));
    r.aiLabel = W(sqlite3_column_text(st, 4));
    r.result = W(sqlite3_column_text(st, 5));
    r.reason = W(sqlite3_column_text(st, 6));
    r.winner = W(sqlite3_column_text(st, 7));
    r.difficulty = W(sqlite3_column_text(st, 8));
    r.startedAt = W(sqlite3_column_text(st, 9));
    r.finishedAt = W(sqlite3_column_text(st, 10));
    r.moveCount = sqlite3_column_int(st, 11);
    r.durationSec = sqlite3_column_int(st, 12);
    r.archiveVersion = sqlite3_column_int(st, 13);
    r.initialState = W(sqlite3_column_text(st, 14));
    r.sourceGameId = sqlite3_column_int64(st, 15);
    r.sourcePly = sqlite3_column_int(st, 16);
    return r;
}

const char* kGameSelect = "SELECT id,game_type,game_name,human_label,ai_label,result,reason,winner,difficulty,"
                           "started_at,finished_at,move_count,duration_sec,archive_version,initial_state,"
                           "source_game_id,source_ply FROM games";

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
            move_count INTEGER NOT NULL DEFAULT 0,
            archive_version INTEGER NOT NULL DEFAULT 1,
            initial_state TEXT NOT NULL DEFAULT '',
            source_game_id INTEGER NOT NULL DEFAULT 0,
            source_ply INTEGER NOT NULL DEFAULT 0
        );
        CREATE TABLE IF NOT EXISTS moves (
            game_id INTEGER NOT NULL,
            ply INTEGER NOT NULL,
            side TEXT NOT NULL,
            move_no INTEGER NOT NULL,
            from_sq TEXT NOT NULL DEFAULT '',
            to_sq TEXT NOT NULL DEFAULT '',
            notation TEXT NOT NULL DEFAULT '',
            from_cell INTEGER NOT NULL DEFAULT -1,
            to_cell INTEGER NOT NULL DEFAULT -1,
            promo INTEGER NOT NULL DEFAULT 0,
            is_pass INTEGER NOT NULL DEFAULT 0,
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

bool Database::ensureArchiveColumns() {
    if (!AddColumnIfMissing(db_, "games", "archive_version",
                            "ALTER TABLE games ADD COLUMN archive_version INTEGER NOT NULL DEFAULT 1;")) return false;
    if (!AddColumnIfMissing(db_, "games", "initial_state",
                            "ALTER TABLE games ADD COLUMN initial_state TEXT NOT NULL DEFAULT '';")) return false;
    if (!AddColumnIfMissing(db_, "games", "source_game_id",
                            "ALTER TABLE games ADD COLUMN source_game_id INTEGER NOT NULL DEFAULT 0;")) return false;
    if (!AddColumnIfMissing(db_, "games", "source_ply",
                            "ALTER TABLE games ADD COLUMN source_ply INTEGER NOT NULL DEFAULT 0;")) return false;
    if (!AddColumnIfMissing(db_, "moves", "from_cell",
                            "ALTER TABLE moves ADD COLUMN from_cell INTEGER NOT NULL DEFAULT -1;")) return false;
    if (!AddColumnIfMissing(db_, "moves", "to_cell",
                            "ALTER TABLE moves ADD COLUMN to_cell INTEGER NOT NULL DEFAULT -1;")) return false;
    if (!AddColumnIfMissing(db_, "moves", "promo",
                            "ALTER TABLE moves ADD COLUMN promo INTEGER NOT NULL DEFAULT 0;")) return false;
    if (!AddColumnIfMissing(db_, "moves", "is_pass",
                            "ALTER TABLE moves ADD COLUMN is_pass INTEGER NOT NULL DEFAULT 0;")) return false;

    // Upgrade v1.0/v1.1 archives, which only kept the old from_sq/to_sq columns.
    // Junqi cannot be reconstructed because the original hidden setup was never stored.
    std::vector<std::pair<long long, std::wstring>> legacy;
    {
        Stmt q(db_, "SELECT id,game_type FROM games WHERE archive_version < 2");
        if (!q.ok()) return false;
        while (sqlite3_step(q.get()) == SQLITE_ROW) {
            legacy.emplace_back(q.colInt64(0), q.colText(1));
        }
    }
    struct ParsedMove { int ply; int fromCell; int toCell; int promo; int pass; };
    for (const auto& game : legacy) {
        long long gid = game.first;
        const std::wstring& typeKey = game.second;
        if (typeKey == L"junqi") continue;
        std::vector<ParsedMove> parsed;
        bool ok = true;
        {
            Stmt mv(db_, "SELECT ply,from_sq,to_sq,notation FROM moves WHERE game_id=? ORDER BY ply ASC");
            if (!mv.ok()) return false;
            mv.bindInt64(1, gid);
            while (sqlite3_step(mv.get()) == SQLITE_ROW) {
                int ply = mv.colInt(0);
                std::wstring fromSq = mv.colText(1);
                std::wstring toSq = mv.colText(2);
                std::wstring notation = mv.colText(3);
                bool isPass = typeKey == L"go" &&
                              (notation == L"停一手" || (fromSq.empty() && toSq.empty()));
                int fromCell = -1, toCell = -1;
                if (!isPass) {
                    if (!ParseCellText(fromSq, fromCell) || !ParseCellText(toSq, toCell)) { ok = false; break; }
                }
                int promo = 0;
                if (typeKey == L"chess") {
                    promo = PromoFromNotation(notation);
                    if (promo < 0) { ok = false; break; }
                }
                parsed.push_back({ply, fromCell, toCell, promo, isPass ? 1 : 0});
            }
        }
        if (!ok) continue;
        for (const ParsedMove& m : parsed) {
            Stmt up(db_, "UPDATE moves SET from_cell=?,to_cell=?,promo=?,is_pass=? WHERE game_id=? AND ply=?");
            if (!up.ok()) return false;
            up.bindInt(1, m.fromCell);
            up.bindInt(2, m.toCell);
            up.bindInt(3, m.promo);
            up.bindInt(4, m.pass);
            up.bindInt64(5, gid);
            up.bindInt(6, m.ply);
            if (sqlite3_step(up.get()) != SQLITE_DONE) { ok = false; break; }
        }
        if (!ok) continue;
        Stmt ver(db_, "UPDATE games SET archive_version=2 WHERE id=?");
        if (!ver.ok()) return false;
        ver.bindInt64(1, gid);
        if (sqlite3_step(ver.get()) != SQLITE_DONE) return false;
    }
    return true;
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
    if (!ensureArchiveColumns()) {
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
                               const std::wstring& difficulty, const std::wstring& startedAt,
                               int archiveVersion, const std::wstring& initialState,
                               long long sourceGameId, int sourcePly) {
    if (!available_) return 0;
    Stmt st(db_, "INSERT INTO games(game_type,game_name,human_label,ai_label,difficulty,result,started_at,"
                 "archive_version,initial_state,source_game_id,source_ply) VALUES(?,?,?,?,?, 'ongoing', ?, ?, ?, ?, ?)");
    if (!st.ok()) return 0;
    st.bindText(1, typeKey);
    st.bindText(2, gameName);
    st.bindText(3, humanLabel);
    st.bindText(4, aiLabel);
    st.bindText(5, difficulty);
    st.bindText(6, startedAt);
    st.bindInt(7, archiveVersion);
    st.bindText(8, initialState);
    st.bindInt64(9, sourceGameId);
    st.bindInt(10, sourcePly);
    if (sqlite3_step(st.get()) != SQLITE_DONE) return 0;
    return sqlite3_last_insert_rowid(db_);
}

bool Database::addMove(long long gameId, int ply, bool human, const std::wstring& fromSq,
                       const std::wstring& toSq, const std::wstring& notation,
                       int fromCell, int toCell, int promo, bool pass) {
    if (!available_ || gameId <= 0) return false;
    Stmt st(db_, "INSERT OR REPLACE INTO moves(game_id,ply,side,move_no,from_sq,to_sq,notation,"
                 "from_cell,to_cell,promo,is_pass) VALUES(?,?,?,?,?,?,?,?,?,?,?)");
    if (!st.ok()) return false;
    st.bindInt64(1, gameId);
    st.bindInt(2, ply);
    st.bindText(3, human ? "H" : "A");
    st.bindInt(4, (ply + 1) / 2);
    st.bindText(5, fromSq);
    st.bindText(6, toSq);
    st.bindText(7, notation);
    st.bindInt(8, fromCell);
    st.bindInt(9, toCell);
    st.bindInt(10, promo);
    st.bindInt(11, pass ? 1 : 0);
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

bool Database::reopenGame(long long gameId) {
    if (!available_ || gameId <= 0) return false;
    Stmt st(db_, "UPDATE games SET result='ongoing',reason='',winner='',finished_at='',move_count=("
                 "SELECT COUNT(*) FROM moves WHERE game_id=games.id) WHERE id=?");
    if (!st.ok()) return false;
    st.bindInt64(1, gameId);
    return sqlite3_step(st.get()) == SQLITE_DONE;
}

std::vector<GameRecord> Database::listGames(const std::wstring& typeFilter, int limit) const {
    std::vector<GameRecord> out;
    if (!available_) return out;
    std::string sql = kGameSelect;
    if (!typeFilter.empty()) sql += " WHERE game_type=?";
    sql += " ORDER BY id DESC LIMIT ?";
    Stmt st(db_, sql.c_str());
    if (!st.ok()) return out;
    int idx = 1;
    if (!typeFilter.empty()) st.bindText(idx++, typeFilter);
    st.bindInt(idx, limit);
    while (sqlite3_step(st.get()) == SQLITE_ROW) {
        out.push_back(ReadGameRow(st.get()));
    }
    return out;
}

bool Database::gameById(long long gameId, GameRecord* out) const {
    if (!out) return false;
    if (!available_ || gameId <= 0) return false;
    std::string sql = std::string(kGameSelect) + " WHERE id=? LIMIT 1";
    Stmt st(db_, sql.c_str());
    if (!st.ok()) return false;
    st.bindInt64(1, gameId);
    if (sqlite3_step(st.get()) != SQLITE_ROW) return false;
    *out = ReadGameRow(st.get());
    return true;
}

std::vector<MoveRecord> Database::moves(long long gameId) const {
    std::vector<MoveRecord> out;
    if (!available_) return out;
    Stmt st(db_, "SELECT ply,side,from_sq,to_sq,notation,from_cell,to_cell,promo,is_pass "
                 "FROM moves WHERE game_id=? ORDER BY ply ASC");
    if (!st.ok()) return out;
    st.bindInt64(1, gameId);
    while (sqlite3_step(st.get()) == SQLITE_ROW) {
        MoveRecord m;
        m.ply = st.colInt(0);
        m.human = st.colText(1) == L"H";
        m.fromSq = st.colText(2);
        m.toSq = st.colText(3);
        m.notation = st.colText(4);
        m.fromCell = st.colInt(5);
        m.toCell = st.colInt(6);
        m.promo = st.colInt(7);
        m.pass = st.colInt(8) != 0;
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
