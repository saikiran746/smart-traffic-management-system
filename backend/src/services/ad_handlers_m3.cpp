#include "ad_internal.hpp"

#include <functional>
#include <iterator>

#include "stms/ads/linked_list.hpp"
#include "stms/ads/linked_list_algorithms.hpp"

namespace stms::services::adlab {

namespace {

std::string digits_to_text(const std::vector<int>& digits) {
    // Digits are least-significant first; walk backwards for the decimal text.
    std::string text;
    bool started = false;
    for (auto it = digits.rbegin(); it != digits.rend(); ++it) {
        if (!started && *it == 0 && std::next(it) != digits.rend()) continue;
        started = true;
        text.push_back(static_cast<char>('0' + *it));
    }
    if (text.empty()) text = "0";
    return text;
}

std::string trim_copy(const std::string& text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
    return text.substr(begin, end - begin);
}

}  // namespace

// ===========================================================================
// Module 3 - Linked list algorithms
// ===========================================================================
ExecResult h_reverse_list(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"values"}, errors);
    const auto values = read_int_array(in, "values", errors, true, 1, 32, -1000000, 1000000);
    if (errors.any()) errors.raise();

    ads::PointerList<int> list;
    for (int value : values.values) list.push_back(value);

    TraceBuilder trace;
    trace.add("INITIALIZE",
              "Build the singly linked list [" + join_ints(values.values) + "] with push_back.",
              {{"list", values.values}});

    std::vector<std::string> rewires;
    list.reverse(&rewires);
    for (const std::string& line : rewires) {
        trace.add("REWIRE_NEXT", line + " (prev/current/next pointers walk forward once).", {});
    }
    const std::vector<int> reversed = list.to_vector();
    trace.add("RESULT",
              "All next pointers are flipped and the head now points at the old tail: [" +
                  join_ints(reversed) + "].",
              {{"list", reversed}});

    ExecResult result;
    result.output = {{"original", values.values}, {"reversed", reversed}, {"size", reversed.size()}};
    result.trace = std::move(trace);
    return result;
}

