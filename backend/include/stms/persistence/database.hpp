#pragma once

#include <stdexcept>
#include <string>

struct sqlite3;
struct sqlite3_stmt;

namespace stms::persistence {

class SqliteError : public std::runtime_error {
public:
    explicit SqliteError(const std::string& message) : std::runtime_error(message) {}
};

// Thin RAII wrapper around the SQLite C API. Every connection enables
// PRAGMA foreign_keys = ON and uses prepared statements for all values.
class Database {
public:
    explicit Database(const std::string& path);
    ~Database();

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    sqlite3* handle() const { return db_; }

    // Runs one or more statements (used for schema/seed scripts). No values
    // are ever concatenated into SQL for user input.
    void execute_script(const std::string& sql);
    void exec(const std::string& sql);

    long long last_insert_rowid() const;
    int changes() const;

    // Checks a user query result for errors and converts failures to SqliteError.
    void check(int result_code, const std::string& context) const;

private:
    sqlite3* db_ = nullptr;
};

// Prepared statement guarded by RAII. Parameter indices are 1-based.
class Statement {
public:
    Statement(Database& db, const std::string& sql);
    ~Statement();

    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    Statement& bind(int index, int value);
    Statement& bind(int index, long value);
    Statement& bind(int index, long long value);
    Statement& bind(int index, double value);
    Statement& bind(int index, const std::string& value);
    Statement& bind(int index, bool value);
    Statement& bind_null(int index);

    // Returns true when a row is available, false when finished.
    bool step();
    void reset();
    void execute();  // steps to completion for INSERT/UPDATE/DELETE

    bool is_null(int column) const;
    int column_int(int column) const;
    long long column_int64(int column) const;
    double column_double(int column) const;
    std::string column_text(int column) const;

private:
    Database& db_;
    sqlite3_stmt* stmt_ = nullptr;
};

// RAII transaction: rolls back on destruction unless commit() succeeded.
class Transaction {
public:
    explicit Transaction(Database& db);
    ~Transaction();
    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;

    void commit();

private:
    Database& db_;
    bool active_ = true;
};

// Reads a whole text file, throwing std::runtime_error on failure.
std::string read_text_file(const std::string& path);

// Applies the baseline schema (version 1) if not already applied. Existing
// user data is never dropped: the schema script is idempotent and recorded in
// schema_migrations once.
void apply_migrations(Database& db, const std::string& schema_sql_path);

// Applies the seed script (idempotent: seed rows use INSERT OR IGNORE).
void apply_seed(Database& db, const std::string& seed_sql_path);

}  // namespace stms::persistence
