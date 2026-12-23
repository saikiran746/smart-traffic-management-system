#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "stms/ads/stack.hpp"

namespace stms::ads {

// ---------------------------------------------------------------------------
// Monotonic stack analyses (Module 5).
// The stack stores indices whose values are still waiting for a greater or
// smaller element. Every index is pushed and popped at most once -> O(n).
// `-1` marks "no such element".
// ---------------------------------------------------------------------------
struct MonotonicResult {
    std::vector<int> output;
    // One entry per stack mutation, useful for the ADS Lab visualiser.
    std::vector<std::string> steps;
};

inline MonotonicResult next_greater_element(const std::vector<int>& values) {
    MonotonicResult result;
    result.output.assign(values.size(), -1);
    LinkedStack<std::size_t> stack;  // decreasing values from bottom to top
    for (std::size_t i = 0; i < values.size(); ++i) {
        while (!stack.empty() && values[*stack.peek()] < values[i]) {
            const std::size_t index = *stack.pop();
            result.output[index] = values[i];
            result.steps.push_back("index " + std::to_string(index) + " resolved by " +
                                   std::to_string(values[i]));
        }
        stack.push(i);
        result.steps.push_back("push index " + std::to_string(i) + " (value " +
                               std::to_string(values[i]) + ")");
    }
    return result;
}

inline MonotonicResult next_smaller_element(const std::vector<int>& values) {
    MonotonicResult result;
    result.output.assign(values.size(), -1);
    LinkedStack<std::size_t> stack;  // increasing values from bottom to top
    for (std::size_t i = 0; i < values.size(); ++i) {
        while (!stack.empty() && values[*stack.peek()] > values[i]) {
            const std::size_t index = *stack.pop();
            result.output[index] = values[i];
            result.steps.push_back("index " + std::to_string(index) + " resolved by " +
                                   std::to_string(values[i]));
        }
        stack.push(i);
        result.steps.push_back("push index " + std::to_string(i) + " (value " +
                               std::to_string(values[i]) + ")");
    }
    return result;
}

// ---------------------------------------------------------------------------
// Sliding window / two-pointer / Kadane (Module 1).
// ---------------------------------------------------------------------------
struct WindowResult {
    long long value = 0;
    std::size_t start = 0;
    std::size_t end = 0;  // exclusive
    std::vector<std::string> steps;
};

inline WindowResult max_sum_fixed_window(const std::vector<int>& values, std::size_t k) {
    WindowResult result;
    if (k == 0 || values.size() < k) return result;
    long long current = 0;
    for (std::size_t i = 0; i < k; ++i) current += values[i];
    long long best = current;
    std::size_t best_start = 0;
    result.steps.push_back("initial window [0," + std::to_string(k) + ") sum=" + std::to_string(current));
    for (std::size_t i = k; i < values.size(); ++i) {
        current += values[i] - values[i - k];
        if (current > best) {
            best = current;
            best_start = i - k + 1;
        }
        result.steps.push_back("slide to [" + std::to_string(i - k + 1) + "," +
                               std::to_string(i + 1) + ") sum=" + std::to_string(current));
    }
    result.value = best;
    result.start = best_start;
    result.end = best_start + k;
    return result;
}

// Smallest window whose sum is >= target. Classic variable-size window.
inline WindowResult min_subarray_len_at_least(const std::vector<int>& values, long long target) {
    WindowResult result;
    if (values.empty() || target <= 0) return result;
    long long sum = 0;
    std::size_t left = 0;
    std::size_t best_length = values.size() + 1;
    std::size_t best_start = 0;
    for (std::size_t right = 0; right < values.size(); ++right) {
        sum += values[right];
        while (sum >= target && left <= right) {
            const std::size_t length = right - left + 1;
            if (length < best_length) {
                best_length = length;
                best_start = left;
            }
            result.steps.push_back("window [" + std::to_string(left) + "," +
                                   std::to_string(right + 1) + ") sum=" + std::to_string(sum));
            sum -= values[left++];
        }
    }
    if (best_length > values.size()) {
        result.value = 0;
        return result;
    }
    result.value = static_cast<long long>(best_length);
    result.start = best_start;
    result.end = best_start + best_length;
    return result;
}

// Two-pointer pair search in a sorted array. Returns indices of the first pair
// that sums to `target`, or {-1,-1}.
inline std::pair<int, int> two_pointer_pair_sum(const std::vector<int>& sorted_values, int target,
                                                std::vector<std::string>* steps = nullptr) {
    std::size_t left = 0;
    std::size_t right = sorted_values.empty() ? 0 : sorted_values.size() - 1;
    while (left < right) {
        const int sum = sorted_values[left] + sorted_values[right];
        if (steps != nullptr) {
            steps->push_back("left=" + std::to_string(sorted_values[left]) +
                             " right=" + std::to_string(sorted_values[right]) +
                             " sum=" + std::to_string(sum));
        }
        if (sum == target) {
            return {static_cast<int>(left), static_cast<int>(right)};
        }
        if (sum < target) {
            ++left;
        } else {
            if (right == 0) break;
            --right;
        }
    }
    return {-1, -1};
}

// Kadane's algorithm: maximum-sum contiguous subarray.
inline WindowResult max_subarray_kadane(const std::vector<int>& values) {
    WindowResult result;
    if (values.empty()) return result;
    long long best = values[0];
    long long current = values[0];
    std::size_t best_start = 0;
    std::size_t best_end = 1;
    std::size_t current_start = 0;
    result.steps.push_back("start with " + std::to_string(values[0]));
    for (std::size_t i = 1; i < values.size(); ++i) {
        if (current < 0) {
            current = values[i];
            current_start = i;
        } else {
            current += values[i];
        }
        if (current > best) {
            best = current;
            best_start = current_start;
            best_end = i + 1;
        }
        result.steps.push_back("index " + std::to_string(i) + " running=" + std::to_string(current) +
                               " best=" + std::to_string(best));
    }
    result.value = best;
    result.start = best_start;
    result.end = best_end;
    return result;
}

}  // namespace stms::ads
