#include "stms/api/server.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <functional>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <httplib.h>
#include <nlohmann/json.hpp>

#include "stms/api/errors.hpp"
#include "stms/services/ad_catalog.hpp"
#include "stms/services/ad_service.hpp"
#include "stms/services/simulation_service.hpp"
#include "stms/services/source_service.hpp"
#include "stms/util/ids.hpp"

namespace stms::api {

using nlohmann::json;

namespace {

constexpr const char* kApiPrefix = "/api/v1";
constexpr std::size_t kMaxBodyBytes = 1024 * 1024;  // 1 MiB is plenty for lab inputs.
constexpr int kDefaultEventLimit = 100;
constexpr int kDefaultTraceLimit = 200;

std::string trim_copy(const std::string& text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) --end;
    return text.substr(begin, end - begin);
}

std::string lowercase(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string utc_log_timestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t seconds = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
#if defined(_WIN32)
    gmtime_s(&utc, &seconds);
#else
    gmtime_r(&seconds, &utc);
#endif
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02dT%02d:%02d:%02dZ", utc.tm_year + 1900,
                  utc.tm_mon + 1, utc.tm_mday, utc.tm_hour, utc.tm_min, utc.tm_sec);
    return buffer;
}

// Strict base-10 integer parse: the whole string must be a number in range.
bool parse_integer(const std::string& text, long long& out) {
    if (text.empty() || text.size() > 20) return false;
    std::size_t index = 0;
    bool negative = false;
    if (text[0] == '-') {
        negative = true;
        index = 1;
        if (text.size() == 1) return false;
    }
    unsigned long long value = 0;
    const unsigned long long limit = negative ? 9223372036854775808ULL : 9223372036854775807ULL;
    for (; index < text.size(); ++index) {
        const char c = text[index];
        if (c < '0' || c > '9') return false;
        const unsigned long long digit = static_cast<unsigned long long>(c - '0');
        if (value > (limit - digit) / 10ULL) return false;
        value = value * 10ULL + digit;
    }
    if (negative) {
        if (value == 9223372036854775808ULL) {
            out = (-9223372036854775807LL - 1);
        } else {
            out = -static_cast<long long>(value);
        }
    } else {
        out = static_cast<long long>(value);
    }
    return true;
}

ApiError query_error(const std::string& field, const std::string& message) {
    return api::ApiError(400, "VALIDATION_ERROR", message,
                         json{{"field", field}, {"fields", json::array({field})}});
}

// Reads an optional integer query parameter. Returns `fallback` when absent.
long long query_int(const httplib::Request& req, const std::string& key, long long fallback,
                    long long min_value, long long max_value) {
    if (!req.has_param(key)) return fallback;
    const std::string raw = req.get_param_value(key);
    long long value = 0;
    if (!parse_integer(raw, value)) {
        throw query_error(key, key + " must be an integer between " + std::to_string(min_value) +
                                   " and " + std::to_string(max_value));
    }
    if (value < min_value || value > max_value) {
        throw query_error(key, key + " must be an integer between " + std::to_string(min_value) +
                                   " and " + std::to_string(max_value));
    }
    return value;
}

int path_int(const httplib::Request& req, const std::string& name, long long max_value,
             const std::string& label) {
    const auto found = req.path_params.find(name);
    long long value = 0;
    if (found == req.path_params.end() || !parse_integer(found->second, value) || value < 1 ||
        value > max_value) {
        throw api::ApiError(400, "VALIDATION_ERROR",
                            label + " must be a positive integer", json{{"field", name}});
    }
    return static_cast<int>(value);
}

std::string path_text(const httplib::Request& req, const std::string& name) {
    const auto found = req.path_params.find(name);
    if (found == req.path_params.end() || found->second.empty()) {
        throw api::ApiError(400, "VALIDATION_ERROR", name + " is required",
                            json{{"field", name}});
    }
    return found->second;
}

