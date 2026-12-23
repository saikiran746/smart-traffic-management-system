#pragma once

#include <memory>
#include <string>

namespace stms::services {
class SimulationService;
class AdService;
class SourceService;
}  // namespace stms::services

namespace stms::api {

// ---------------------------------------------------------------------------
// Configuration for the local REST API server (see API_CONTRACT.md).
// ---------------------------------------------------------------------------
struct ServerConfig {
    std::string host = "127.0.0.1";
    int port = 8080;
    // Only this exact browser origin receives CORS headers. Never "*": the
    // API is bound to loopback and must not be callable from arbitrary sites.
    std::string frontend_origin = "http://localhost:5173";
    bool log_requests = true;
};

// ---------------------------------------------------------------------------
// HTTP layer over SimulationService, AdService and SourceService.
//
// All responses are JSON; failures use the standard envelope
// {"error":{"code","message","details"}}. Requests are dispatched through a
// single mutex so the shared SQLite connection never sees interleaved
// transactions from concurrent HTTP worker threads.
// ---------------------------------------------------------------------------
class ApiServer {
public:
    ApiServer(services::SimulationService& simulations, services::AdService& ads,
              services::SourceService& sources, ServerConfig config);
    ~ApiServer();

    ApiServer(const ApiServer&) = delete;
    ApiServer& operator=(const ApiServer&) = delete;

    // Binds to config.host:config.port and blocks until stop() is called.
    // Returns false when the port could not be bound.
    bool listen();

    // Test seams: bind an ephemeral port, then serve it on the calling thread.
    int bind_to_any_port(const std::string& host = "127.0.0.1");
    bool listen_after_bind();
    void stop();
    bool is_running() const;
    void wait_until_ready();
    int bound_port() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace stms::api
