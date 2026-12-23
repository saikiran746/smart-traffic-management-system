#include "ad_internal.hpp"

#include "stms/ads/heap.hpp"

namespace stms::services::adlab {

namespace {

// ===========================================================================
// Shared helpers for heaps and priority queues
// ===========================================================================
bool parse_heap_type(const json& in, FieldErrors& errors) {
    if (!in.contains("heap_type")) return true;
    if (!in.at("heap_type").is_string()) {
        errors.add("heap_type", "heap_type must be a string: MAX or MIN");
        return true;
    }
    const std::string type = in.at("heap_type").get<std::string>();
    if (type == "MAX") return true;
    if (type == "MIN") return false;
    errors.add("heap_type", "heap_type must be MAX or MIN");
    return true;
}

template <typename Heap>
ExecResult build_heap_impl(const std::vector<int>& values, bool is_max) {
    Heap heap;
    std::vector<std::vector<int>> states;
    heap.build(values, &states);
    const std::string type_name = is_max ? "MAX" : "MIN";
    const std::string rank_word = is_max ? "largest" : "smallest";

    TraceBuilder trace;
    trace.add("INITIALIZE",
              "Place the " + std::to_string(values.size()) +
                  " values into an array-backed complete binary tree: for index i the children "
                  "are 2i+1 and 2i+2 and the parent is (i-1)/2. Heap order for a " +
                  type_name + "-heap: every parent is at least as " + rank_word +
                  " as its children.",
              {{"array", values}, {"heap_type", type_name}});

    const std::size_t first_internal = values.empty() ? 0 : (values.size() / 2);
    for (std::size_t pass = 0; pass < states.size(); ++pass) {
        const std::size_t node_index = first_internal - 1 - pass;
        trace.add("SIFT_DOWN",
                  "Floyd pass " + std::to_string(pass + 1) + " of " + std::to_string(states.size()) +
                      ": sift the value at index " + std::to_string(node_index) +
                      " down toward the leaves until neither child outranks it. Array is now [" +
                      join_ints(states[pass]) + "].",
                  {{"array", states[pass]},
                   {"pass", static_cast<int>(pass + 1)},
                   {"passes", static_cast<int>(states.size())},
                   {"sift_index", static_cast<int>(node_index)}});
    }
    const std::vector<int> final_array = heap.data();
    trace.add("RESULT",
              "Floyd's bottom-up construction finishes in O(n): leaves (indices " +
                  std::to_string(first_internal) + ".." + std::to_string(values.size() - 1) +
                  ") already satisfy the heap property and every internal node was sifted once. Root = " +
                  std::to_string(final_array.empty() ? 0 : final_array.front()) + ".",
              {{"array", final_array}, {"is_valid_heap", heap.is_valid_heap()}});

    ExecResult result;
    result.output = {{"heap_type", type_name},
                     {"input", values},
                     {"heap", final_array},
                     {"size", heap.size()},
                     {"root", heap.top() != nullptr ? json(*heap.top()) : json(nullptr)},
                     {"is_valid_heap", heap.is_valid_heap()},
                     {"states", states},
                     {"passes", states.size()}};
    result.trace = std::move(trace);
    return result;
}

struct HeapOp {
    std::string op;
    long long value = 0;
};

std::vector<HeapOp> parse_heap_ops(const json& in, FieldErrors& errors) {
    std::vector<HeapOp> ops;
    if (!in.contains("operations")) {
        errors.add("operations", "operations is required");
        return ops;
    }
    const json& arr = in.at("operations");
    if (!arr.is_array()) {
        errors.add("operations", "operations must be an array of {op, value} objects");
        return ops;
    }
    if (arr.empty() || arr.size() > 32) {
        errors.add("operations", "operations must contain between 1 and 32 items");
        return ops;
    }
    for (std::size_t i = 0; i < arr.size(); ++i) {
        const std::string path = "operations[" + std::to_string(i) + "]";
        const json& item = arr[i];
        if (!item.is_object()) {
            errors.add(path, "Each operation must be an object {op, value}");
            continue;
        }
        reject_unknown(item, {"op", "value"}, errors, path);
        if (!item.contains("op") || !item.at("op").is_string()) {
            errors.add(path + ".op", "op is required and must be a string");
            continue;
        }
        HeapOp spec;
        spec.op = item.at("op").get<std::string>();
        if (spec.op != "INSERT" && spec.op != "EXTRACT") {
            errors.add(path + ".op",
                       "Unsupported heap operation '" + spec.op + "'; allowed: INSERT, EXTRACT");
            continue;
        }
        bool valid = true;
        if (spec.op == "INSERT") {
            long long value = 0;
            if (!item.contains("value")) {
                errors.add(path + ".value", "value is required for INSERT");
                valid = false;
            } else if (!read_int_value(item.at("value"), value) || value < -1000000 ||
                       value > 1000000) {
                errors.add(path + ".value",
                           "value must be an integer between -1000000 and 1000000");
                valid = false;
            } else {
                spec.value = value;
            }
        } else if (item.contains("value")) {
            long long ignored = 0;
            if (!read_int_value(item.at("value"), ignored)) {
                errors.add(path + ".value", "value must be an integer when provided");
                valid = false;
            }
        }
        if (valid) ops.push_back(spec);
    }
    return ops;
}

template <typename Heap>
ExecResult heap_insert_extract_impl(const std::vector<int>& values, const std::vector<HeapOp>& ops,
                                    bool is_max) {
    Heap heap;
    heap.build(values);
    const std::vector<int> initial_heap = heap.data();
    const std::string type_name = is_max ? "MAX" : "MIN";
    const std::string rank_word = is_max ? "largest" : "smallest";

    TraceBuilder trace;
    trace.add("INITIALIZE",
              "First heapify the " + std::to_string(values.size()) + " initial values with Floyd's "
              "O(n) bottom-up build; the starting " + type_name + "-heap array is [" +
                  join_ints(initial_heap) + "].",
              {{"array", initial_heap}, {"heap_type", type_name}});

    json results = json::array();
    json extracted = json::array();
    for (std::size_t i = 0; i < ops.size(); ++i) {
        const HeapOp& op = ops[i];
        json result_value = nullptr;
        bool ok = true;
        std::string explanation;
        if (op.op == "INSERT") {
            const int value = static_cast<int>(op.value);
            heap.insert(value);
            result_value = value;
            explanation = "Append " + std::to_string(value) + " at the end of the heap array, then "
                          "sift it up while it outranks its parent. Root is now " +
                          std::to_string(*heap.top()) + "; array: [" + join_ints(heap.data()) + "].";
        } else {
            const auto root = heap.extract_root();
            ok = root.has_value();
            if (root.has_value()) {
                result_value = *root;
                extracted.push_back(*root);
                explanation = "Extract the root (" + std::to_string(*root) + ", the " + rank_word +
                              " remaining value): move the last array element into index 0, shrink "
                              "the size and sift down. Array: [" + join_ints(heap.data()) + "].";
            } else {
                explanation = "The heap is empty, so extract returns null.";
            }
        }
        const std::vector<int> snapshot = heap.data();
        trace.add(op.op, explanation,
                  {{"operation_index", static_cast<int>(i)},
                   {"op", op.op},
                   {"value", op.op == "INSERT" ? json(op.value) : json(nullptr)},
                   {"result", result_value},
                   {"ok", ok},
                   {"array", snapshot},
                   {"size", heap.size()},
                   {"root", heap.top() != nullptr ? json(*heap.top()) : json(nullptr)},
                   {"is_valid_heap", heap.is_valid_heap()}});
        results.push_back({{"op", op.op},
                           {"ok", ok},
                           {"value", op.op == "INSERT" ? json(op.value) : json(nullptr)},
                           {"result", result_value},
                           {"size", heap.size()}});
    }

    const std::vector<int> final_heap = heap.data();
    trace.add("RESULT",
              "Final " + type_name + "-heap holds " + std::to_string(heap.size()) +
                  " value(s) in array form: [" + join_ints(final_heap) + "]; heap property valid: " +
                  (heap.is_valid_heap() ? "yes" : "no") + ".",
              {{"array", final_heap}});

    ExecResult result;
    result.output = {{"heap_type", type_name},
                     {"initial_values", values},
                     {"initial_heap", initial_heap},
                     {"final_heap", final_heap},
                     {"size", heap.size()},
                     {"root", heap.top() != nullptr ? json(*heap.top()) : json(nullptr)},
                     {"extracted", extracted},
                     {"is_valid_heap", heap.is_valid_heap()},
                     {"results", results}};
    result.trace = std::move(trace);
    return result;
}

template <typename Heap>
ExecResult heap_sort_impl(const std::vector<int>& values, bool is_max) {
    Heap heap;
    heap.build(values);
    const std::vector<int> initial_heap = heap.data();
    const std::string type_name = is_max ? "MAX" : "MIN";
    const std::string rank_word = is_max ? "largest" : "smallest";

    TraceBuilder trace;
    trace.add("INITIALIZE",
              "Heapify [" + join_ints(values) + "] into a " + type_name + "-heap with Floyd's O(n) "
              "build: [" + join_ints(initial_heap) + "].",
              {{"array", initial_heap}, {"heap_type", type_name}});

    Heap working = heap;
    std::vector<int> extraction_order;
    while (!working.empty()) {
        const auto next = working.extract_root();
        if (!next.has_value()) break;
        extraction_order.push_back(*next);
        const std::vector<int> remaining = working.data();
        trace.add("EXTRACT_ROOT",
                  "Pop the root " + std::to_string(*next) + " (the " + rank_word +
                      " value still in the heap), move the last array entry to the root and sift "
                      "down. Sorted output so far: [" + join_ints(extraction_order) +
                      "]; heap array: [" + join_ints(remaining) + "].",
                  {{"extracted", *next},
                   {"sorted_so_far", extraction_order},
                   {"array", remaining},
                   {"remaining", working.size()}});
    }

    const std::vector<int> sorted = heap.heap_sort();
    trace.add("RESULT",
              "Extracting all " + std::to_string(sorted.size()) + " roots yields [" +
                  join_ints(sorted) + "] (" + (is_max ? "descending" : "ascending") +
                  " order) in O(n log n) time.",
              {{"sorted", sorted}});

    ExecResult result;
    result.output = {{"heap_type", type_name},
                     {"input", values},
                     {"sorted", sorted},
                     {"size", sorted.size()},
                     {"order", is_max ? "DESCENDING" : "ASCENDING"},
                     {"initial_heap", initial_heap},
                     {"extraction_order", extraction_order}};
    result.trace = std::move(trace);
    return result;
}

// ===========================================================================
// Module 10 - Traffic requests inside a heap-backed priority queue
// ===========================================================================
struct TrafficRequest {
    std::string code;
    int priority = 0;
    long long wait_ms = 0;
};

json request_json(const TrafficRequest& request) {
    return {{"code", request.code}, {"priority", request.priority}, {"wait_ms", request.wait_ms}};
}

json requests_array(const std::vector<TrafficRequest>& requests) {
    json out = json::array();
    for (const TrafficRequest& request : requests) out.push_back(request_json(request));
    return out;
}

std::vector<TrafficRequest> parse_requests(const json& in, const char* key, FieldErrors& errors,
                                           std::size_t max_items) {
    std::vector<TrafficRequest> requests;
    if (!in.contains(key)) {
        errors.add(key, std::string(key) + " is required");
        return requests;
    }
    const json& arr = in.at(key);
    if (!arr.is_array()) {
        errors.add(key, std::string(key) + " must be an array of request objects");
        return requests;
    }
    if (arr.empty() || arr.size() > max_items) {
        errors.add(key, std::string(key) + " must contain between 1 and " +
                            std::to_string(max_items) + " requests");
        return requests;
    }
    for (std::size_t i = 0; i < arr.size(); ++i) {
        const std::string path = std::string(key) + "[" + std::to_string(i) + "]";
        const json& item = arr[i];
        if (!item.is_object()) {
            errors.add(path, "Each request must be an object {code, priority, wait_ms}");
            continue;
        }
        reject_unknown(item, {"code", "priority", "wait_ms"}, errors, path);
        TrafficRequest request;
        bool valid = true;

        if (!item.contains("code") || !item.at("code").is_string()) {
            errors.add(path + ".code", "code is required and must be a string");
            valid = false;
        } else {
            request.code = item.at("code").get<std::string>();
            if (request.code.empty() || request.code.size() > 24) {
                errors.add(path + ".code", "code must be between 1 and 24 characters");
                valid = false;
            }
            for (char c : request.code) {
                if (static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) > 0x7e) {
                    errors.add(path + ".code", "code must contain printable ASCII characters only");
                    valid = false;
                    break;
                }
            }
        }

        long long priority = 0;
        if (!item.contains("priority")) {
            errors.add(path + ".priority", "priority is required");
            valid = false;
        } else if (!read_int_value(item.at("priority"), priority) || priority < 1 ||
                   priority > 10) {
            errors.add(path + ".priority", "priority must be an integer between 1 and 10");
            valid = false;
        } else {
            request.priority = static_cast<int>(priority);
        }

        long long wait_ms = 0;
        if (!item.contains("wait_ms")) {
            errors.add(path + ".wait_ms", "wait_ms is required");
            valid = false;
        } else if (!read_int_value(item.at("wait_ms"), wait_ms) || wait_ms < 0 ||
                   wait_ms > 3600000) {
            errors.add(path + ".wait_ms", "wait_ms must be an integer between 0 and 3600000");
            valid = false;
        } else {
            request.wait_ms = wait_ms;
        }

        if (valid) requests.push_back(request);
    }
    return requests;
}

// Higher priority wins; PriorityQueue breaks ties by insertion sequence.
struct RequestPriority {
    bool operator()(const TrafficRequest& a, const TrafficRequest& b) const {
        return a.priority > b.priority;
    }
};

// Strict weak ordering for heapsort: primary key, secondary key, then code.
struct RequestOrder {
    bool by_wait = true;
    bool operator()(const TrafficRequest& a, const TrafficRequest& b) const {
        if (by_wait) {
            if (a.wait_ms != b.wait_ms) return a.wait_ms > b.wait_ms;
            if (a.priority != b.priority) return a.priority > b.priority;
        } else {
            if (a.priority != b.priority) return a.priority > b.priority;
            if (a.wait_ms != b.wait_ms) return a.wait_ms > b.wait_ms;
        }
        return a.code < b.code;
    }
};

template <typename T>
json opt_json(const T* value) {
    return value != nullptr ? json(*value) : json(nullptr);
}

}  // namespace