ExecResult h_floyd_cycle(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"values", "cycle_to"}, errors);
    const auto values = read_int_array(in, "values", errors, true, 1, 24, -1000000, 1000000);
    const long long cycle_to = get_int(in, "cycle_to", errors, false, -1, -1, 23);
    if (values.ok && cycle_to >= static_cast<long long>(values.values.size())) {
        errors.add("cycle_to", "cycle_to must be -1 (acyclic) or an index into values (0-" +
                                   std::to_string(values.values.size() - 1) + ")");
    }
    if (errors.any()) errors.raise();

    using Node = ads::PointerList<int>::Node;
    ads::PointerList<int> list;
    for (int value : values.values) list.push_back(value);
    if (cycle_to >= 0) list.make_cycle(static_cast<std::size_t>(cycle_to));

    const std::size_t n = values.values.size();
    auto index_of = [&list, n](Node* node) -> int {
        if (node == nullptr) return -1;
        Node* current = list.head();
        for (std::size_t i = 0; i < n && current != nullptr; ++i, current = current->next) {
            if (current == node) return static_cast<int>(i);
        }
        return -1;
    };

    TraceBuilder trace;
    trace.add("INITIALIZE",
              "Build the list [" + join_ints(values.values) + "] and " +
                  (cycle_to >= 0 ? "link the tail's next pointer to index " + std::to_string(cycle_to) +
                                       " (value " + std::to_string(values.values[cycle_to]) + ")."
                                 : std::string("leave the tail's next pointer null (acyclic).")) +
                  " slow and fast both start at the head.",
              {{"slow_index", 0},
               {"fast_index", 0},
               {"cycle_to", cycle_to >= 0 ? json(cycle_to) : json(nullptr)}});

    Node* slow = list.head();
    Node* fast = list.head();
    bool met = false;
    int steps = 0;
    while (fast != nullptr && fast->next != nullptr && steps <= static_cast<int>(n) + 1) {
        slow = slow->next;
        fast = fast->next->next;
        ++steps;
        const bool same = (slow == fast);
        trace.add("ADVANCE",
                  "Step " + std::to_string(steps) + ": slow moves one node to index " +
                      std::to_string(index_of(slow)) + " (value " + std::to_string(slow->value) +
                      "), fast moves two nodes to " +
                      (fast != nullptr ? "index " + std::to_string(index_of(fast)) + " (value " +
                                             std::to_string(fast->value) + ")"
                                       : std::string("null (end of list)")) +
                      (same ? " -> both pointers meet, so a cycle exists." : "."),
                  {{"slow_index", index_of(slow)},
                   {"fast_index", index_of(fast)},
                   {"met", same}});
        if (same) {
            met = true;
            break;
        }
    }

    // Authoritative answers come from the custom ADS functions.
    Node* entry = ads::detect_cycle(list);
    const bool has_cycle = entry != nullptr;
    const std::size_t cycle_len = has_cycle ? ads::cycle_length<int>(entry) : 0;

    if (has_cycle) {
        const int entry_index = index_of(entry);
        trace.add("ENTRY_SEARCH",
                  "A cycle was detected. Reset one pointer to the head (index 0) and keep the other at the meeting point (index " +
                      std::to_string(index_of(entry)) +
                      "); moving both one step at a time, their next meeting is the cycle entry.",
                  {{"slow_index", 0}, {"fast_index", index_of(entry)}});
        Node* a = list.head();
        Node* b = entry;
        int guard = 0;
        while (a != b && guard++ <= static_cast<int>(n) + 1) {
            a = a->next;
            b = b->next;
            trace.add("ENTRY_STEP",
                      "Move both pointers one step: indices " + std::to_string(index_of(a)) +
                          " and " + std::to_string(index_of(b)) +
                          (a == b ? " -> they meet at the cycle entry." : "."),
                      {{"slow_index", index_of(a)},
                       {"fast_index", index_of(b)},
                       {"same", a == b}});
        }
        trace.add("ENTRY_FOUND",
                  "The cycle begins at index " + std::to_string(entry_index) + " (value " +
                      std::to_string(entry->value) + ").",
                  {{"entry_index", entry_index}, {"entry_value", entry->value}});
        trace.add("COUNT_CYCLE",
                  "Walk once around the cycle from the entry until returning to it: cycle length " +
                      std::to_string(cycle_len) + ".",
                  {{"cycle_length", static_cast<int>(cycle_len)}});
    } else {
        trace.add("NO_CYCLE",
                  std::string(met ? "Pointers met" : "Fast reached null: the list is acyclic.") +
                      " detect_cycle returns null, so the cycle length is 0.",
                  {{"has_cycle", false}});
    }

    const int entry_index = has_cycle ? index_of(entry) : -1;
    ExecResult result;
    result.output = {{"has_cycle", has_cycle},
                     {"list_length", static_cast<int>(n)},
                     {"tail_links_to", cycle_to >= 0 ? json(cycle_to) : json(nullptr)},
                     {"cycle_entry_index", has_cycle ? json(entry_index) : json(nullptr)},
                     {"cycle_entry_value", has_cycle ? json(entry->value) : json(nullptr)},
                     {"cycle_length", static_cast<int>(cycle_len)},
                     {"advance_steps", steps}};
    result.trace = std::move(trace);
    return result;
}

ExecResult h_merge_sorted_lists(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"left", "right"}, errors);
    const auto left = read_int_array(in, "left", errors, true, 0, 32, -1000000, 1000000);
    const auto right = read_int_array(in, "right", errors, true, 0, 32, -1000000, 1000000);
    require_sorted_ascending(left.values, "left", errors);
    require_sorted_ascending(right.values, "right", errors);
    if (errors.any()) errors.raise();

    ads::PointerList<int> left_list;
    ads::PointerList<int> right_list;
    for (int value : left.values) left_list.push_back(value);
    for (int value : right.values) right_list.push_back(value);

    TraceBuilder trace;
    trace.add("INITIALIZE",
              "Two sorted lists: left = [" + join_ints(left.values) + "], right = [" +
                  join_ints(right.values) + "]. Both heads are the next candidates.",
              {{"left", left.values}, {"right", right.values}});

    std::vector<int> merged_so_far;
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < left.values.size() || j < right.values.size()) {
        const bool take_left =
            j >= right.values.size() ||
            (i < left.values.size() && left.values[i] <= right.values[j]);
        if (take_left) {
            const int value = left.values[i];
            merged_so_far.push_back(value);
            trace.add("SPLICE_LEFT",
                      "Compare left[" + std::to_string(i) + "]=" + std::to_string(value) + " with " +
                          (j < right.values.size() ? "right[" + std::to_string(j) + "]=" +
                                                         std::to_string(right.values[j])
                                                   : std::string("the end of right")) +
                          " -> take the left node " + std::to_string(value) +
                          " and splice it onto the merged tail.",
                      {{"source", "left"},
                       {"source_index", static_cast<int>(i)},
                       {"value", value},
                       {"merged_so_far", merged_so_far}});
            ++i;
        } else {
            const int value = right.values[j];
            merged_so_far.push_back(value);
            trace.add("SPLICE_RIGHT",
                      "Compare left[" + std::to_string(i) + "]=" + std::to_string(left.values[i]) +
                          " with right[" + std::to_string(j) + "]=" + std::to_string(value) +
                          " -> take the right node " + std::to_string(value) +
                          " and splice it onto the merged tail.",
                      {{"source", "right"},
                       {"source_index", static_cast<int>(j)},
                       {"value", value},
                       {"merged_so_far", merged_so_far}});
            ++j;
        }
    }

    // Authoritative merge uses the hand-written pointer-splicing routine.
    ads::PointerList<int> merged = ads::merge_sorted_lists(left_list, right_list);
    const std::vector<int> merged_values = merged.to_vector();
    trace.add("RESULT",
              "Both input lists were consumed; the spliced list is [" + join_ints(merged_values) +
                  "] in O(n + m) time.",
              {{"merged", merged_values}});

    ExecResult result;
    result.output = {{"merged", merged_values},
                     {"size", merged_values.size()},
                     {"left_remaining", left_list.to_vector()},
                     {"right_remaining", right_list.to_vector()}};
    result.trace = std::move(trace);
    return result;
}

