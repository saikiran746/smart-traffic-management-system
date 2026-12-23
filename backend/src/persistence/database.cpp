#include "stms/persistence/database.hpp"

#include <sqlite3.h>

#include <chrono>
#include <ctime>
#include <fstream>
#include <sstream>

namespace stms::persistence {

namespace {

std::string utc_now_iso8601() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &time);
#else
    gmtime_r(&time, &utc);
#endif
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &utc);
    return buffer;
}

}  // namespace

Database::Database(const std::string& path) {
    const int flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX;
    const int rc = sqlite3_open_v2(path.c_str(), &db_, flags, nullptr);
    if (rc != SQLITE_OK) {
        const std::string message = db_ != nullptr ? sqlite3_errmsg(db_) : "unknown open failure";
        if (db_ != nullptr) sqlite3_close(db_);
        db_ = nullptr;
        throw SqliteError("Cannot open SQLite database '" + path + "': " + message);
    }
    sqlite3_busy_timeout(db_, 5000);
    // Foreign keys are disabled by default in SQLite and must be enabled for
    // every connection.
    exec("PRAGMA foreign_keys = ON");
    exec("PRAGMA journal_mode = WAL");
    exec("PRAGMA synchronous = NORMAL");
}

Database::~Database() {
    if (db_ != nullptr) sqlite3_close(db_);
}

void Database::check(int result_code, const std::string& context) const {
    if (result_code == SQLITE_OK || result_code == SQLITE_DONE || result_code == SQLITE_ROW) return;
    const std::string message = db_ != nullptr ? sqlite3_errmsg(db_) : "database closed";
    throw SqliteError(context + ": " + message + " (code " + std::to_string(result_code) + ")");
}

void Database::execute_script(const std::string& sql) {
    char* error = nullptr;
    const int rc = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &error);
    if (rc != SQLITE_OK) {
        std::string message = error != nullptr ? error : "unknown SQL error";
        if (error != nullptr) sqlite3_free(error);
        throw SqliteError("SQL script failed: " + message);
    }
}

void Database::exec(const std::string& sql) {
    char* error = nullptr;
    const int rc = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &error);
    if (rc != SQLITE_OK) {
        std::string message = error != nullptr ? error : "unknown SQL error";
        if (error != nullptr) sqlite3_free(error);
        throw SqliteError("SQL failed: " + message);
    }
}

long long Database::last_insert_rowid() const { return static_cast<long long>(sqlite3_last_insert_rowid(db_)); }
int Database::changes() const { return sqlite3_changes(db_); }

Statement::Statement(Database& db, const std::string& sql) : db_(db) {
    const int rc = sqlite3_prepare_v2(db.handle(), sql.c_str(), -1, &stmt_, nullptr);
    if (rc != SQLITE_OK) {
        db.check(rc, "Prepare failed for: " + sql.substr(0, 120));
    }
}

Statement::~Statement() {
    if (stmt_ != nullptr) sqlite3_finalize(stmt_);
}

Statement& Statement::bind(int index, int value) {
    db_.check(sqlite3_bind_int(stmt_, index, value), "bind int");
    return *this;
}

Statement& Statement::bind(int index, long value) {
    // int64_t is `long` on LP64 Linux but `long long` on Windows LLP64.
    if constexpr (sizeof(long) == sizeof(sqlite3_int64)) {
        db_.check(sqlite3_bind_int64(stmt_, index, static_cast<sqlite3_int64>(value)),
                  "bind long");
    } else {
        db_.check(sqlite3_bind_int(stmt_, index, static_cast<int>(value)), "bind long");
    }
    return *this;
}

Statement& Statement::bind(int index, long long value) {
    db_.check(sqlite3_bind_int64(stmt_, index, static_cast<sqlite3_int64>(value)),
              "bind int64");
    return *this;
}

Statement& Statement::bind(int index, double value) {
    db_.check(sqlite3_bind_double(stmt_, index, value), "bind double");
    return *this;
}

Statement& Statement::bind(int index, const std::string& value) {
    db_.check(sqlite3_bind_text(stmt_, index, value.c_str(), static_cast<int>(value.size()),
                                SQLITE_TRANSIENT),
              "bind text");
    return *this;
}

Statement& Statement::bind(int index, bool value) {
    db_.check(sqlite3_bind_int(stmt_, index, value ? 1 : 0), "bind bool");
    return *this;
}

Statement& Statement::bind_null(int index) {
    db_.check(sqlite3_bind_null(stmt_, index), "bind null");
    return *this;
}

bool Statement::step() {
    const int rc = sqlite3_step(stmt_);
    if (rc == SQLITE_ROW) return true;
    if (rc == SQLITE_DONE) return false;
    db_.check(rc, "Statement step failed");
    return false;
}

void Statement::reset() {
    sqlite3_reset(stmt_);
    sqlite3_clear_bindings(stmt_);
}

void Statement::execute() {
    const int rc = sqlite3_step(stmt_);
    if (rc != SQLITE_DONE && rc != SQLITE_ROW) db_.check(rc, "Statement execute failed");
    sqlite3_reset(stmt_);
    sqlite3_clear_bindings(stmt_);
}

bool Statement::is_null(int column) const { return sqlite3_column_type(stmt_, column) == SQLITE_NULL; }
int Statement::column_int(int column) const { return sqlite3_column_int(stmt_, column); }
long long Statement::column_int64(int column) const { return sqlite3_column_int64(stmt_, column); }
double Statement::column_double(int column) const { return sqlite3_column_double(stmt_, column); }

std::string Statement::column_text(int column) const {
    const unsigned char* text = sqlite3_column_text(stmt_, column);
    if (text == nullptr) return "";
    return std::string(reinterpret_cast<const char*>(text),
                       static_cast<std::size_t>(sqlite3_column_bytes(stmt_, column)));
}

Transaction::Transaction(Database& db) : db_(db) {
    db_.exec("BEGIN IMMEDIATE");
}

Transaction::~Transaction() {
    if (active_) {
        try {
            db_.exec("ROLLBACK");
        } catch (...) {
            // Destructors must not throw.
        }
    }
}

void Transaction::commit() {
    db_.exec("COMMIT");
    active_ = false;
}

std::string read_text_file(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot read file: " + path);
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

void apply_migrations(Database& db, const std::string& schema_sql_path) {
    // Ensure the migrations table exists before querying it.
    db.exec(
        "CREATE TABLE IF NOT EXISTS schema_migrations ("
        "version INTEGER PRIMARY KEY, applied_at_utc TEXT NOT NULL)");

    bool baseline_applied = false;
    {
        Statement check(db, "SELECT 1 FROM schema_migrations WHERE version = 1");
        baseline_applied = check.step();
    }
    if (!baseline_applied) {
        // Version 1 is the baseline schema. It is written with IF NOT EXISTS so
        // existing databases created from an earlier dump are not destroyed.
        db.execute_script(read_text_file(schema_sql_path));
        Statement insert(db,
                         "INSERT OR IGNORE INTO schema_migrations (version, applied_at_utc) "
                         "VALUES (1, ?)");
        insert.bind(1, utc_now_iso8601());
        insert.execute();
    }
    db.exec("PRAGMA user_version = 1");
}

void apply_seed(Database& db, const std::string& seed_sql_path) {
    // Seed rows use INSERT OR IGNORE with explicit ids, so re-running the seed
    // never duplicates or overwrites user-edited scenarios.
    db.execute_script(read_text_file(seed_sql_path));
}

}  // namespace stms::persistence