// ===========================================================================
// Module 9 - Heaps
// ===========================================================================
ExecResult h_build_heap(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"values", "heap_type"}, errors);
    const auto values = read_int_array(in, "values", errors, true, 1, 64, -1000000, 1000000);
    const bool is_max = parse_heap_type(in, errors);
    if (errors.any()) errors.raise();
    if (is_max) return build_heap_impl<ads::MaxHeap<int>>(values.values, true);
    return build_heap_impl<ads::MinHeap<int>>(values.values, false);
}

ExecResult h_heap_insert_extract(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"values", "heap_type", "operations"}, errors);
    const auto values = read_int_array(in, "values", errors, true, 1, 64, -1000000, 1000000);
    const bool is_max = parse_heap_type(in, errors);
    const auto ops = parse_heap_ops(in, errors);
    if (errors.any()) errors.raise();
    if (is_max) {
        return heap_insert_extract_impl<ads::MaxHeap<int>>(values.values, ops, true);
    }
    return heap_insert_extract_impl<ads::MinHeap<int>>(values.values, ops, false);
}

ExecResult h_heap_sort(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"values", "heap_type"}, errors);
    const auto values = read_int_array(in, "values", errors, true, 1, 64, -1000000, 1000000);
    const bool is_max = parse_heap_type(in, errors);
    if (errors.any()) errors.raise();
    if (is_max) return heap_sort_impl<ads::MaxHeap<int>>(values.values, true);
    return heap_sort_impl<ads::MinHeap<int>>(values.values, false);
}

