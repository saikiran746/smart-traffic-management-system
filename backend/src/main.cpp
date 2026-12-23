// STMS composition root: environment configuration, SQLite bootstrap and the
// local loopback HTTP server. Simulation only - this process never talks to
// traffic hardware or any external service.

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#endif

#include "stms/api/server.hpp"
#include "stms/persistence/database.hpp"
#include "stms/persistence/repositories.hpp"
#include "stms/services/ad_service.hpp"
#include "stms/services/simulation_service.hpp"
#include "stms/services/source_service.hpp"

namespace {

namespace fs = std::filesystem;

std::optional<std::string> env_value(const char* name) {
    const char* raw = std::getenv(name);
    if (raw == nullptr) return std::nullopt;
    std::string value(raw);
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front())) != 0) {
        value.erase(value.begin());
    }
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back())) != 0) {
        value.pop_back();
    }
    if (value.empty()) return std::nullopt;
    return value;
}

bool parse_port(const std::string& text, int& port) {
    if (text.empty() || text.size() > 5) return false;
    int value = 0;
    for (char c : text) {
        if (c < '0' || c > '9') return false;
        value = value * 10 + (c - '0');
    }
    if (value < 1 || value > 65535) return false;
    port = value;
    return true;
}

fs::path executable_dir() {
#if defined(_WIN32)
    std::vector<wchar_t> buffer(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length > 0 && length < buffer.size()) {
        return fs::path(std::wstring(buffer.data(), length)).parent_path();
    }
#endif
    return fs::current_path();
}

// Walks from start upward looking for a repo-relative marker path.
std::optional<fs::path> find_upwards(const fs::path& start, const fs::path& marker) {
    std::error_code ec;
    fs::path dir = fs::weakly_canonical(start, ec);
    if (ec) dir = start;
    for (int depth = 0; depth < 6; ++depth) {
        if (fs::exists(dir / marker, ec)) return dir;
        if (!dir.has_parent_path() || dir.parent_path() == dir) break;
        dir = dir.parent_path();
    }
    return std::nullopt;
}

std::string help_text(const char* exe) {
    return std::string("Smart Traffic Management System (simulation only)\n\nUsage: ") + exe +
           "\n\nEnvironment:\n"
           "  STMS_API_HOST        bind address (default 127.0.0.1, or 0.0.0.0 when PORT is set)\n"
           "  STMS_API_PORT        listen port 1-65535 (default 8080)\n"
           "  PORT                 platform listen port (Render); used when STMS_API_PORT is unset\n"
           "  STMS_FRONTEND_ORIGIN single allowed CORS origin (default http://localhost:5173)\n"
           "  STMS_CORS_ORIGINS    alias for STMS_FRONTEND_ORIGIN (single origin only)\n"
           "  STMS_DATABASE_PATH   SQLite file (default <repo>/data/stms.db)\n"
           "  STMS_DB_PATH         alias for STMS_DATABASE_PATH\n"
           "  STMS_SCHEMA_PATH     override database/schema.sql location\n"
           "  STMS_SEED_PATH       override database/seed.sql location\n";
}

