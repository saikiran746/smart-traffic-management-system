#pragma once

// Internal helpers shared by the ADS Lab handler translation units. Not part of
// the public include tree.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "stms/api/errors.hpp"

namespace stms::services::adlab {

using json = nlohmann::json;

// ---------------------------------------------------------------------------
// Field validation accumulated across one execute request.
// ---------------------------------------------------------------------------
struct FieldErrors {
    json fields = json::object();
    std::vector<std::string> order;

    void add(const std::string& field, const std::string& message) {
        if (!fields.contains(field)) {
            fields[field] = message;
            order.push_back(field);
        }
    }
    bool any() const { return !order.empty(); }

    [[noreturn]] void raise() const {
        throw api::ApiError(400, "VALIDATION_ERROR", fields.at(order.front()).get<std::string>(),
                            json{{"field", order.front()}, {"fields", fields}});
    }
};

inline std::string field_path(const std::string& base, const std::string& key) {
    return base.empty() ? key : base + "." + key;
}

inline void reject_unknown(const json& obj, std::initializer_list<const char*> allowed,
                           FieldErrors& errors, const std::string& base = "") {
    if (!obj.is_object()) return;
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        bool ok = false;
        for (const char* name : allowed) {
            if (it.key() == name) {
                ok = true;
                break;
            }
        }
        if (!ok) errors.add(field_path(base, it.key()), "Unknown field '" + it.key() + "'");
    }
}

inline bool read_int_value(const json& value, long long& out) {
    if (value.is_boolean() || !value.is_number_integer()) return false;
    if (value.is_number_unsigned()) {
        const auto unsigned_value = value.get<unsigned long long>();
        if (unsigned_value > 9007199254740991ULL) return false;
        out = static_cast<long long>(unsigned_value);
        return true;
    }
    out = value.get<long long>();
    return true;
}

inline long long get_int(const json& obj, const char* key, FieldErrors& errors, bool required,
                         long long fallback, long long min_value, long long max_value,
                         const std::string& base = "") {
    const std::string path = field_path(base, key);
    if (!obj.contains(key)) {
        if (required) errors.add(path, std::string(key) + " is required");
        return fallback;
    }
    long long value = 0;
    if (!read_int_value(obj.at(key), value)) {
        errors.add(path, std::string(key) + " must be an integer");
        return fallback;
    }
    if (value < min_value || value > max_value) {
        errors.add(path, std::string(key) + " must be between " + std::to_string(min_value) +
                            " and " + std::to_string(max_value));
        return fallback;
    }
    return value;
}

inline std::string get_string(const json& obj, const char* key, FieldErrors& errors, bool required,
                              const std::string& fallback, std::size_t min_len,
                              std::size_t max_len, const std::string& base = "") {
    const std::string path = field_path(base, key);
    if (!obj.contains(key)) {
        if (required) errors.add(path, std::string(key) + " is required");
        return fallback;
    }
    if (!obj.at(key).is_string()) {
        errors.add(path, std::string(key) + " must be a string");
        return fallback;
    }
    const std::string text = obj.at(key).get<std::string>();
    if (text.size() < min_len || text.size() > max_len) {
        errors.add(path, std::string(key) + " must be between " + std::to_string(min_len) +
                            " and " + std::to_string(max_len) + " characters");
        return fallback;
    }
    return text;
}

struct IntArrayResult {
    std::vector<int> values;
    bool ok = false;
};