ExecResult h_add_two_numbers(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"a", "b"}, errors);
    const auto a = read_int_array(in, "a", errors, true, 1, 32, 0, 9);
    const auto b = read_int_array(in, "b", errors, true, 1, 32, 0, 9);
    if (errors.any()) errors.raise();

    ads::PointerList<int> left;
    ads::PointerList<int> right;
    for (int digit : a.values) left.push_back(digit);
    for (int digit : b.values) right.push_back(digit);

    std::vector<std::string> steps;
    ads::PointerList<int> sum = ads::add_two_numbers(left, right, &steps);
    const std::vector<int> sum_digits = sum.to_vector();

    TraceBuilder trace;
    trace.add("INITIALIZE",
              "Digits are stored least-significant first: a = [" + join_ints(a.values) +
                  "] represents " + digits_to_text(a.values) + ", b = [" + join_ints(b.values) +
                  "] represents " + digits_to_text(b.values) + ". Walk both lists from the head with a carry.",
              {{"a_digits", a.values}, {"b_digits", b.values}, {"a_text", digits_to_text(a.values)},
               {"b_text", digits_to_text(b.values)}});
    for (const std::string& line : steps) {
        trace.add("ADD_DIGIT", "Add the current digits plus the carry: " + line + ".", {});
    }
    trace.add("RESULT",
              "Sum digits (least-significant first): [" + join_ints(sum_digits) + "] = " +
                  digits_to_text(sum_digits) + ".",
              {{"sum_digits", sum_digits}, {"sum_text", digits_to_text(sum_digits)}});

    ExecResult result;
    result.output = {{"sum_digits", sum_digits},
                     {"sum_text", digits_to_text(sum_digits)},
                     {"a_digits", a.values},
                     {"a_text", digits_to_text(a.values)},
                     {"b_digits", b.values},
                     {"b_text", digits_to_text(b.values)}};
    result.trace = std::move(trace);
    return result;
}

ExecResult h_intersect_sorted_lists(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"left", "right"}, errors);
    const auto left = read_int_array(in, "left", errors, true, 0, 32, -1000000, 1000000);
    const auto right = read_int_array(in, "right", errors, true, 0, 32, -1000000, 1000000);
    require_sorted_ascending(left.values, "left", errors);
    require_sorted_ascending(right.values, "right", errors);
    if (errors.any()) errors.raise();

    ads::PointerList<int> left_list;
    ads::PointerList<int> right_list;
    for (int value : left.values) left_list.push_back(value);
    for (int value : right.values) right_list.push_back(value);

    std::vector<std::string> steps;
    ads::PointerList<int> shared = ads::intersect_sorted_lists(left_list, right_list, &steps);
    const std::vector<int> shared_values = shared.to_vector();

    TraceBuilder trace;
    trace.add("INITIALIZE",
              "left = [" + join_ints(left.values) + "], right = [" + join_ints(right.values) +
                  "]. Both pointers start at the heads.",
              {{"left", left.values}, {"right", right.values}});
    int comparisons = 0;
    int matches = 0;
    for (const std::string& line : steps) {
        const bool is_compare = line.rfind("compare", 0) == 0;
        if (is_compare) {
            ++comparisons;
        } else {
            ++matches;
        }
        trace.add(is_compare ? "COMPARE" : "APPEND", line + ".", {});
    }
    trace.add("RESULT",
              "Shared values (in ascending order): [" + join_ints(shared_values) + "]. " +
                  std::to_string(comparisons) + " comparison(s), " + std::to_string(matches) +
                  " match(es).",
              {{"intersection", shared_values}, {"comparisons", comparisons}, {"matches", matches}});

    ExecResult result;
    result.output = {{"intersection", shared_values},
                     {"count", static_cast<int>(shared_values.size())},
                     {"comparisons", comparisons},
                     {"matches", matches}};
    result.trace = std::move(trace);
    return result;
}