bool valid_origin(const std::string& origin) {
    if (origin.empty() || origin.find('*') != std::string::npos ||
        origin.find(',') != std::string::npos) {
        return false;
    }
    const std::size_t scheme_end = origin.rfind("https://", 0) == 0   ? 8
                                   : origin.rfind("http://", 0) == 0 ? 7
                                                                     : 0;
    if (scheme_end == 0 || origin.size() <= scheme_end) return false;
    for (std::size_t i = scheme_end; i < origin.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(origin[i]);
        if (std::isspace(c) != 0 || c == '/') return false;
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            std::cout << help_text(argv[0]);
            return 0;
        }
        std::cerr << "Unknown argument: " << arg << "\n" << help_text(argv[0]);
        return 2;
    }

    try {
        // ---------------------------------------------------------- config
        stms::api::ServerConfig config;
        const auto platform_port = env_value("PORT");
        if (const auto host = env_value("STMS_API_HOST")) {
            config.host = *host;
        } else if (platform_port.has_value()) {
            // Render and most container platforms inject PORT and expect the
            // service to listen on all interfaces.
            config.host = "0.0.0.0";
        }
        const char* port_env_name = "STMS_API_PORT";
        std::optional<std::string> port_text = env_value("STMS_API_PORT");
        if (!port_text.has_value() && platform_port.has_value()) {
            port_text = platform_port;
            port_env_name = "PORT";
        }
        if (port_text.has_value()) {
            if (!parse_port(*port_text, config.port)) {
                std::cerr << port_env_name << " must be an integer between 1 and 65535\n";
                return 2;
            }
        }
        if (const auto origin = env_value("STMS_FRONTEND_ORIGIN")) {
            config.frontend_origin = *origin;
        } else if (const auto origin = env_value("STMS_CORS_ORIGINS")) {
            config.frontend_origin = *origin;
        }
        while (!config.frontend_origin.empty() && config.frontend_origin.back() == '/') {
            config.frontend_origin.pop_back();
        }
        if (!valid_origin(config.frontend_origin)) {
            std::cerr << "STMS_FRONTEND_ORIGIN must be a single http:// or https:// origin "
                         "(scheme and host only; no path, wildcard or comma-separated list)\n";
            return 2;
        }

        // -------------------------------------------------------- locations
        const fs::path exe_dir = executable_dir();
        std::optional<fs::path> repo_root = find_upwards(exe_dir, fs::path("database") / "schema.sql");
        if (!repo_root.has_value()) {
            repo_root = find_upwards(fs::current_path(), fs::path("database") / "schema.sql");
        }

        fs::path schema_path;
        fs::path seed_path;
        if (const auto override_schema = env_value("STMS_SCHEMA_PATH")) {
            schema_path = *override_schema;
        } else if (repo_root.has_value()) {
            schema_path = *repo_root / "database" / "schema.sql";
        } else {
            schema_path = fs::current_path() / "database" / "schema.sql";
        }
        if (const auto override_seed = env_value("STMS_SEED_PATH")) {
            seed_path = *override_seed;
        } else {
            seed_path = schema_path.parent_path() / "seed.sql";
        }
        std::error_code ec;
        if (!fs::exists(schema_path, ec)) {
            std::cerr << "Cannot find database schema at " << schema_path.string()
                      << ". Run from the repository or set STMS_SCHEMA_PATH.\n";
            return 2;
        }
        if (!fs::exists(seed_path, ec)) {
            std::cerr << "Cannot find database seed at " << seed_path.string()
                      << ". Set STMS_SEED_PATH if it lives elsewhere.\n";
            return 2;
        }

        fs::path db_path;
        if (const auto override_db = env_value("STMS_DATABASE_PATH")) {
            db_path = *override_db;
        } else if (const auto alias_db = env_value("STMS_DB_PATH")) {
            db_path = *alias_db;
        } else if (repo_root.has_value()) {
            db_path = *repo_root / "data" / "stms.db";
        } else {
            db_path = fs::current_path() / "data" / "stms.db";
        }
        if (db_path.has_parent_path()) fs::create_directories(db_path.parent_path(), ec);

        // --------------------------------------------- persistence + services
        stms::persistence::Database db(db_path.string());
        stms::persistence::apply_migrations(db, schema_path.string());
        stms::persistence::apply_seed(db, seed_path.string());

        stms::persistence::SqliteScenarioRepository scenario_repo(db);
        stms::persistence::SqliteRunRepository run_repo(db);
        stms::persistence::SqliteAdsRepository ads_repo(db);

        stms::services::SimulationService simulations(db, scenario_repo, run_repo);
        stms::services::AdService ads(db, ads_repo);
        stms::services::SourceService sources;

        stms::api::ApiServer server(simulations, ads, sources, config);

        std::cerr << "[stms] Smart Traffic Management System backend (simulation only)\n"
                  << "[stms] database: " << db_path.string() << "\n"
                  << "[stms] listening on http://" << config.host << ":" << config.port
                  << " (API base /api/v1)\n"
                  << "[stms] allowed frontend origin: " << config.frontend_origin << "\n";
        std::cerr.flush();

        if (!server.listen()) {
            std::cerr << "[stms] Failed to listen on " << config.host << ":" << config.port
                      << " (port already in use or address not available?)\n";
            return 1;
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "[stms] Fatal startup error: " << error.what() << "\n";
        return 1;
    }
}