// Reads an array of integers. When the field is missing and not required, the
// result is an empty vector when min_items == 0, or `default_size` zeros.
inline IntArrayResult read_int_array(const json& obj, const char* key, FieldErrors& errors,
                                     bool required, std::size_t min_items, std::size_t max_items,
                                     long long min_value, long long max_value,
                                     std::size_t default_size = 0,
                                     const std::string& base = "") {
    IntArrayResult result;
    const std::string path = field_path(base, key);
    if (!obj.contains(key)) {
        if (required) {
            errors.add(path, std::string(key) + " is required");
            return result;
        }
        if (default_size > 0) {
            if (min_items > default_size || max_items < default_size) {
                errors.add(path, std::string(key) + " has an invalid default size");
                return result;
            }
            result.values.assign(default_size, 0);
            result.ok = true;
        } else {
            result.ok = (min_items == 0);
        }
        return result;
    }
    const json& arr = obj.at(key);
    if (!arr.is_array()) {
        errors.add(path, std::string(key) + " must be an array of integers");
        return result;
    }
    if (arr.size() < min_items || arr.size() > max_items) {
        errors.add(path, std::string(key) + " must contain between " + std::to_string(min_items) +
                            " and " + std::to_string(max_items) + " items");
        return result;
    }
    result.values.reserve(arr.size());
    bool valid = true;
    for (std::size_t i = 0; i < arr.size(); ++i) {
        long long value = 0;
        if (!read_int_value(arr[i], value)) {
            errors.add(path, std::string(key) + "[" + std::to_string(i) +
                                 "] must be an integer");
            valid = false;
            continue;
        }
        if (value < min_value || value > max_value) {
            errors.add(path, std::string(key) + "[" + std::to_string(i) +
                                 "] must be between " + std::to_string(min_value) + " and " +
                                 std::to_string(max_value));
            valid = false;
            continue;
        }
        result.values.push_back(static_cast<int>(value));
    }
    result.ok = valid;
    return result;
}

inline void require_sorted_ascending(const std::vector<int>& values, const char* key,
                                     FieldErrors& errors, const std::string& base = "") {
    for (std::size_t i = 1; i < values.size(); ++i) {
        if (values[i] < values[i - 1]) {
            errors.add(field_path(base, key),
                       std::string(key) + " must be sorted in ascending order (index " +
                           std::to_string(i) + " is smaller than index " + std::to_string(i - 1) +
                           ")");
            return;
        }
    }
}

inline void require_sorted_operations(const json& in, const std::vector<int>& values,
                                      const char* key, FieldErrors& errors) {
    // Read the raw array again so type errors are only reported once.
    if (!in.contains(key) || !in.at(key).is_array()) return;
    for (std::size_t i = 1; i < values.size(); ++i) {
        if (values[i] < values[i - 1]) {
            errors.add(key, std::string(key) + " must be sorted in ascending order (index " +
                                std::to_string(i) + " is smaller than index " + std::to_string(i - 1) +
                                ")");
            return;
        }
    }
}

// ---------------------------------------------------------------------------
// Trace builder. Every step has sequence/action/explanation plus extra state.
// ---------------------------------------------------------------------------
struct TraceBuilder {
    json steps = json::array();

    void add(const std::string& action, const std::string& explanation,
             json extra = json::object()) {
        json step = {{"sequence", static_cast<int>(steps.size()) + 1},
                     {"action", action},
                     {"explanation", explanation}};
        if (extra.is_object()) {
            for (auto it = extra.begin(); it != extra.end(); ++it) step[it.key()] = it.value();
        }
        steps.push_back(std::move(step));
    }

    json finish() { return std::move(steps); }
};

struct ExecResult {
    json output = json::object();
    TraceBuilder trace;
};

// ---------------------------------------------------------------------------
// Small formatting helpers
// ---------------------------------------------------------------------------
inline std::string format_number(double value) {
    if (std::fabs(value - std::round(value)) < 1e-9) {
        char buffer[64];
        std::snprintf(buffer, sizeof(buffer), "%.0f", std::round(value));
        return buffer;
    }
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.10g", value);
    return buffer;
}

inline double round_to(double value, int decimals) {
    const double factor = std::pow(10.0, decimals);
    return std::round(value * factor) / factor;
}

