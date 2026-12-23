#include "ad_internal.hpp"

#include <functional>

#include "stms/ads/hash_table.hpp"
#include "stms/ads/linked_list.hpp"
#include "stms/ads/linked_list_algorithms.hpp"
#include "stms/ads/window.hpp"

namespace stms::services::adlab {

namespace {

std::vector<int> bucket_lengths_json_ready(const ads::ChainingHashTable<int, int>& table) {
    std::vector<int> lengths;
    for (std::size_t length : table.bucket_lengths()) lengths.push_back(static_cast<int>(length));
    return lengths;
}

json hash_states(const std::vector<int>& lengths) {
    json out = json::array();
    for (int length : lengths) out.push_back(length);
    return out;
}

}  // namespace

// ===========================================================================
// Module 1 - Hash tables
// ===========================================================================
ExecResult h_chaining(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"values", "capacity", "deletes"}, errors);
    const auto values =
        read_int_array(in, "values", errors, true, 1, 64, -1000000, 1000000, 0, "");
    const long long initial_capacity = get_int(in, "capacity", errors, false, 8, 2, 64);
    const auto deletes = read_int_array(in, "deletes", errors, false, 0, 64, -1000000, 1000000);
    if (errors.any()) errors.raise();

    ads::ChainingHashTable<int, int> table(static_cast<std::size_t>(initial_capacity));
    TraceBuilder trace;
    int collisions = 0;
    int resizes = 0;

    trace.add("INITIALIZE",
              "Create a chaining hash table with " + std::to_string(initial_capacity) +
                  " empty buckets and max load factor 0.75.",
              {{"capacity", table.capacity()}, {"bucket_lengths", hash_states(bucket_lengths_json_ready(table))}});

    for (int key : values.values) {
        const std::size_t old_capacity = table.capacity();
        const bool existed = table.contains(key);
        const bool inserted = table.insert(key, key);
        const bool resized = table.capacity() != old_capacity;
        if (resized) ++resizes;
        const std::size_t bucket = std::hash<int>{}(key) % table.capacity();
        const std::vector<int> lengths = bucket_lengths_json_ready(table);
        const int chain_length = lengths[bucket];
        const bool collision = inserted && chain_length > 1;
        if (collision) ++collisions;

        std::string explanation = "hash(" + std::to_string(key) + ") % " +
                                  std::to_string(table.capacity()) + " = bucket " +
                                  std::to_string(bucket) + ". ";
        if (existed) {
            explanation += "Key already present: its value is overwritten, no new node is created.";
        } else if (collision) {
            explanation += "Collision: the bucket already held " + std::to_string(chain_length - 1) +
                           " entr" + (chain_length - 1 == 1 ? "y" : "ies") +
                           ", so the new node is prepended to the chain (now " +
                           std::to_string(chain_length) + ").";
        } else {
            explanation += "Bucket was empty, so the new node starts a chain of length 1.";
        }
        if (resized) {
            explanation += " Inserting crossed the 0.75 load-factor threshold, so the table rehashed "
                           "from " +
                           std::to_string(old_capacity) + " to " + std::to_string(table.capacity()) +
                           " buckets first.";
        }
        trace.add("INSERT", explanation,
                  {{"key", key},
                   {"bucket", bucket},
                   {"inserted", inserted},
                   {"overwritten", existed},
                   {"collision", collision},
                   {"resized", resized},
                   {"capacity", table.capacity()},
                   {"size", table.size()},
                   {"bucket_lengths", hash_states(lengths)}});
    }

    json delete_results = json::array();
    for (int key : deletes.values) {
        const std::size_t bucket = std::hash<int>{}(key) % table.capacity();
        const bool removed = table.remove(key);
        const std::vector<int> lengths = bucket_lengths_json_ready(table);
        trace.add("DELETE",
                  "Remove key " + std::to_string(key) + " from bucket " + std::to_string(bucket) +
                      ": " + (removed ? "found in the chain and unlinked." : "key was not in the chain."),
                  {{"key", key},
                   {"bucket", bucket},
                   {"removed", removed},
                   {"capacity", table.capacity()},
                   {"size", table.size()},
                   {"bucket_lengths", hash_states(lengths)}});
        delete_results.push_back({{"key", key}, {"removed", removed}, {"bucket", bucket}});
    }

    std::vector<int> lookup_keys = deletes.values;
    if (lookup_keys.empty() && !values.values.empty()) lookup_keys.push_back(values.values.front());
    json lookup_results = json::array();
    for (int key : lookup_keys) {
        const std::size_t bucket = std::hash<int>{}(key) % table.capacity();
        const int* found = table.find(key);
        const int chain_length = bucket_lengths_json_ready(table)[bucket];
        trace.add("LOOKUP",
                  "Look up key " + std::to_string(key) + ": hash to bucket " +
                      std::to_string(bucket) + " and scan its chain of length " +
                      std::to_string(chain_length) + " -> " +
                      (found != nullptr ? "found value " + std::to_string(*found) : "not found") + ".",
                  {{"key", key},
                   {"bucket", bucket},
                   {"found", found != nullptr},
                   {"chain_length", chain_length},
                   {"bucket_lengths", hash_states(bucket_lengths_json_ready(table))}});
        lookup_results.push_back({{"key", key},
                                  {"found", found != nullptr},
                                  {"bucket", bucket},
                                  {"chain_length", chain_length},
                                  {"value", found != nullptr ? json(*found) : json(nullptr)}});
    }

    std::vector<std::vector<std::pair<int, int>>> buckets(table.capacity());
    table.for_each([&buckets, &table](const int& k, const int& v) {
        buckets[std::hash<int>{}(k) % table.capacity()].push_back({k, v});
    });
    json buckets_json = json::array();
    for (std::size_t i = 0; i < buckets.size(); ++i) {
        auto entries = buckets[i];
        std::sort(entries.begin(), entries.end());
        json list = json::array();
        for (const auto& [k, v] : entries) list.push_back({{"key", k}, {"value", v}});
        buckets_json.push_back({{"index", static_cast<int>(i)}, {"entries", list}});
    }

    ExecResult result;
    result.output = {{"operation", "CHAINING_DEMO"},
                     {"initial_capacity", initial_capacity},
                     {"capacity", table.capacity()},
                     {"size", table.size()},
                     {"load_factor", round_to(table.load_factor(), 4)},
                     {"collisions", collisions},
                     {"resizes", resizes},
                     {"max_load_factor", 0.75},
                     {"buckets", buckets_json},
                     {"deletes", delete_results},
                     {"lookups", lookup_results}};
    result.trace = std::move(trace);
    return result;
}