// Parses a JSON request body. Empty or malformed bodies become 400 errors.
json parse_body(const httplib::Request& req) {
    const std::string body = trim_copy(req.body);
    if (body.empty()) {
        throw api::ApiError(400, "INVALID_JSON", "Request body must be a JSON object",
                            json{{"field", "body"}});
    }
    try {
        return json::parse(body);
    } catch (const json::parse_error& error) {
        throw api::ApiError(400, "INVALID_JSON", "Request body is not valid JSON",
                            json{{"field", "body"}, {"reason", error.what()}});
    }
}

void send_json(httplib::Response& res, const json& body, int status = 200) {
    res.status = status;
    res.set_content(body.dump(), "application/json; charset=utf-8");
}

}  // namespace

struct ApiServer::Impl {
    services::SimulationService& simulations;
    services::AdService& ads;
    services::SourceService& sources;
    ServerConfig config;
    httplib::Server server;
    // Serialises every handler: the services share one SQLite connection.
    std::mutex dispatch_mutex;
    int bound_port = 0;

    Impl(services::SimulationService& sim, services::AdService& ad, services::SourceService& src,
         ServerConfig cfg)
        : simulations(sim), ads(ad), sources(src), config(std::move(cfg)) {}

    // Wraps a handler with error translation so every failure leaves the API as
    // the standard JSON envelope, never an HTML/plain-text body.
    httplib::Server::Handler guarded(std::function<void(const httplib::Request&, httplib::Response&)> fn) {
        return [this, fn = std::move(fn)](const httplib::Request& req, httplib::Response& res) {
            std::lock_guard<std::mutex> lock(dispatch_mutex);
            try {
                fn(req, res);
            } catch (const api::ApiError& error) {
                send_json(res, error.body(), error.status);
            } catch (const std::exception& error) {
                std::fprintf(stderr, "[stms] unhandled error on %s %s: %s\n", req.method.c_str(),
                             req.path.c_str(), error.what());
                std::fflush(stderr);
                send_json(res,
                          {{"error",
                            {{"code", "INTERNAL_ERROR"},
                             {"message", "An unexpected internal error occurred"},
                             {"details", json::object()}}}},
                          500);
            }
        };
    }

    std::string algorithm_source(const std::string& algorithm, int module_hint) {
        const json* operation = nullptr;
        int module = 0;
        if (module_hint >= 1 && module_hint <= 10) {
            operation = services::ad_find_operation(module_hint, algorithm);
            module = module_hint;
        } else {
            for (int candidate = 1; candidate <= 10 && operation == nullptr; ++candidate) {
                operation = services::ad_find_operation(candidate, algorithm);
                module = candidate;
            }
        }
        if (operation == nullptr) {
            throw api::not_found("ALGORITHM_NOT_FOUND",
                                 "No catalogued algorithm named '" + algorithm + "'",
                                 json{{"algorithm", algorithm}});
        }
        (void)module;
        const std::string source_id = operation->value("source_id", std::string());
        const std::string symbol = operation->value("symbol", std::string());
        json source = sources.source_for_algorithm(algorithm, source_id, symbol);
        source["module_number"] = (*operation).value("module_number", 0);
        return source.dump();
    }