ExecResult h_convert_heap(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"values"}, errors);
    const auto values = read_int_array(in, "values", errors, true, 1, 64, -1000000, 1000000);
    if (errors.any()) errors.raise();

    const std::vector<int>& v = values.values;
    int comparisons = 0;
    for (std::size_t i = 1; i < v.size(); ++i) {
        const std::size_t parent = (i - 1) / 2;
        ++comparisons;
        if (v[i] < v[parent]) {
            errors.add("values",
                       "values is not a valid min-heap: values[" + std::to_string(i) + "]=" +
                           std::to_string(v[i]) + " is smaller than its parent values[" +
                           std::to_string(parent) + "]=" + std::to_string(v[parent]) +
                           " (a min-heap requires every parent <= its children)");
            errors.raise();
        }
    }

    ads::MaxHeap<int> heap;
    std::vector<std::vector<int>> states;
    heap.build(v, &states);
    const std::vector<int> max_array = heap.data();
    const std::size_t first_internal = v.size() / 2;

    TraceBuilder trace;
    trace.add("VERIFY_MIN_HEAP",
              "Check all " + std::to_string(comparisons) + " parent/child pairs: for every index i > 0, "
              "values[(i-1)/2] <= values[i]. The input is a valid min-heap with minimum " +
                  std::to_string(v.front()) + " at index 0.",
              {{"array", v}, {"valid_min_heap", true}, {"comparisons", comparisons}});
    trace.add("REBUILD_AS_MAX_HEAP",
              "Keep the same array slots but reverse the comparator: every parent must now be >= "
              "its children. Run Floyd's bottom-up sift-down over internal indices " +
                  std::to_string(first_internal) + " down to 0.",
              {{"array", v}, {"passes", states.size()}});
    const std::size_t passes = v.size() / 2;
    for (std::size_t pass = 0; pass < states.size(); ++pass) {
        const std::size_t node_index = passes - 1 - pass;
        trace.add("SIFT_DOWN",
                  "Pass " + std::to_string(pass + 1) + ": sift the value at index " +
                      std::to_string(node_index) + " below the larger of its children -> [" +
                      join_ints(states[pass]) + "].",
                  {{"array", states[pass]},
                   {"pass", static_cast<int>(pass + 1)},
                   {"passes", static_cast<int>(states.size())},
                   {"sift_index", static_cast<int>(node_index)}});
    }
    trace.add("RESULT",
              "The same elements now form a valid max-heap [" + join_ints(max_array) +
                  "]; the new root is " + std::to_string(heap.top() != nullptr ? *heap.top() : 0) +
                  ".",
              {{"array", max_array}, {"is_valid_max_heap", heap.is_valid_heap()}});

    ExecResult result;
    result.output = {{"input", v},
                     {"valid_min_heap", true},
                     {"comparisons", comparisons},
                     {"min_heap_root", v.front()},
                     {"max_heap", max_array},
                     {"max_heap_root", opt_json(heap.top())},
                     {"size", heap.size()},
                     {"is_valid_max_heap", heap.is_valid_heap()},
                     {"states", states},
                     {"passes", states.size()}};
    result.trace = std::move(trace);
    return result;
}