ExecResult h_open_addressing(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"values", "capacity", "deletes", "lookups"}, errors);
    const auto values = read_int_array(in, "values", errors, true, 1, 48, -1000000, 1000000);
    const long long initial_capacity = get_int(in, "capacity", errors, false, 8, 2, 64);
    const auto deletes = read_int_array(in, "deletes", errors, false, 0, 48, -1000000, 1000000);
    const auto lookups = read_int_array(in, "lookups", errors, false, 0, 48, -1000000, 1000000);
    if (errors.any()) errors.raise();

    ads::OpenAddressingHashTable<int, int> table(static_cast<std::size_t>(initial_capacity));
    TraceBuilder trace;
    int collisions = 0;
    int resizes = 0;

    trace.add("INITIALIZE",
              "Create an open-addressing table with " + std::to_string(initial_capacity) +
                  " slots; every slot is FREE.",
              {{"capacity", table.capacity()}, {"slot_states", table.slot_states()}});

    for (int key : values.values) {
        const std::size_t old_capacity = table.capacity();
        const bool existed = table.contains(key);
        const bool inserted = table.insert(key, key);
        const bool resized = table.capacity() != old_capacity;
        if (resized) ++resizes;
        const std::size_t capacity = table.capacity();
        const std::size_t home = std::hash<int>{}(key) % capacity;
        std::size_t slot = capacity;
        const auto entries = table.entries_by_slot();
        for (std::size_t i = 0; i < entries.size(); ++i) {
            if (entries[i].has_value() && entries[i]->first == key) {
                slot = i;
                break;
            }
        }
        const std::size_t probes = (slot + capacity - home) % capacity + 1;
        const bool collision = inserted && slot != home;
        if (collision) ++collisions;

        std::string explanation = "home slot = hash(" + std::to_string(key) + ") % " +
                                  std::to_string(capacity) + " = " + std::to_string(home) + ". ";
        if (existed) {
            explanation += "Key already present: its value is overwritten in place.";
        } else if (collision) {
            explanation += "Slot occupied, so linear probing advanced " +
                           std::to_string((slot + capacity - home) % capacity) +
                           " slot(s) to index " + std::to_string(slot) + " (" +
                           std::to_string(probes) + " slots inspected).";
        } else {
            explanation += "Placed directly in its home slot.";
        }
        if (resized) {
            explanation += " The table was resized from " + std::to_string(old_capacity) + " to " +
                           std::to_string(capacity) + " slots before probing.";
        }
        trace.add("INSERT", explanation,
                  {{"key", key},
                   {"home_slot", home},
                   {"slot", slot},
                   {"inserted", inserted},
                   {"overwritten", existed},
                   {"collision", collision},
                   {"probes", probes},
                   {"resized", resized},
                   {"capacity", capacity},
                   {"size", table.size()},
                   {"tombstones", table.tombstones()},
                   {"slot_states", table.slot_states()}});
    }

    json delete_results = json::array();
    for (int key : deletes.values) {
        const std::size_t capacity = table.capacity();
        const std::size_t home = std::hash<int>{}(key) % capacity;
        std::size_t slot = capacity;
        const auto before_entries = table.entries_by_slot();
        for (std::size_t i = 0; i < before_entries.size(); ++i) {
            if (before_entries[i].has_value() && before_entries[i]->first == key) {
                slot = i;
                break;
            }
        }
        const bool removed = table.remove(key);
        trace.add("DELETE",
                  "Delete key " + std::to_string(key) + ": " +
                      (removed ? "slot " + std::to_string(slot) +
                                     " becomes a TOMBSTONE so later probes keep searching past it."
                               : "key was not found; probing stopped at the first FREE slot."),
                  {{"key", key},
                   {"home_slot", home},
                   {"slot", removed ? json(static_cast<int>(slot)) : json(nullptr)},
                   {"removed", removed},
                   {"capacity", capacity},
                   {"size", table.size()},
                   {"tombstones", table.tombstones()},
                   {"slot_states", table.slot_states()}});
        delete_results.push_back({{"key", key},
                                  {"removed", removed},
                                  {"slot", removed ? json(static_cast<int>(slot)) : json(nullptr)},
                                  {"home_slot", home}});
    }

    json lookup_results = json::array();
    for (int key : lookups.values) {
        const std::size_t capacity = table.capacity();
        const std::size_t home = std::hash<int>{}(key) % capacity;
        const int* found = table.find(key);
        trace.add("LOOKUP",
                  "Look up key " + std::to_string(key) + " starting at home slot " +
                      std::to_string(home) + ": probe forward past occupied slots and tombstones -> " +
                      (found != nullptr ? "found value " + std::to_string(*found)
                                        : "not found (stopped at a FREE slot)") + ".",
                  {{"key", key},
                   {"home_slot", home},
                   {"found", found != nullptr},
                   {"value", found != nullptr ? json(*found) : json(nullptr)},
                   {"slot_states", table.slot_states()},
                   {"tombstones", table.tombstones()}});
        lookup_results.push_back({{"key", key},
                                  {"found", found != nullptr},
                                  {"home_slot", home},
                                  {"value", found != nullptr ? json(*found) : json(nullptr)}});
    }

    const std::vector<int> states = table.slot_states();
    const auto entries = table.entries_by_slot();
    json slots = json::array();
    for (std::size_t i = 0; i < states.size(); ++i) {
        if (states[i] == 1 && i < entries.size() && entries[i].has_value()) {
            slots.push_back({{"index", static_cast<int>(i)},
                             {"state", "OCCUPIED"},
                             {"key", entries[i]->first},
                             {"value", entries[i]->second}});
        } else if (states[i] == 2) {
            slots.push_back({{"index", static_cast<int>(i)}, {"state", "TOMBSTONE"}});
        } else {
            slots.push_back({{"index", static_cast<int>(i)}, {"state", "EMPTY"}});
        }
    }

    ExecResult result;
    result.output = {{"operation", "OPEN_ADDRESSING_DEMO"},
                     {"initial_capacity", initial_capacity},
                     {"capacity", table.capacity()},
                     {"size", table.size()},
                     {"tombstones", table.tombstones()},
                     {"load_factor", round_to(table.load_factor(), 4)},
                     {"collisions", collisions},
                     {"resizes", resizes},
                     {"slots", slots},
                     {"deletes", delete_results},
                     {"lookups", lookup_results}};
    result.trace = std::move(trace);
    return result;
}

