#pragma once

#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <utility>

namespace stms::api {

// ---------------------------------------------------------------------------
// Transport-level error raised by services and rendered by the HTTP layer as
// {"error": {"code", "message", "details"}} with the matching status code.
// ---------------------------------------------------------------------------
class ApiError : public std::runtime_error {
public:
    ApiError(int http_status, std::string error_code, const std::string& message,
             nlohmann::json error_details = nlohmann::json::object())
        : std::runtime_error(message),
          status(http_status),
          code(std::move(error_code)),
          details(std::move(error_details)) {}

    int status = 500;
    std::string code;
    nlohmann::json details;

    nlohmann::json body() const {
        return nlohmann::json{{"error",
                               {{"code", code}, {"message", what()}, {"details", details}}}};
    }
};

inline ApiError validation_error(const std::string& message, const std::string& field) {
    return ApiError(400, "VALIDATION_ERROR", message,
                    nlohmann::json{{"field", field}, {"fields", nlohmann::json::array({field})}});
}

inline ApiError not_found(const std::string& code, const std::string& message,
                          nlohmann::json details = nlohmann::json::object()) {
    return ApiError(404, code, message, std::move(details));
}

inline ApiError conflict(const std::string& code, const std::string& message,
                         nlohmann::json details = nlohmann::json::object()) {
    return ApiError(409, code, message, std::move(details));
}

inline ApiError bad_request(const std::string& code, const std::string& message,
                            nlohmann::json details = nlohmann::json::object()) {
    return ApiError(400, code, message, std::move(details));
}

inline ApiError internal_error(const std::string& message) {
    return ApiError(500, "INTERNAL_ERROR", message);
}

}  // namespace stms::api