// ===========================================================================
// Module 10 - Priority queue operations
// ===========================================================================
ExecResult h_priority_queue_ops(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"requests", "serve_count"}, errors);
    const std::vector<TrafficRequest> requests = parse_requests(in, "requests", errors, 32);
    const long long requested_serve =
        get_int(in, "serve_count", errors, false, static_cast<long long>(requests.size()), 0, 32);
    if (errors.any()) errors.raise();

    const long long requested = in.contains("serve_count")
                                    ? requested_serve
                                    : static_cast<long long>(requests.size());

    ads::PriorityQueue<TrafficRequest, RequestPriority> queue(RequestPriority{});
    TraceBuilder trace;
    trace.add("INITIALIZE",
              "Create an empty heap-backed priority queue. Rank rule: higher priority (1-10) is "
              "served first; equal priorities are served in FIFO insertion order because each "
              "entry carries an increasing sequence number.",
              {{"queue", json::array()}, {"size", 0}});

    for (std::size_t i = 0; i < requests.size(); ++i) {
        const TrafficRequest& request = requests[i];
        queue.push(request);
        const std::vector<TrafficRequest> snapshot = queue.snapshot();
        const std::string top_code = queue.top() != nullptr ? queue.top()->code : std::string("-");
        trace.add("ENQUEUE",
                  "Enqueue " + request.code + " (priority " + std::to_string(request.priority) +
                      ", wait " + std::to_string(request.wait_ms) + " ms) with insertion sequence " +
                      std::to_string(i) +
                      ": append it at the end of the heap array and sift up while it outranks its "
                      "parent. Heap now holds " +
                      std::to_string(queue.size()) + " request(s); the root is " + top_code + ".",
                  {{"operation_index", static_cast<int>(i)},
                   {"code", request.code},
                   {"priority", request.priority},
                   {"wait_ms", request.wait_ms},
                   {"insertion_sequence", i},
                   {"heap", requests_array(snapshot)},
                   {"size", queue.size()},
                   {"top", queue.top() != nullptr ? json(request_json(*queue.top())) : json(nullptr)}});
    }

    json served = json::array();
    for (long long order = 1; order <= requested && !queue.empty(); ++order) {
        const auto popped = queue.pop();
        if (!popped.has_value()) break;
        const std::vector<TrafficRequest> snapshot = queue.snapshot();
        json entry = request_json(*popped);
        entry["served_order"] = order;
        served.push_back(entry);
        std::string explanation = "Serve the root " + popped->code + " (priority " +
                                  std::to_string(popped->priority) + ", waited " +
                                  std::to_string(popped->wait_ms) + " ms) as request #" +
                                  std::to_string(order) +
                                  ". Move the last heap entry to the root and sift down; " +
                                  std::to_string(queue.size()) + " request(s) remain.";
        if (queue.top() != nullptr) {
            explanation += " Next to be served: " + queue.top()->code + " (priority " +
                           std::to_string(queue.top()->priority) + ").";
        } else {
            explanation += " The queue is now empty.";
        }
        trace.add("SERVE_HIGHEST", explanation,
                  {{"operation_index", static_cast<int>(order - 1)},
                   {"served_order", order},
                   {"served", request_json(*popped)},
                   {"heap", requests_array(snapshot)},
                   {"size", queue.size()},
                   {"top", queue.top() != nullptr ? json(request_json(*queue.top())) : json(nullptr)}});
    }
    if (requested > 0 && served.size() < static_cast<std::size_t>(requested) &&
        queue.empty() && requests.size() < static_cast<std::size_t>(requested)) {
        trace.add("EMPTY",
                  "The queue became empty after " + std::to_string(served.size()) +
                      " request(s); no more requests can be served even though serve_count was " +
                      std::to_string(requested) + ".",
                  {{"heap", json::array()}, {"size", 0}});
    }

    const std::vector<TrafficRequest> remaining = queue.snapshot();
    trace.add("RESULT",
              "Served " + std::to_string(served.size()) + " of " +
                  std::to_string(requests.size()) + " request(s); " + std::to_string(remaining.size()) +
                  " remain waiting in the heap.",
              {{"heap", requests_array(remaining)}, {"size", remaining.size()}});

    ExecResult result;
    result.output = {{"requests", requests_array(requests)},
                     {"serve_count_requested", requested},
                     {"served", served},
                     {"served_count", served.size()},
                     {"remaining", requests_array(remaining)},
                     {"remaining_count", remaining.size()},
                     {"empty", queue.empty()},
                     {"rank_rule", "higher priority first; ties by FIFO insertion order"}};
    result.trace = std::move(trace);
    return result;
}