// ===========================================================================
// Module 1 - Sliding window, two pointers, Kadane
// ===========================================================================
ExecResult h_max_sum_fixed_window(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"values", "k"}, errors);
    const auto values = read_int_array(in, "values", errors, true, 1, 128, -1000000, 1000000);
    const long long k_ll = get_int(in, "k", errors, true, 0, 1, 512);
    if (values.ok && k_ll >= 1 && k_ll > static_cast<long long>(values.values.size())) {
        errors.add("k", "k must not exceed the number of values (" +
                            std::to_string(values.values.size()) + ")");
    }
    if (errors.any()) errors.raise();

    const std::size_t k = static_cast<std::size_t>(k_ll);
    const std::vector<int>& v = values.values;
    const ads::WindowResult r = ads::max_sum_fixed_window(v, k);

    TraceBuilder trace;
    long long current = 0;
    for (std::size_t i = 0; i < k; ++i) current += v[i];
    long long best = current;
    std::size_t best_start = 0;
    trace.add("INITIAL_WINDOW",
              "Sum the first " + std::to_string(k) + " values -> window [0," + std::to_string(k) +
                  ") has sum " + std::to_string(current) + ".",
              {{"window_start", 0},
               {"window_end", static_cast<int>(k)},
               {"current_sum", current},
               {"best_sum", best},
               {"best_start", 0},
               {"best_end", static_cast<int>(k)}});
    for (std::size_t i = k; i < v.size(); ++i) {
        current += v[i] - v[i - k];
        const std::size_t start = i - k + 1;
        const bool improved = current > best;
        if (improved) {
            best = current;
            best_start = start;
        }
        trace.add("SLIDE",
                  "Slide right: add values[" + std::to_string(i) + "]=" + std::to_string(v[i]) +
                      ", remove values[" + std::to_string(i - k) + "]=" + std::to_string(v[i - k]) +
                      " -> window [" + std::to_string(start) + "," + std::to_string(i + 1) +
                      ") sum=" + std::to_string(current) +
                      (improved ? " (new best)." : " (best stays " + std::to_string(best) + ")."),
                  {{"window_start", static_cast<int>(start)},
                   {"window_end", static_cast<int>(i + 1)},
                   {"added_index", static_cast<int>(i)},
                   {"added_value", v[i]},
                   {"removed_index", static_cast<int>(i - k)},
                   {"removed_value", v[i - k]},
                   {"current_sum", current},
                   {"best_sum", best},
                   {"best_start", static_cast<int>(best_start)},
                   {"best_end", static_cast<int>(best_start + k)},
                   {"improved", improved}});
    }

    std::vector<int> window_values(v.begin() + static_cast<std::ptrdiff_t>(r.start),
                                   v.begin() + static_cast<std::ptrdiff_t>(r.end));
    ExecResult result;
    result.output = {{"max_sum", r.value},
                     {"window_start", static_cast<int>(r.start)},
                     {"window_end", static_cast<int>(r.end)},
                     {"window_size", static_cast<int>(k)},
                     {"window_values", window_values}};
    result.trace = std::move(trace);
    return result;
}