    void configure() {
        server.set_payload_max_length(kMaxBodyBytes);
        server.set_read_timeout(10, 0);
        server.set_write_timeout(15, 0);
        server.set_idle_interval(0, 200000);

        httplib::Headers defaults = {
            {"Access-Control-Allow-Origin", config.frontend_origin},
            {"Vary", "Origin"},
            {"Access-Control-Allow-Methods", "GET, POST, OPTIONS"},
            {"Access-Control-Allow-Headers", "Content-Type"},
            {"Access-Control-Max-Age", "600"},
            {"X-Content-Type-Options", "nosniff"},
            {"Cache-Control", "no-store"},
        };
        server.set_default_headers(defaults);

        // Preflight + per-request correlation id (echoed in the response and in
        // the access log line).
        server.set_pre_routing_handler(
            [](const httplib::Request& req, httplib::Response& res) {
                res.set_header("X-Request-Id", util::generate_id("req-"));
                if (req.method == "OPTIONS") {
                    res.status = 204;
                    return httplib::Server::HandlerResponse::Handled;
                }
                return httplib::Server::HandlerResponse::Unhandled;
            });

        // Requests from an unexpected Origin get no CORS grant even though the
        // default header lists the configured origin only; browsers from any
        // other origin therefore cannot read the response.
        server.set_post_routing_handler([](const httplib::Request& req, httplib::Response& res) {
            const std::string origin = req.get_header_value("Origin");
            if (!origin.empty() && origin != res.get_header_value("Access-Control-Allow-Origin")) {
                res.headers.erase("Access-Control-Allow-Origin");
            }
            (void)res;
        });

        if (config.log_requests) {
            server.set_logger([](const httplib::Request& req, const httplib::Response& res) {
                const std::string request_id = res.get_header_value("X-Request-Id");
                std::fprintf(stderr, "[stms] %s request_id=%s %s %s -> %d (%zu bytes)\n",
                             utc_log_timestamp().c_str(),
                             request_id.empty() ? "-" : request_id.c_str(), req.method.c_str(),
                             req.path.c_str(), res.status, res.body.size());
                std::fflush(stderr);
            });
        }

        server.set_exception_handler(
            [](const httplib::Request& req, httplib::Response& res, std::exception_ptr ep) {
                std::string reason = "unknown error";
                try {
                    if (ep) std::rethrow_exception(ep);
                } catch (const std::exception& error) {
                    reason = error.what();
                } catch (...) {
                }
                std::fprintf(stderr, "[stms] exception on %s %s: %s\n", req.method.c_str(),
                             req.path.c_str(), reason.c_str());
                std::fflush(stderr);
                res.status = 500;
                res.set_content(
                    json{{"error",
                          {{"code", "INTERNAL_ERROR"},
                           {"message", "An unexpected internal error occurred"},
                           {"details", json::object()}}}}
                        .dump(),
                    "application/json; charset=utf-8");
            });

        // Unknown routes and other transport-level failures still answer JSON.
        server.set_error_handler([](const httplib::Request& req, httplib::Response& res) {
            if (res.status < 400) return;
            if (!res.body.empty() && res.get_header_value("Content-Type").find("json") !=
                                         std::string::npos) {
                return;
            }
            if (res.status == 404) {
                send_json(res,
                          {{"error",
                            {{"code", "NOT_FOUND"},
                             {"message", "No API route matches " + req.method + " " + req.path},
                             {"details", json{{"method", req.method}, {"path", req.path}}}}}},
                          404);
                return;
            }
            const int status = res.status;
            std::string code = "REQUEST_ERROR";
            std::string message = "The request could not be processed";
            if (status == 400) {
                code = "BAD_REQUEST";
                message = "The request was malformed";
            } else if (status == 413) {
                code = "PAYLOAD_TOO_LARGE";
                message = "Request body exceeds the 1 MiB limit";
            } else if (status == 405) {
                code = "METHOD_NOT_ALLOWED";
                message = "HTTP method is not supported for this route";
            } else if (status >= 500) {
                code = "INTERNAL_ERROR";
                message = "An unexpected internal error occurred";
            }
            send_json(res, {{"error", {{"code", code}, {"message", message}, {"details", json::object()}}}},
                      status);
        });

        register_routes();
    }