// ===========================================================================
// Module 10 - Heap sort of traffic requests
// ===========================================================================
ExecResult h_heap_sort_requests(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"entries", "sort_by"}, errors);
    const std::vector<TrafficRequest> entries = parse_requests(in, "entries", errors, 32);
    const std::string sort_by = get_string(in, "sort_by", errors, false, "wait_ms", 1, 16);
    if (in.contains("sort_by") && sort_by != "wait_ms" && sort_by != "priority") {
        errors.add("sort_by", "sort_by must be 'wait_ms' or 'priority'");
    }
    if (errors.any()) errors.raise();

    const bool by_wait = sort_by == "wait_ms";
    ads::BinaryHeap<TrafficRequest, RequestOrder> heap(RequestOrder{by_wait});
    std::vector<std::vector<TrafficRequest>> states;
    heap.build(entries, &states);
    const std::vector<TrafficRequest> initial_heap = heap.data();

    TraceBuilder trace;
    trace.add("INITIALIZE",
              "Build a max-heap of " + std::to_string(entries.size()) + " vehicle requests ordered by " +
                  (by_wait ? std::string("wait_ms") : std::string("priority")) +
                  " (largest first). Ties compare the other key (largest first), then the code "
                  "alphabetically, so the order is total and deterministic.",
              {{"comparator", by_wait ? "wait_ms desc, priority desc, code asc"
                                      : "priority desc, wait_ms desc, code asc"}});
    for (std::size_t pass = 0; pass < states.size(); ++pass) {
        trace.add("SIFT_DOWN",
                  "Floyd pass " + std::to_string(pass + 1) + " of " + std::to_string(states.size()) +
                      " places the highest-ranked remaining request for this subtree at its root.",
                  {{"heap", requests_array(states[pass])},
                   {"pass", static_cast<int>(pass + 1)},
                   {"passes", static_cast<int>(states.size())}});
    }

    ads::BinaryHeap<TrafficRequest, RequestOrder> working = heap;
    std::vector<TrafficRequest> sorted;
    while (!working.empty()) {
        const auto next = working.extract_root();
        if (!next.has_value()) break;
        sorted.push_back(*next);
        const std::vector<TrafficRequest> remaining = working.data();
        trace.add("EXTRACT_ROOT",
                  "Serve/extract the root " + next->code + " (" +
                      (by_wait ? "wait " + std::to_string(next->wait_ms) + " ms, priority " +
                                     std::to_string(next->priority)
                               : "priority " + std::to_string(next->priority) + ", wait " +
                                     std::to_string(next->wait_ms) + " ms") +
                      "). It is now locked into sorted position " + std::to_string(sorted.size()) +
                      "; the remaining " + std::to_string(remaining.size()) +
                      " request(s) are sifted back into heap order.",
                  {{"extracted", request_json(*next)},
                   {"served_order", sorted.size()},
                   {"heap", requests_array(remaining)},
                   {"remaining", remaining.size()},
                   {"sorted_so_far", requests_array(sorted)}});
    }

    trace.add("RESULT",
              "Heap sort extracted every request in one pass; final order: " +
                  join_strings([&sorted]() {
                      std::vector<std::string> codes;
                      for (const TrafficRequest& request : sorted) codes.push_back(request.code);
                      return codes;
                  }()) +
                  ".",
              {{"sorted", requests_array(sorted)}});

    std::vector<std::string> codes;
    for (const TrafficRequest& request : sorted) codes.push_back(request.code);

    ExecResult result;
    result.output = {
        {"entries", requests_array(entries)},
        {"sort_by", sort_by},
        {"sorted", requests_array(sorted)},
        {"sorted_codes", codes},
        {"size", sorted.size()},
        {"initial_heap", requests_array(initial_heap)},
        {"heap_states", [&states]() {
             json out = json::array();
             for (const auto& state : states) out.push_back(requests_array(state));
             return out;
         }()},
        {"comparison_rule", by_wait ? "wait_ms desc, then priority desc, then code asc"
                                    : "priority desc, then wait_ms desc, then code asc"}};
    result.trace = std::move(trace);
    return result;
}

}  // namespace stms::services::adlab