ExecResult h_min_subarray_len(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"values", "target"}, errors);
    const auto values = read_int_array(in, "values", errors, true, 1, 128, 0, 100000);
    const long long target = get_int(in, "target", errors, true, 0, 1, 1000000000LL);
    if (errors.any()) errors.raise();

    const std::vector<int>& v = values.values;
    const ads::WindowResult r = ads::min_subarray_len_at_least(v, target);
    const bool found = r.value > 0;

    TraceBuilder trace;
    long long sum = 0;
    std::size_t left = 0;
    std::size_t best_len = v.size() + 1;
    std::size_t best_start = 0;
    for (std::size_t right = 0; right < v.size(); ++right) {
        sum += v[right];
        trace.add("EXTEND_RIGHT",
                  "Add values[" + std::to_string(right) + "]=" + std::to_string(v[right]) +
                      " -> window [" + std::to_string(left) + "," + std::to_string(right + 1) +
                      ") sum=" + std::to_string(sum) + ".",
                  {{"window_start", static_cast<int>(left)},
                   {"window_end", static_cast<int>(right + 1)},
                   {"sum", sum},
                   {"target", target},
                   {"meets_target", sum >= target},
                   {"best_length", best_len <= v.size() ? json(best_len) : json(nullptr)},
                   {"best_start", best_len <= v.size() ? json(static_cast<int>(best_start)) : json(nullptr)}});
        while (sum >= target && left <= right) {
            const std::size_t length = right - left + 1;
            const bool improved = length < best_len;
            if (improved) {
                best_len = length;
                best_start = left;
            }
            trace.add("SHRINK_LEFT",
                      "Window [" + std::to_string(left) + "," + std::to_string(right + 1) +
                          ") meets the target (sum=" + std::to_string(sum) + "); record candidate length " +
                          std::to_string(length) +
                          (improved ? " (new best)" : "") + ", then remove values[" +
                          std::to_string(left) + "]=" + std::to_string(v[left]) + ".",
                      {{"window_start", static_cast<int>(left)},
                       {"window_end", static_cast<int>(right + 1)},
                       {"sum", sum},
                       {"target", target},
                       {"candidate_length", static_cast<int>(length)},
                       {"best_length", static_cast<int>(best_len)},
                       {"best_start", static_cast<int>(best_start)},
                       {"improved", improved}});
            sum -= v[left];
            ++left;
        }
    }
    trace.add(found ? "RESULT" : "NO_WINDOW",
              found ? "The shortest window with sum >= " + std::to_string(target) + " has length " +
                          std::to_string(r.value) + " at [" + std::to_string(r.start) + "," +
                          std::to_string(r.end) + ")."
                    : "No contiguous window reaches the target sum " + std::to_string(target) + ".",
              {{"found", found},
               {"min_length", found ? json(r.value) : json(nullptr)},
               {"window_start", found ? json(static_cast<int>(r.start)) : json(nullptr)},
               {"window_end", found ? json(static_cast<int>(r.end)) : json(nullptr)}});

    std::vector<int> window_values;
    if (found) {
        window_values.assign(v.begin() + static_cast<std::ptrdiff_t>(r.start),
                             v.begin() + static_cast<std::ptrdiff_t>(r.end));
    }
    ExecResult result;
    result.output = {{"found", found},
                     {"target", target},
                     {"min_length", found ? json(r.value) : json(nullptr)},
                     {"window_start", found ? json(static_cast<int>(r.start)) : json(nullptr)},
                     {"window_end", found ? json(static_cast<int>(r.end)) : json(nullptr)},
                     {"window_values", window_values}};
    result.trace = std::move(trace);
    return result;
}

ExecResult h_pair_sum(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"values", "target"}, errors);
    const auto values = read_int_array(in, "values", errors, true, 1, 128, -1000000, 1000000);
    const long long target = get_int(in, "target", errors, true, 0, -1000000000LL, 1000000000LL);
    require_sorted_ascending(values.values, "values", errors);
    if (errors.any()) errors.raise();

    const std::vector<int>& v = values.values;
    const auto pair = ads::two_pointer_pair_sum(v, static_cast<int>(target));

    TraceBuilder trace;
    std::size_t left = 0;
    std::size_t right = v.size() == 0 ? 0 : v.size() - 1;
    bool found = false;
    while (left < right) {
        const long long sum = static_cast<long long>(v[left]) + v[right];
        trace.add("CHECK_PAIR",
                  "left=" + std::to_string(left) + " (value " + std::to_string(v[left]) +
                      ") + right=" + std::to_string(right) + " (value " + std::to_string(v[right]) +
                      ") = " + std::to_string(sum) + " vs target " + std::to_string(target) + " -> " +
                      (sum == target ? "match" : (sum < target ? "too small, advance left" : "too large, retreat right")) + ".",
                  {{"left_index", static_cast<int>(left)},
                   {"right_index", static_cast<int>(right)},
                   {"left_value", v[left]},
                   {"right_value", v[right]},
                   {"sum", sum},
                   {"target", target}});
        if (sum == target) {
            found = true;
            break;
        }
        if (sum < target) {
            ++left;
        } else {
            if (right == 0) break;
            --right;
        }
    }
    trace.add(found ? "FOUND" : "NOT_FOUND",
              found ? "Pair found at indices " + std::to_string(pair.first) + " and " +
                          std::to_string(pair.second) + ": " + std::to_string(v[pair.first]) + " + " +
                          std::to_string(v[pair.second]) + " = " + std::to_string(target) + "."
                    : "The pointers crossed without finding a pair that sums to " +
                          std::to_string(target) + ".",
              {{"found", found},
               {"left_index", found ? json(pair.first) : json(nullptr)},
               {"right_index", found ? json(pair.second) : json(nullptr)}});

    ExecResult result;
    result.output = {{"found", found},
                     {"target", target},
                     {"left_index", found ? json(pair.first) : json(nullptr)},
                     {"right_index", found ? json(pair.second) : json(nullptr)},
                     {"left_value", found ? json(v[pair.first]) : json(nullptr)},
                     {"right_value", found ? json(v[pair.second]) : json(nullptr)}};
    result.trace = std::move(trace);
    return result;
}