    void register_routes() {
        const std::string base = kApiPrefix;

        // ------------------------------------------------------------ health
        // Lightweight root liveness probe for Render/container platforms.
        // Intentionally exposes only availability metadata.
        server.Get("/health",
                   guarded([](const httplib::Request&, httplib::Response& res) {
                       send_json(res, {{"status", "ok"}, {"api_version", "v1"}});
                   }));

        server.Get(base + "/health",
                   guarded([this](const httplib::Request&, httplib::Response& res) {
                       send_json(res, simulations.health());
                   }));

        // --------------------------------------------------------- scenarios
        server.Get(base + "/scenarios",
                   guarded([this](const httplib::Request&, httplib::Response& res) {
                       send_json(res, simulations.list_scenarios());
                   }));

        server.Get(base + "/scenarios/:id",
                   guarded([this](const httplib::Request& req, httplib::Response& res) {
                       const int id =
                           path_int(req, "id", 1000000000LL, "scenario id");
                       send_json(res, simulations.get_scenario(id));
                   }));

        server.Get(base + "/scenarios/:id/network",
                   guarded([this](const httplib::Request& req, httplib::Response& res) {
                       const int id =
                           path_int(req, "id", 1000000000LL, "scenario id");
                       send_json(res, simulations.get_scenario_network(id));
                   }));

        // ------------------------------------------------------- simulations
        server.Get(base + "/simulations",
                   guarded([this](const httplib::Request& req, httplib::Response& res) {
                       const long long limit = query_int(req, "limit", 20, 1, 200);
                       send_json(res, simulations.list_runs(static_cast<int>(limit)));
                   }));

        server.Post(base + "/simulations",
                    guarded([this](const httplib::Request& req, httplib::Response& res) {
                        const json body = parse_body(req);
                        send_json(res, simulations.create_run(body));
                    }));

        // Must be registered before /simulations/:id so "compare" is not taken
        // for a run id.
        server.Get(base + "/simulations/compare",
                   guarded([this](const httplib::Request& req, httplib::Response& res) {
                       if (!req.has_param("ids")) {
                           throw query_error("ids", "ids is required: ids=run-a,run-b (2 to 4 run ids)");
                       }
                       const std::string raw = req.get_param_value("ids");
                       std::vector<std::string> ids;
                       std::size_t start = 0;
                       while (start <= raw.size()) {
                           const std::size_t comma = raw.find(',', start);
                           const std::size_t end = comma == std::string::npos ? raw.size() : comma;
                           std::string piece = trim_copy(raw.substr(start, end - start));
                           if (!piece.empty()) ids.push_back(std::move(piece));
                           if (comma == std::string::npos) break;
                           start = comma + 1;
                       }
                       send_json(res, simulations.compare(ids));
                   }));

        server.Get(base + "/simulations/:id",
                   guarded([this](const httplib::Request& req, httplib::Response& res) {
                       const std::string id = path_text(req, "id");
                       send_json(res, simulations.get_run(id));
                   }));

        server.Post(base + "/simulations/:id/start",
                    guarded([this](const httplib::Request& req, httplib::Response& res) {
                        send_json(res, simulations.start(path_text(req, "id")));
                    }));
        server.Post(base + "/simulations/:id/pause",
                    guarded([this](const httplib::Request& req, httplib::Response& res) {
                        send_json(res, simulations.pause(path_text(req, "id")));
                    }));
        server.Post(base + "/simulations/:id/resume",
                    guarded([this](const httplib::Request& req, httplib::Response& res) {
                        send_json(res, simulations.resume(path_text(req, "id")));
                    }));
        server.Post(base + "/simulations/:id/step",
                    guarded([this](const httplib::Request& req, httplib::Response& res) {
                        send_json(res, simulations.step(path_text(req, "id")));
                    }));
        server.Post(base + "/simulations/:id/stop",
                    guarded([this](const httplib::Request& req, httplib::Response& res) {
                        send_json(res, simulations.stop(path_text(req, "id")));
                    }));

        server.Get(base + "/simulations/:id/state",
                   guarded([this](const httplib::Request& req, httplib::Response& res) {
                       send_json(res, simulations.state(path_text(req, "id")));
                   }));

        server.Get(base + "/simulations/:id/events",
                   guarded([this](const httplib::Request& req, httplib::Response& res) {
                       const std::string id = path_text(req, "id");
                       const long long after_id = query_int(req, "after_id", 0, 0, 1000000000000LL);
                       const long long limit =
                           query_int(req, "limit", kDefaultEventLimit, 1, 500);
                       send_json(res,
                                 simulations.events(id, after_id, static_cast<int>(limit)));
                   }));

        server.Get(base + "/simulations/:id/trace",
                   guarded([this](const httplib::Request& req, httplib::Response& res) {
                       const std::string id = path_text(req, "id");
                       const long long after_sequence =
                           query_int(req, "after_sequence", 0, 0, 1000000000000LL);
                       const long long limit =
                           query_int(req, "limit", kDefaultTraceLimit, 1, 1000);
                       send_json(res, simulations.trace(id, after_sequence,
                                                        static_cast<int>(limit)));
                   }));

        server.Get(base + "/simulations/:id/metrics",
                   guarded([this](const httplib::Request& req, httplib::Response& res) {
                       send_json(res, simulations.metrics(path_text(req, "id")));
                   }));

        server.Get(base + "/simulations/:id/transitions",
                   guarded([this](const httplib::Request& req, httplib::Response& res) {
                       send_json(res, simulations.transitions(path_text(req, "id")));
                   }));

        // ------------------------------------------------------- ADS Lab API
        server.Get(base + "/ads/catalog",
                   guarded([this](const httplib::Request&, httplib::Response& res) {
                       send_json(res, ads.catalog());
                   }));

        server.Post(base + "/ads/execute",
                    guarded([this](const httplib::Request& req, httplib::Response& res) {
                        const json body = parse_body(req);
                        send_json(res, ads.execute(body));
                    }));

        server.Get(base + "/ads/executions",
                   guarded([this](const httplib::Request& req, httplib::Response& res) {
                       const long long limit = query_int(req, "limit", 20, 1, 100);
                       send_json(res, ads.list_executions(static_cast<int>(limit)));
                   }));

        // Curated code for one allow-listed algorithm (used by the ADS Lab code
        // panel). The algorithm name is looked up in the compiled-in catalog.
        server.Get(base + "/ads/source/:algorithm",
                   guarded([this](const httplib::Request& req, httplib::Response& res) {
                       const std::string algorithm = path_text(req, "algorithm");
                       long long hint = 0;
                       if (req.has_param("module_number")) {
                           hint = query_int(req, "module_number", 0, 1, 10);
                       }
                       res.set_content(algorithm_source(algorithm, static_cast<int>(hint)),
                                       "application/json; charset=utf-8");
                   }));

        // --------------------------------------------------- code explorer API
        server.Get(base + "/sources",
                   guarded([this](const httplib::Request&, httplib::Response& res) {
                       send_json(res, sources.list_files());
                   }));

        // Source ids are backend-relative paths with slashes, e.g.
        // "include/stms/ads/window.hpp", so the whole remainder is captured.
        server.Get(base + R"(/sources/(.+))",
                   guarded([this](const httplib::Request& req, httplib::Response& res) {
                       if (req.matches.size() < 2) {
                           throw api::not_found("SOURCE_NOT_FOUND", "No curated source file selected");
                       }
                       std::string id = req.matches[1].str();
                       // Browsers/HTTP clients may percent-encode path separators; the
                       // catalogue only ever holds plain ASCII ids.
                       if (id.find("..") != std::string::npos ||
                           id.find('\\') != std::string::npos) {
                           throw api::not_found("SOURCE_NOT_FOUND",
                                                "No curated source file with that id",
                                                json{{"id", id}});
                       }
                       send_json(res, sources.get_file(id));
                   }));
    }
};

ApiServer::ApiServer(services::SimulationService& simulations, services::AdService& ads,
                     services::SourceService& sources, ServerConfig config)
    : impl_(std::make_unique<Impl>(simulations, ads, sources, std::move(config))) {
    impl_->configure();
}

ApiServer::~ApiServer() {
    if (impl_) impl_->server.stop();
}

bool ApiServer::listen() {
    return impl_->server.listen(impl_->config.host, impl_->config.port);
}

int ApiServer::bind_to_any_port(const std::string& host) {
    impl_->bound_port = impl_->server.bind_to_any_port(host);
    return impl_->bound_port;
}

bool ApiServer::listen_after_bind() { return impl_->server.listen_after_bind(); }

void ApiServer::stop() { impl_->server.stop(); }

bool ApiServer::is_running() const { return impl_->server.is_running(); }

void ApiServer::wait_until_ready() { impl_->server.wait_until_ready(); }

int ApiServer::bound_port() const {
    return impl_->bound_port > 0 ? impl_->bound_port : impl_->config.port;
}

}  // namespace stms::api