namespace {

struct MLSpec {
    int value = 0;
    std::vector<MLSpec> child;
};

bool parse_ml_nodes(const json& arr, int depth, std::size_t& total, std::vector<MLSpec>& out,
                    FieldErrors& errors, const std::string& path) {
    if (!arr.is_array()) {
        errors.add(path, "must be an array of {value, child} nodes");
        return false;
    }
    if (depth > 8) {
        errors.add(path, "nesting is too deep (maximum child depth is 8)");
        return false;
    }
    bool ok = true;
    for (std::size_t i = 0; i < arr.size(); ++i) {
        const std::string item_path = path + "[" + std::to_string(i) + "]";
        const json& item = arr[i];
        if (!item.is_object()) {
            errors.add(item_path, "Each node must be an object {value, child}");
            ok = false;
            continue;
        }
        reject_unknown(item, {"value", "child"}, errors, item_path);
        long long value = 0;
        if (!item.contains("value") || !read_int_value(item.at("value"), value) || value < -1000000 ||
            value > 1000000) {
            errors.add(item_path + ".value",
                       "value is required and must be an integer between -1000000 and 1000000");
            ok = false;
            continue;
        }
        ++total;
        if (total > 64) {
            errors.add(path, "A multilevel list may contain at most 64 nodes in total");
            return false;
        }
        MLSpec spec;
        spec.value = static_cast<int>(value);
        if (item.contains("child") && !item.at("child").is_null()) {
            if (!parse_ml_nodes(item.at("child"), depth + 1, total, spec.child, errors,
                                item_path + ".child")) {
                ok = false;
            }
        }
        out.push_back(std::move(spec));
    }
    return ok;
}

}  // namespace

ExecResult h_flatten_multilevel(const json& in, FieldErrors& errors) {
    reject_unknown(in, {"nodes"}, errors);
    std::vector<MLSpec> specs;
    std::size_t total = 0;
    if (!in.contains("nodes")) {
        errors.add("nodes", "nodes is required");
    } else {
        const json& nodes = in.at("nodes");
        if (!nodes.is_array() || nodes.empty()) {
            errors.add("nodes", "nodes must be a non-empty array of {value, child} objects");
        } else {
            parse_ml_nodes(nodes, 0, total, specs, errors, "nodes");
        }
    }
    if (errors.any()) errors.raise();

    ads::MultiLevelList list;
    using MLNode = ads::MultiLevelList::Node;
    std::function<void(MLNode*, const std::vector<MLSpec>&)> add_children =
        [&list, &add_children](MLNode* parent, const std::vector<MLSpec>& children) {
            for (const MLSpec& child : children) {
                MLNode* node = list.add_child(parent, child.value);
                add_children(node, child.child);
            }
        };
    MLNode* tail = nullptr;
    for (const MLSpec& spec : specs) {
        MLNode* node = list.append(tail, spec.value);
        add_children(node, spec.child);
    }

    TraceBuilder trace;
    trace.add("INITIALIZE",
              "Build a multilevel list with " + std::to_string(total) +
                  " node(s); each node may own a child chain under `child`.",
              {{"nodes", in.at("nodes")}, {"node_count", static_cast<int>(total)}});

    std::vector<std::string> steps;
    const std::vector<int> order = list.flatten(&steps);
    for (const std::string& line : steps) {
        trace.add("SPLICE_CHILD", line + ".", {});
    }
    trace.add("RESULT",
              "Flattened single-level order: [" + join_ints(order) + "]. Every child chain was spliced "
              "directly after its parent in one pass.",
              {{"flattened", order}});

    ExecResult result;
    result.output = {{"flattened", order},
                     {"node_count", static_cast<int>(total)},
                     {"flattened_count", static_cast<int>(order.size())}};
    result.trace = std::move(trace);
    return result;
}

}  // namespace stms::services::adlab