ExecResult h_kadane(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"values"}, errors);
    const auto values = read_int_array(in, "values", errors, true, 1, 128, -1000000, 1000000);
    if (errors.any()) errors.raise();

    const std::vector<int>& v = values.values;
    const ads::WindowResult r = ads::max_subarray_kadane(v);

    TraceBuilder trace;
    long long best = v[0];
    long long current = v[0];
    std::size_t best_start = 0;
    std::size_t best_end = 1;
    std::size_t current_start = 0;
    trace.add("START",
              "Start at index 0 (value " + std::to_string(v[0]) + "): running=" +
                  std::to_string(current) + ", best=" + std::to_string(best) + ".",
              {{"index", 0},
               {"value", v[0]},
               {"action", "START"},
               {"running_sum", current},
               {"best_sum", best},
               {"current_start", 0},
               {"best_start", 0},
               {"best_end", 1}});
    for (std::size_t i = 1; i < v.size(); ++i) {
        const bool restarted = current < 0;
        if (restarted) {
            current = v[i];
            current_start = i;
        } else {
            current += v[i];
        }
        const bool improved = current > best;
        if (improved) {
            best = current;
            best_start = current_start;
            best_end = i + 1;
        }
        trace.add(restarted ? "RESTART" : "EXTEND",
                  std::string(restarted ? "Running sum was negative, so restart at index "
                                        : "Extend the running subarray with index ") +
                      std::to_string(i) + " (value " + std::to_string(v[i]) + ") -> running=" +
                      std::to_string(current) + ", best=" + std::to_string(best) +
                      (improved ? " (new best)." : "."),
                  {{"index", static_cast<int>(i)},
                   {"value", v[i]},
                   {"running_sum", current},
                   {"best_sum", best},
                   {"current_start", static_cast<int>(current_start)},
                   {"best_start", static_cast<int>(best_start)},
                   {"best_end", static_cast<int>(best_end)},
                   {"improved", improved}});
    }
    trace.add("RESULT",
              "Maximum subarray sum is " + std::to_string(r.value) + " on [" +
                  std::to_string(r.start) + "," + std::to_string(r.end) + ").",
              {{"max_sum", r.value},
               {"best_start", static_cast<int>(r.start)},
               {"best_end", static_cast<int>(r.end)}});

    std::vector<int> subarray(v.begin() + static_cast<std::ptrdiff_t>(r.start),
                              v.begin() + static_cast<std::ptrdiff_t>(r.end));
    ExecResult result;
    result.output = {{"max_sum", r.value},
                     {"window_start", static_cast<int>(r.start)},
                     {"window_end", static_cast<int>(r.end)},
                     {"subarray", subarray}};
    result.trace = std::move(trace);
    return result;
}