inline std::string join_ints(const std::vector<int>& values) {
    std::string out = "[";
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i > 0) out += ", ";
        out += std::to_string(values[i]);
    }
    out += "]";
    return out;
}

inline std::string join_strings(const std::vector<std::string>& values) {
    std::string out;
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i > 0) out += ", ";
        out += values[i];
    }
    return out;
}

inline std::vector<std::string> split_whitespace(const std::string& text) {
    std::vector<std::string> tokens;
    std::size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
        const std::size_t start = i;
        while (i < text.size() && !std::isspace(static_cast<unsigned char>(text[i]))) ++i;
        if (i > start) tokens.push_back(text.substr(start, i - start));
    }
    return tokens;
}

// ===========================================================================
// Handler declarations (implemented across ad_handlers_*.cpp)
// ===========================================================================

// Module 1: hashing, sliding window, two pointers, Kadane
ExecResult h_chaining(const json& in, FieldErrors& errors);
ExecResult h_open_addressing(const json& in, FieldErrors& errors);
ExecResult h_max_sum_fixed_window(const json& in, FieldErrors& errors);
ExecResult h_min_subarray_len(const json& in, FieldErrors& errors);
ExecResult h_pair_sum(const json& in, FieldErrors& errors);
ExecResult h_kadane(const json& in, FieldErrors& errors);

// Module 2: linked list basics
ExecResult h_singly_list(const json& in, FieldErrors& errors);
ExecResult h_doubly_list(const json& in, FieldErrors& errors);
ExecResult h_circular_list(const json& in, FieldErrors& errors);

// Module 3: linked list algorithms
ExecResult h_reverse_list(const json& in, FieldErrors& errors);
ExecResult h_floyd_cycle(const json& in, FieldErrors& errors);
ExecResult h_merge_sorted_lists(const json& in, FieldErrors& errors);
ExecResult h_add_two_numbers(const json& in, FieldErrors& errors);
ExecResult h_intersect_sorted_lists(const json& in, FieldErrors& errors);
ExecResult h_flatten_multilevel(const json& in, FieldErrors& errors);

// Module 4: stacks
ExecResult h_linked_stack_ops(const json& in, FieldErrors& errors);
ExecResult h_min_stack_ops(const json& in, FieldErrors& errors);
ExecResult h_balanced_symbols(const json& in, FieldErrors& errors);
ExecResult h_infix_to_postfix(const json& in, FieldErrors& errors);
ExecResult h_evaluate_postfix(const json& in, FieldErrors& errors);

// Module 5: monotonic stack and queues
ExecResult h_next_greater(const json& in, FieldErrors& errors);
ExecResult h_next_smaller(const json& in, FieldErrors& errors);
ExecResult h_linked_queue_ops(const json& in, FieldErrors& errors);
ExecResult h_stack_using_queues(const json& in, FieldErrors& errors);
ExecResult h_queue_using_stacks(const json& in, FieldErrors& errors);

// Module 6: binary tree
ExecResult h_build_and_traverse(const json& in, FieldErrors& errors);

// Module 7: binary search tree
ExecResult h_bst_operations(const json& in, FieldErrors& errors);

// Module 8: balanced trees
ExecResult h_avl_operations(const json& in, FieldErrors& errors);
ExecResult h_rb_operations(const json& in, FieldErrors& errors);
ExecResult h_compare_avl_rb(const json& in, FieldErrors& errors);

// Module 9: heaps
ExecResult h_build_heap(const json& in, FieldErrors& errors);
ExecResult h_heap_insert_extract(const json& in, FieldErrors& errors);
ExecResult h_heap_sort(const json& in, FieldErrors& errors);
ExecResult h_convert_heap(const json& in, FieldErrors& errors);

// Module 10: priority queues
ExecResult h_priority_queue_ops(const json& in, FieldErrors& errors);
ExecResult h_heap_sort_requests(const json& in, FieldErrors& errors);

}  // namespace stms::services::adlab
