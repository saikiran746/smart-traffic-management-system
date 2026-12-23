#include "stms/services/ad_service.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

#include "ad_internal.hpp"
#include "stms/api/errors.hpp"
#include "stms/services/ad_catalog.hpp"
#include "stms/util/ids.hpp"

namespace stms::services {

using json = nlohmann::json;

namespace {

using Handler = adlab::ExecResult (*)(const json&, adlab::FieldErrors&);

const std::unordered_map<std::string, Handler>& handler_table() {
    static const std::unordered_map<std::string, Handler> table = {
        // Module 1 - hashing, sliding window and two pointers
        {"CHAINING_DEMO", &adlab::h_chaining},
        {"OPEN_ADDRESSING_DEMO", &adlab::h_open_addressing},
        {"MAX_SUM_FIXED_WINDOW", &adlab::h_max_sum_fixed_window},
        {"MIN_SUBARRAY_LEN", &adlab::h_min_subarray_len},
        {"PAIR_SUM", &adlab::h_pair_sum},
        {"MAX_SUBARRAY_KADANE", &adlab::h_kadane},
        // Module 2 - linked list basics
        {"SINGLY_LINKED_LIST", &adlab::h_singly_list},
        {"DOUBLY_LINKED_LIST", &adlab::h_doubly_list},
        {"CIRCULAR_LINKED_LIST", &adlab::h_circular_list},
        // Module 3 - linked list algorithms
        {"REVERSE_LIST", &adlab::h_reverse_list},
        {"FLOYD_CYCLE", &adlab::h_floyd_cycle},
        {"MERGE_SORTED_LISTS", &adlab::h_merge_sorted_lists},
        {"ADD_TWO_NUMBERS", &adlab::h_add_two_numbers},
        {"INTERSECT_SORTED_LISTS", &adlab::h_intersect_sorted_lists},
        {"FLATTEN_MULTILEVEL", &adlab::h_flatten_multilevel},
        // Module 4 - stacks
        {"LINKED_STACK_OPS", &adlab::h_linked_stack_ops},
        {"MIN_STACK_OPS", &adlab::h_min_stack_ops},
        {"BALANCED_SYMBOLS", &adlab::h_balanced_symbols},
        {"INFIX_TO_POSTFIX", &adlab::h_infix_to_postfix},
        {"EVALUATE_POSTFIX", &adlab::h_evaluate_postfix},
        // Module 5 - monotonic stack and queues
        {"NEXT_GREATER_ELEMENT", &adlab::h_next_greater},
        {"NEXT_SMALLER_ELEMENT", &adlab::h_next_smaller},
        {"LINKED_QUEUE_OPS", &adlab::h_linked_queue_ops},
        {"STACK_USING_QUEUES", &adlab::h_stack_using_queues},
        {"QUEUE_USING_STACKS", &adlab::h_queue_using_stacks},
        // Module 6 - binary tree
        {"BUILD_AND_TRAVERSE", &adlab::h_build_and_traverse},
        // Module 7 - binary search tree
        {"BST_OPERATIONS", &adlab::h_bst_operations},
        // Module 8 - balanced trees
        {"AVL_OPERATIONS", &adlab::h_avl_operations},
        {"RED_BLACK_OPERATIONS", &adlab::h_rb_operations},
        {"COMPARE_AVL_RB", &adlab::h_compare_avl_rb},
        // Module 9 - heaps
        {"BUILD_HEAP", &adlab::h_build_heap},
        {"HEAP_INSERT_EXTRACT", &adlab::h_heap_insert_extract},
        {"HEAP_SORT", &adlab::h_heap_sort},
        {"CONVERT_HEAP", &adlab::h_convert_heap},
        // Module 10 - priority queues
        {"PRIORITY_QUEUE_OPS", &adlab::h_priority_queue_ops},
        {"HEAP_SORT_REQUESTS", &adlab::h_heap_sort_requests},
    };
    return table;
}

std::string lowercase(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// Any top-level field that looks like an attempt to send source code is
// rejected with an explicit security message. The endpoint never compiles or
// interprets user C++: callers may only name a catalogued algorithm.
bool looks_like_source_field(const std::string& key) {
    static const char* kTokens[] = {"code", "source", "cpp", "cxx", "compile", "program",
                                    "script", "snippet", "language", "sourcecode", "source_code"};
    const std::string lower = lowercase(key);
    for (const char* token : kTokens) {
        if (lower.find(token) != std::string::npos) return true;
    }
    return false;
}

json parse_or_raw(const std::string& text) {
    try {
        return json::parse(text);
    } catch (const std::exception&) {
        return json(text);
    }
}

std::string complexity_field(const json& operation, const char* key, const char* fallback) {
    if (operation.contains("complexity") && operation.at("complexity").is_object() &&
        operation.at("complexity").contains(key) && operation.at("complexity").at(key).is_string()) {
        return operation.at("complexity").at(key).get<std::string>();
    }
    return fallback;
}

}  // namespace

struct AdService::Impl {
    explicit Impl(persistence::AdsRepository& repo) : executions(repo) {}
    persistence::AdsRepository& executions;
};

AdService::AdService(persistence::Database& db, persistence::AdsRepository& executions)
    : impl_(std::make_unique<Impl>(executions)) {
    (void)db;  // The database is owned by the composition root; executions uses the repository.
}

AdService::~AdService() = default;

json AdService::catalog() const {
    // Return a defensive copy of the compiled-in catalogue (10 modules,
    // 11 topics, 36 allow-listed algorithms).
    return ad_catalog();
}

json AdService::execute(const json& request) {
    adlab::FieldErrors errors;
    if (!request.is_object()) {
        errors.add("request", "Request body must be a JSON object with module_number, algorithm, "
                              "operation and input fields.");
        errors.raise();
    }

    for (auto it = request.begin(); it != request.end(); ++it) {
        const std::string& key = it.key();
        if (key == "module_number" || key == "algorithm" || key == "operation" || key == "input") {
            continue;
        }
        if (looks_like_source_field(key)) {
            errors.add(key, "Field '" + key +
                                "' is not accepted: the ADS Lab never compiles, evaluates or accepts "
                                "user-supplied source code. Choose an allow-listed algorithm and send "
                                "validated JSON input only.");
        } else {
            errors.add(key, "Unknown field '" + key +
                                "'; allowed fields are module_number, algorithm, operation and input.");
        }
    }

    long long module_number = 0;
    if (!request.contains("module_number")) {
        errors.add("module_number", "module_number is required");
    } else if (!adlab::read_int_value(request.at("module_number"), module_number)) {
        errors.add("module_number", "module_number must be an integer between 1 and 10");
    } else if (module_number < 1 || module_number > 10) {
        errors.add("module_number", "module_number must be an integer between 1 and 10");
    }

    std::string algorithm;
    if (!request.contains("algorithm")) {
        errors.add("algorithm", "algorithm is required");
    } else if (!request.at("algorithm").is_string()) {
        errors.add("algorithm", "algorithm must be a string naming a catalogued algorithm");
    } else {
        algorithm = request.at("algorithm").get<std::string>();
        if (algorithm.empty() || algorithm.size() > 64) {
            errors.add("algorithm", "algorithm must be between 1 and 64 characters");
        }
    }

    std::string operation_name = "RUN";
    if (request.contains("operation")) {
        if (!request.at("operation").is_string()) {
            errors.add("operation", "operation must be the string 'RUN'");
        } else {
            operation_name = request.at("operation").get<std::string>();
            if (operation_name != "RUN") {
                errors.add("operation", "Unsupported operation '" +
                                            operation_name.substr(0, 32) +
                                            "'; the only supported operation is 'RUN'");
            }
        }
    }

    json input = json::object();
    if (request.contains("input")) {
        if (!request.at("input").is_object()) {
            errors.add("input", "input must be a JSON object containing the algorithm's named fields");
        } else {
            input = request.at("input");
        }
    }

    if (errors.any()) errors.raise();

    const int module = static_cast<int>(module_number);
    const json* operation = ad_find_operation(module, algorithm);
    if (operation == nullptr) {
        throw api::ApiError(
            400, "UNSUPPORTED_ALGORITHM",
            "Algorithm '" + algorithm + "' is not in the allow-listed ADS catalog for module " +
                std::to_string(module) + ". Only statically compiled catalogued algorithms can run.",
            json{{"field", "algorithm"}, {"module_number", module}, {"algorithm", algorithm}});
    }

    const auto& table = handler_table();
    const auto handler = table.find(algorithm);
    if (handler == table.end()) {
        // Every catalogued algorithm must have a compiled handler; a mismatch
        // is a server build problem, never a user error.
        throw api::ApiError(500, "INTERNAL_ERROR",
                            "Catalogued algorithm '" + algorithm + "' has no compiled handler.",
                            json{{"algorithm", algorithm}});
    }

    const auto started = std::chrono::steady_clock::now();
    adlab::ExecResult result = handler->second(input, errors);
    const auto elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(
                                std::chrono::steady_clock::now() - started)
                                .count();
    if (errors.any()) errors.raise();

    json trace = result.trace.finish();
    const std::string source_id = operation->value("source_id", std::string());
    const std::string symbol = operation->value("symbol", std::string());
    const json complexity = {{"time", complexity_field(*operation, "time", "See algorithm")},
                             {"space", complexity_field(*operation, "space", "See algorithm")},
                             {"explanation", complexity_field(*operation, "explanation", "")}};

    const std::string execution_id = util::generate_id("ads-");
    const std::string created_at = persistence::utc_now();

    json response = {{"execution_id", execution_id},
                     {"module_number", module},
                     {"algorithm", algorithm},
                     {"operation", "RUN"},
                     {"output", result.output},
                     {"trace", trace},
                     {"complexity", complexity},
                     {"source_id", source_id},
                     {"symbol", symbol},
                     {"input", input},
                     {"elapsed_us", elapsed_us},
                     {"created_at_utc", created_at}};

    persistence::StoredAlgorithmExecution stored;
    stored.id = execution_id;
    stored.module_number = module;
    stored.algorithm_name = algorithm;
    stored.operation_name = "RUN";
    stored.input_json = input.dump();
    stored.output_json = response.at("output").dump();
    stored.trace_json = trace.dump();
    stored.time_complexity = complexity.at("time").get<std::string>();
    stored.space_complexity = complexity.at("space").get<std::string>();
    stored.elapsed_us = elapsed_us;
    stored.created_at_utc = created_at;
    impl_->executions.insert_execution(stored);

    return response;
}

json AdService::list_executions(int limit) {
    const int clamped = std::clamp(limit, 1, 100);
    const std::vector<persistence::StoredAlgorithmExecution> rows =
        impl_->executions.list_executions(clamped);
    json items = json::array();
    for (const persistence::StoredAlgorithmExecution& row : rows) {
        items.push_back({{"execution_id", row.id},
                         {"module_number", row.module_number},
                         {"algorithm", row.algorithm_name},
                         {"operation", row.operation_name},
                         {"input", parse_or_raw(row.input_json)},
                         {"output", parse_or_raw(row.output_json)},
                         {"trace", parse_or_raw(row.trace_json)},
                         {"complexity",
                          {{"time", row.time_complexity}, {"space", row.space_complexity}}},
                         {"elapsed_us", row.elapsed_us},
                         {"created_at_utc", row.created_at_utc}});
    }
    return json{{"items", items}, {"count", items.size()}, {"limit", clamped}};
}

}  // namespace stms::services