// ===========================================================================
// Module 2 - Linked list basics
// ===========================================================================
namespace {

struct ListOpSpec {
    std::string op;
    long long value = 0;
    long long index = 0;
};

std::vector<ListOpSpec> parse_list_ops(const json& in, FieldErrors& errors, bool allow_reverse) {
    std::vector<ListOpSpec> ops;
    if (!in.contains("operations")) {
        errors.add("operations", "operations is required");
        return ops;
    }
    const json& arr = in.at("operations");
    if (!arr.is_array()) {
        errors.add("operations", "operations must be an array of operation objects");
        return ops;
    }
    if (arr.empty() || arr.size() > 24) {
        errors.add("operations", "operations must contain between 1 and 24 items");
        return ops;
    }
    for (std::size_t i = 0; i < arr.size(); ++i) {
        const std::string path = "operations[" + std::to_string(i) + "]";
        const json& item = arr[i];
        if (!item.is_object()) {
            errors.add(path, "Each operation must be an object");
            continue;
        }
        reject_unknown(item, {"op", "value", "index"}, errors, path);
        if (!item.contains("op") || !item.at("op").is_string()) {
            errors.add(path + ".op", "op is required and must be a string");
            continue;
        }
        ListOpSpec spec;
        spec.op = item.at("op").get<std::string>();
        const bool known =
            spec.op == "INSERT_HEAD" || spec.op == "INSERT_TAIL" || spec.op == "INSERT_AT" ||
            spec.op == "DELETE_AT" || spec.op == "DELETE_VALUE" || spec.op == "SEARCH" ||
            spec.op == "TRAVERSE" || (allow_reverse && spec.op == "TRAVERSE_REVERSE");
        if (!known) {
            errors.add(path + ".op", "Unsupported list operation '" + spec.op + "'");
            continue;
        }
        const bool needs_value = spec.op == "INSERT_HEAD" || spec.op == "INSERT_TAIL" ||
                                 spec.op == "INSERT_AT" || spec.op == "DELETE_VALUE" ||
                                 spec.op == "SEARCH";
        const bool needs_index = spec.op == "INSERT_AT" || spec.op == "DELETE_AT";
        bool valid = true;
        if (needs_value) {
            long long value = 0;
            if (!item.contains("value") || !read_int_value(item.at("value"), value) ||
                value < -1000000 || value > 1000000) {
                errors.add(path + ".value",
                           "value is required and must be an integer between -1000000 and 1000000");
                valid = false;
            } else {
                spec.value = value;
            }
        }
        if (needs_index) {
            long long index = 0;
            if (!item.contains("index") || !read_int_value(item.at("index"), index) || index < 0 ||
                index > 1000) {
                errors.add(path + ".index", "index is required and must be an integer >= 0");
                valid = false;
            } else {
                spec.index = index;
            }
        }
        if (valid) ops.push_back(spec);
    }
    return ops;
}

ExecResult run_pointer_list(const json& in, FieldErrors& errors, bool doubly) {
    const auto initial = read_int_array(in, "values", errors, false, 0, 16, -1000000, 1000000);
    const std::vector<ListOpSpec> ops = parse_list_ops(in, errors, doubly);
    if (errors.any()) errors.raise();

    ads::PointerList<int> list;
    for (int value : initial.values) list.push_back(value);

    TraceBuilder trace;
    trace.add("INITIALIZE",
              std::string("Build a ") + (doubly ? "doubly" : "singly") +
                  " linked list from [" + join_ints(initial.values) + "] with push_back.",
              {{"list", list.to_vector()}, {"size", list.size()}});

    json results = json::array();
    for (std::size_t op_index = 0; op_index < ops.size(); ++op_index) {
        const ListOpSpec& op = ops[op_index];
        const int oi = static_cast<int>(op_index);
        if (op.op == "INSERT_HEAD" || op.op == "INSERT_TAIL") {
            const int value = static_cast<int>(op.value);
            if (op.op == "INSERT_HEAD") {
                list.push_front(value);
            } else {
                list.push_back(value);
            }
            trace.add(op.op,
                      "Allocate a node holding " + std::to_string(value) + " and link it at the " +
                          (op.op == "INSERT_HEAD" ? "head" : "tail") + " in O(1).",
                      {{"operation_index", oi},
                       {"op", op.op},
                       {"value", value},
                       {"ok", true},
                       {"list", list.to_vector()},
                       {"size", list.size()}});
            results.push_back({{"op", op.op}, {"ok", true}, {"value", value}, {"size", list.size()}});
        } else if (op.op == "INSERT_AT") {
            const std::size_t before = list.size();
            std::size_t index = static_cast<std::size_t>(op.index);
            const int value = static_cast<int>(op.value);
            list.insert_at(index, value);
            if (index > before) index = before;
            trace.add("INSERT_AT",
                      "Walk to index " + std::to_string(index) + " (O(n)) and splice a new node with value " +
                          std::to_string(value) + " before the node currently there.",
                      {{"operation_index", oi},
                       {"op", op.op},
                       {"index", static_cast<int>(index)},
                       {"value", value},
                       {"ok", true},
                       {"list", list.to_vector()},
                       {"size", list.size()}});
            results.push_back({{"op", op.op},
                               {"ok", true},
                               {"index", static_cast<int>(index)},
                               {"value", value},
                               {"size", list.size()}});
        } else if (op.op == "DELETE_AT") {
            const bool ok = list.erase_at(static_cast<std::size_t>(op.index));
            trace.add("DELETE_AT",
                      ok ? "Walk to index " + std::to_string(op.index) +
                               " and unlink that node, reconnecting its neighbours."
                         : "Index " + std::to_string(op.index) +
                               " is out of range; the list is unchanged.",
                      {{"operation_index", oi},
                       {"op", op.op},
                       {"index", op.index},
                       {"ok", ok},
                       {"list", list.to_vector()},
                       {"size", list.size()}});
            results.push_back({{"op", op.op}, {"ok", ok}, {"index", op.index}, {"size", list.size()}});
        } else if (op.op == "DELETE_VALUE") {
            const int value = static_cast<int>(op.value);
            const bool ok = list.remove_value(value);
            trace.add("DELETE_VALUE",
                      ok ? "Scan from the head for the first node holding " + std::to_string(value) +
                               " and unlink it."
                         : "Value " + std::to_string(value) + " does not occur; the list is unchanged.",
                      {{"operation_index", oi},
                       {"op", op.op},
                       {"value", value},
                       {"ok", ok},
                       {"list", list.to_vector()},
                       {"size", list.size()}});
            results.push_back({{"op", op.op}, {"ok", ok}, {"value", value}, {"size", list.size()}});
        } else if (op.op == "SEARCH") {
            const int value = static_cast<int>(op.value);
            int found_index = -1;
            int comparisons = 0;
            int position = 0;
            for (auto* node = list.head(); node != nullptr; node = node->next, ++position) {
                ++comparisons;
                if (node->value == value) {
                    found_index = position;
                    break;
                }
            }
            const bool found = found_index >= 0;
            trace.add("SEARCH",
                      found ? "Compare along the list: value " + std::to_string(value) + " found at index " +
                                  std::to_string(found_index) + " after " + std::to_string(comparisons) +
                                  " comparison(s)."
                            : "Compare along the list: value " + std::to_string(value) +
                                  " not found after " + std::to_string(comparisons) + " comparison(s).",
                      {{"operation_index", oi},
                       {"op", op.op},
                       {"value", value},
                       {"ok", found},
                       {"found_index", found_index},
                       {"comparisons", comparisons},
                       {"list", list.to_vector()}});
            results.push_back({{"op", op.op},
                               {"ok", found},
                               {"value", value},
                               {"index", found_index},
                               {"comparisons", comparisons}});
        } else if (op.op == "TRAVERSE") {
            int visit = 0;
            for (auto* node = list.head(); node != nullptr; node = node->next, ++visit) {
                trace.add("VISIT",
                          "Visit node " + std::to_string(visit) + " (value " +
                              std::to_string(node->value) + "); follow next" +
                              (node->next != nullptr ? " to value " + std::to_string(node->next->value)
                                                     : std::string(" -> null (end)")) + ".",
                          {{"operation_index", oi},
                           {"op", op.op},
                           {"visit_index", visit},
                           {"value", node->value},
                           {"next_value", node->next != nullptr ? json(node->next->value) : json(nullptr)},
                           {"list", list.to_vector()}});
            }
            trace.add("TRAVERSE_COMPLETE",
                      "Traversal ended at null after visiting " + std::to_string(visit) + " node(s).",
                      {{"operation_index", oi}, {"op", op.op}, {"list", list.to_vector()}});
            results.push_back({{"op", op.op}, {"ok", true}, {"visited", visit}, {"values", list.to_vector()}});
        } else if (op.op == "TRAVERSE_REVERSE" && doubly) {
            int visit = 0;
            for (auto* node = list.tail(); node != nullptr; node = node->prev, ++visit) {
                trace.add("VISIT_REVERSE",
                          "Start from the tail and follow prev: node " + std::to_string(visit) +
                              " (value " + std::to_string(node->value) + ")" +
                              (node->prev != nullptr ? " -> prev value " + std::to_string(node->prev->value)
                                                     : std::string(" -> prev is null (head reached)")) + ".",
                          {{"operation_index", oi},
                           {"op", op.op},
                           {"visit_index", visit},
                           {"value", node->value},
                           {"list", list.to_vector()}});
            }
            const std::vector<int> forward = list.to_vector();
            std::vector<int> reversed(forward.rbegin(), forward.rend());
            trace.add("TRAVERSE_COMPLETE",
                      "Reverse traversal visited " + std::to_string(visit) + " node(s).",
                      {{"operation_index", oi}, {"op", op.op}, {"list", list.to_vector()}});
            results.push_back({{"op", op.op}, {"ok", true}, {"visited", visit}, {"values", reversed}});
        }
    }

    ExecResult result;
    result.output = {{"list_type", doubly ? "DOUBLY" : "SINGLY"},
                     {"values", list.to_vector()},
                     {"size", list.size()},
                     {"head_value", list.head() != nullptr ? json(list.head()->value) : json(nullptr)},
                     {"tail_value", list.tail() != nullptr ? json(list.tail()->value) : json(nullptr)},
                     {"results", results}};
    result.trace = std::move(trace);
    return result;
}

ExecResult run_circular_list(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"values", "operations"}, errors);
    const auto initial = read_int_array(in, "values", errors, false, 0, 16, -1000000, 1000000);
    const std::vector<ListOpSpec> ops = parse_list_ops(in, errors, false);
    if (errors.any()) errors.raise();

    ads::CircularList<int> list;
    for (int value : initial.values) list.push_back(value);

    auto snapshot = [&list]() { return list.to_vector(); };

    TraceBuilder trace;
    trace.add("INITIALIZE",
              "Build a circular linked list from [" + join_ints(initial.values) +
                  "]; the tail's next points back to the head.",
              {{"list", snapshot()}, {"size", list.size()}});

    json results = json::array();
    for (std::size_t op_index = 0; op_index < ops.size(); ++op_index) {
        const ListOpSpec& op = ops[op_index];
        const int oi = static_cast<int>(op_index);
        if (op.op == "INSERT_HEAD" || op.op == "INSERT_TAIL") {
            const int value = static_cast<int>(op.value);
            if (op.op == "INSERT_HEAD") {
                list.push_front(value);
            } else {
                list.push_back(value);
            }
            trace.add(op.op,
                      "Insert " + std::to_string(value) + " at the " +
                          (op.op == "INSERT_HEAD" ? "head" : "tail") +
                          "; the ring stays closed because tail->next always points to the head.",
                      {{"operation_index", oi},
                       {"op", op.op},
                       {"value", value},
                       {"ok", true},
                       {"list", snapshot()},
                       {"size", list.size()}});
            results.push_back({{"op", op.op}, {"ok", true}, {"value", value}, {"size", list.size()}});
        } else if (op.op == "INSERT_AT") {
            const std::size_t index = static_cast<std::size_t>(op.index);
            const int value = static_cast<int>(op.value);
            const bool ok = list.insert_at(index, value);
            trace.add("INSERT_AT",
                      ok ? "Walk " + std::to_string(index) + " links from the head and splice a node with value " +
                               std::to_string(value) + " into the ring."
                         : "Index " + std::to_string(index) + " is out of range (must be <= size); unchanged.",
                      {{"operation_index", oi},
                       {"op", op.op},
                       {"index", static_cast<int>(index)},
                       {"value", value},
                       {"ok", ok},
                       {"list", snapshot()},
                       {"size", list.size()}});
            results.push_back({{"op", op.op},
                               {"ok", ok},
                               {"index", static_cast<int>(index)},
                               {"value", value},
                               {"size", list.size()}});
        } else if (op.op == "DELETE_AT") {
            const bool ok = list.erase_at(static_cast<std::size_t>(op.index));
            trace.add("DELETE_AT",
                      ok ? "Unlink the node at index " + std::to_string(op.index) +
                               " from the ring; its predecessor now points to its successor."
                         : "Index " + std::to_string(op.index) + " is out of range; the ring is unchanged.",
                      {{"operation_index", oi},
                       {"op", op.op},
                       {"index", op.index},
                       {"ok", ok},
                       {"list", snapshot()},
                       {"size", list.size()}});
            results.push_back({{"op", op.op}, {"ok", ok}, {"index", op.index}, {"size", list.size()}});
        } else if (op.op == "DELETE_VALUE") {
            const int value = static_cast<int>(op.value);
            const bool ok = list.remove_value(value);
            trace.add("DELETE_VALUE",
                      ok ? "Walk once around the ring, unlink the first node holding " + std::to_string(value) + "."
                         : "Value " + std::to_string(value) + " does not occur around the ring; unchanged.",
                      {{"operation_index", oi},
                       {"op", op.op},
                       {"value", value},
                       {"ok", ok},
                       {"list", snapshot()},
                       {"size", list.size()}});
            results.push_back({{"op", op.op}, {"ok", ok}, {"value", value}, {"size", list.size()}});
        } else if (op.op == "SEARCH") {
            const int value = static_cast<int>(op.value);
            int found_index = -1;
            int comparisons = 0;
            if (!list.empty()) {
                auto* node = list.head();
                for (std::size_t i = 0; i < list.size(); ++i, node = node->next) {
                    ++comparisons;
                    if (node->value == value) {
                        found_index = static_cast<int>(i);
                        break;
                    }
                    if (node->next == list.head()) break;
                }
            }
            const bool found = found_index >= 0;
            trace.add("SEARCH",
                      found ? "Walk from the head: " + std::to_string(value) + " found at index " +
                                  std::to_string(found_index) + " after " + std::to_string(comparisons) +
                                  " comparison(s)."
                            : "Walk once around the ring: " + std::to_string(value) + " not found after " +
                                  std::to_string(comparisons) + " comparison(s).",
                      {{"operation_index", oi},
                       {"op", op.op},
                       {"value", value},
                       {"ok", found},
                       {"found_index", found_index},
                       {"comparisons", comparisons},
                       {"list", snapshot()}});
            results.push_back({{"op", op.op},
                               {"ok", found},
                               {"value", value},
                               {"index", found_index},
                               {"comparisons", comparisons}});
        } else if (op.op == "TRAVERSE") {
            int visit = 0;
            if (!list.empty()) {
                auto* head = list.head();
                auto* node = head;
                for (std::size_t i = 0; i < list.size() && node != nullptr; ++i) {
                    const bool returns_to_head = (node->next == head);
                    trace.add("VISIT",
                              "Visit node " + std::to_string(visit) + " (value " +
                                  std::to_string(node->value) + "); follow next to " +
                                  (returns_to_head ? std::string("the head again (ring closed)")
                                                   : "value " + std::to_string(node->next->value)) + ".",
                              {{"operation_index", oi},
                               {"op", op.op},
                               {"visit_index", visit},
                               {"value", node->value},
                               {"next_value", node->next != nullptr ? json(node->next->value) : json(nullptr)},
                               {"returns_to_head", returns_to_head},
                               {"list", snapshot()}});
                    node = node->next;
                    ++visit;
                }
            }
            std::size_t visited = 0;
            bool closed = false;
            const std::vector<int> values = list.to_vector(&visited, &closed);
            trace.add("TRAVERSE_COMPLETE",
                      "After " + std::to_string(visited) +
                          " step(s) next returned to the head, so the circular traversal stops.",
                      {{"operation_index", oi},
                       {"op", op.op},
                       {"visited", static_cast<int>(visited)},
                       {"ring_closed", closed},
                       {"list", values}});
            results.push_back({{"op", op.op},
                               {"ok", true},
                               {"visited", static_cast<int>(visited)},
                               {"ring_closed", closed},
                               {"values", values}});
        }
    }

    std::size_t visited = 0;
    bool closed = false;
    const std::vector<int> final_values = list.to_vector(&visited, &closed);
    ExecResult result;
    result.output = {{"list_type", "CIRCULAR"},
                     {"values", final_values},
                     {"size", list.size()},
                     {"head_value", list.head() != nullptr ? json(list.head()->value) : json(nullptr)},
                     {"tail_value", list.tail() != nullptr ? json(list.tail()->value) : json(nullptr)},
                     {"ring_closed", closed},
                     {"results", results}};
    result.trace = std::move(trace);
    return result;
}

}  // namespace

ExecResult h_singly_list(const json& in, FieldErrors& errors) {
    return run_pointer_list(in, errors, false);
}

ExecResult h_doubly_list(const json& in, FieldErrors& errors) {
    return run_pointer_list(in, errors, true);
}

ExecResult h_circular_list(const json& in, FieldErrors& errors) {
    return run_circular_list(in, errors);
}

}  // namespace stms::services::adlab
