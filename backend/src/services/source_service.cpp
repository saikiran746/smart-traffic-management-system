#include "stms/services/source_service.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "stms/api/errors.hpp"
#include "stms/services/embedded_sources.hpp"

namespace stms::services {

using nlohmann::json;

namespace {

int count_lines(const std::string& code) {
    if (code.empty()) return 0;
    int lines = 1;
    for (char c : code) {
        if (c == '\n') ++lines;
    }
    // A trailing newline does not start an extra visible line.
    if (code.back() == '\n') --lines;
    return lines;
}

}  // namespace

SourceService::SourceService() {
    files_ = {
        {"include/stms/ads/hash_table.hpp",
         "Custom hash tables (chaining + open addressing)",
         "Hand-written separate-chaining and linear-probing hash tables. The engine uses the "
         "chaining table for vehicle, intersection and road lookups; the lab also shows buckets, "
         "collisions, tombstones and rehashing.",
         "ADS",
         1,
         {1},
         {{"class ChainingHashTable", "Separate chaining: every bucket heads a singly linked chain of nodes."},
          {"bool insert(const Key& key, const Value& value) {", "Insert or overwrite; rehashes when the load factor would exceed the configured maximum."},
          {"std::size_t bucket_for(const Key& key) const {", "Hash function maps a key to a bucket index (std::hash modulo bucket count)."},
          {"class OpenAddressingHashTable", "Open addressing: one entry per slot, linear probing on collision."},
          {"Slot& slot = slots_[(index + probe) % slots_.size()];", "Linear probing walk used by insert, find and remove."},
          {"std::vector<int> slot_states() const {", "Visualisation helper: 0 = empty, 1 = occupied, 2 = tombstone."}}},
        {"include/stms/ads/window.hpp",
         "Sliding window, two pointers, Kadane and monotonic stacks",
         "Fixed and variable sliding windows, the two-pointer pair-sum scan, Kadane's maximum "
         "subarray and next greater/smaller element via a monotonic stack built on LinkedStack.",
         "ADS",
         1,
         {1, 5},
         {{"inline MonotonicResult next_greater_element", "Monotonic decreasing stack resolves each index at most once -> O(n)."},
          {"inline MonotonicResult next_smaller_element", "Monotonic increasing stack variant for the next smaller element."},
          {"inline WindowResult max_sum_fixed_window", "Fixed-size window: add the entering element, remove the leaving element -> O(n)."},
          {"inline WindowResult min_subarray_len_at_least", "Variable-size window: grow right, shrink left while the sum still meets the target."},
          {"inline std::pair<int, int> two_pointer_pair_sum", "Two pointers on a sorted array: move left up or right down depending on the sum."},
          {"inline WindowResult max_subarray_kadane", "Kadane's algorithm: restart the running sum whenever it becomes negative."}}},
        {"include/stms/ads/linked_list.hpp",
         "Pointer-based linked lists, merging and Floyd cycle detection",
         "A pointer-splicing linked list with raw next/prev links and pooled ownership, plus "
         "merging of sorted lists and Floyd's tortoise-and-hare cycle detection.",
         "ADS",
         2,
         {2, 3},
         {{"class PointerList", "Owner pool keeps every node alive exactly once; next/prev are non-owning links."},
          {"Node* push_front(const T& value) {", "Head insertion in O(1)."},
          {"Node* push_back(const T& value) {", "Tail insertion in O(1) using the maintained tail pointer."},
          {"void reverse(std::vector<std::string>* trace = nullptr) {", "In-place reversal by rewiring next/prev pointers in one pass."},
          {"PointerList<T> merge_sorted_lists(PointerList<T>& left, PointerList<T>& right) {", "Splices nodes of two sorted lists into one sorted list without copying values."},
          {"detect_cycle(PointerList<T>& list) {", "Floyd's algorithm: slow moves 1 step, fast moves 2 steps; meeting implies a cycle."},
          {"cycle_length(typename PointerList<T>::Node* entry) {", "Walks once around the cycle starting at the entry node to count its length."}}},
        {"include/stms/ads/linked_list_algorithms.hpp",
         "Classic linked-list algorithms (Module 3)",
         "Curriculum algorithms that are not needed by the traffic engine but are demonstrated honestly "
         "in the lab: adding two numbers stored as digit lists, intersection of sorted lists, a "
         "circular list and flattening a multilevel list.",
         "ADS",
         3,
         {3},
         {{"PointerList<T> add_two_numbers", "Digit-by-digit addition with carry; digits are stored least-significant first."},
          {"PointerList<T> intersect_sorted_lists", "Two-pointer merge-style scan keeping values present in both sorted lists."},
          {"class MultiLevelList", "Each node may own a child chain; nodes are kept in a pool for stable pointers."},
          {"std::vector<int> flatten(std::vector<std::string>* steps = nullptr) {", "Splices each child chain directly after its parent, then continues into the child."}}},
        {"include/stms/ads/stack.hpp",
         "Linked stacks, MinStack and expression tools",
         "LIFO linked stack, an O(1) MinStack with a parallel minimum stack, balanced-symbol checking, "
         "infix to postfix conversion and postfix evaluation.",
         "ADS",
         4,
         {4},
         {{"class LinkedStack", "Each push allocates a node that points to the previous top; pop frees the top node."},
          {"class MinStack", "Parallel stack stores the current minimum with every push, so get-min is O(1)."},
          {"inline ExpressionResult check_balanced", "Opening brackets are pushed; a closing bracket must match the stack top."},
          {"inline ExpressionResult infix_to_postfix", "Shunting-yard style loop: operands are emitted, operators wait on the stack by precedence."},
          {"inline ExpressionResult evaluate_postfix", "Operands are pushed; an operator pops two operands and pushes the result."}}},
        {"include/stms/ads/queue.hpp",
         "Linked queue and stack/queue simulations",
         "FIFO linked queue with O(1) enqueue/dequeue. The engine keeps one LinkedQueue per approach; "
         "the lab also demonstrates a stack built from queues and a queue built from stacks.",
         "ADS",
         5,
         {5},
         {{"class LinkedQueue", "Head = front (dequeue), tail = back (enqueue); both operations are O(1)."},
          {"class StackUsingQueues", "push moves all elements between two queues so the newest element ends up at the front."},
          {"class QueueUsingStacks", "inbox receives pushes; when outbox is empty it is refilled by popping inbox (amortised O(1))."}}},
        {"include/stms/ads/binary_tree.hpp",
         "Binary tree traversals and binary search tree",
         "Level-order construction, preorder/inorder/postorder/level-order traversals, height, top and "
         "right views, plus a BinarySearchTree with insertion, search, deletion and validation.",
         "ADS",
         6,
         {6, 7},
         {{"class BinaryTree", "Level-order construction uses a FIFO queue of parents waiting for children."},
          {"std::vector<T> top_view() const {", "Keeps the first value seen at each horizontal distance during level-order traversal."},
          {"std::vector<T> right_view() const {", "Takes the last node of every level during a level-order scan."},
          {"class BinarySearchTree", "Left subtree < node < right subtree for every node."},
          {"static bool validate(const Node* node, const T* low, const T* high) {", "Checks the ordering invariant with propagated (low, high) bounds."}}},
        {"include/stms/ads/avl_tree.hpp",
         "AVL and Red-Black balanced trees",
         "AVL tree with balance factors and the four rotation cases, and a CLRS-style Red-Black tree "
         "with a shared black sentinel. Both restore their invariants after insertion and deletion.",
         "ADS",
         8,
         {8},
         {{"class AVLTree", "Height-balanced BST; every node stores its height and keeps |balance factor| <= 1."},
          {"static std::unique_ptr<Node> rotate_right(std::unique_ptr<Node> node) {", "Right rotation promotes the left child and re-parents the middle subtree."},
          {"static std::unique_ptr<Node> rotate_left(std::unique_ptr<Node> node) {", "Left rotation mirrors the right rotation."},
          {"static int balance_factor(const Node* node) {", "Balance factor = height(left) - height(right); values outside [-1, 1] require rotation."},
          {"class RedBlackTree", "Nodes carry a colour; a shared sentinel represents every null leaf."},
          {"void insert_fixup(Node* z) {", "Restores Red-Black properties by recolouring and rotating up the tree."},
          {"void delete_fixup(Node* x) {", "Fixes the double-black deficit after deletion with sibling recolouring/rotations."},
          {"bool is_valid() const {", "Validates root colour, no red-red edge and equal black height on every path."}}},
        {"include/stms/ads/heap.hpp",
         "Binary heaps and priority queue",
         "Array-backed max/min heap with sift-up and sift-down, Floyd O(n) bottom-up construction, "
         "in-place heapsort and a heap-backed priority queue with deterministic FIFO tie-breaking.",
         "ADS",
         9,
         {9, 10},
         {{"class BinaryHeap", "Complete binary tree in an array: children of i are 2i+1 and 2i+2."},
          {"void sift_up(std::size_t index) {", "Insertion:bubble the new element toward the root while it outranks its parent."},
          {"void sift_down(std::size_t index) {", "Extraction/build: swap with the better child until the heap property holds."},
          {"void build(const std::vector<T>& values, std::vector<std::vector<T>>* states = nullptr) {", "Floyd's method: sift down from the last internal node to index 0 -> O(n)."},
          {"std::vector<T> heap_sort() {", "Repeatedly extract the root; a MaxHeap yields descending order, a MinHeap ascending."},
          {"class PriorityQueue", "Heap of entries plus insertion sequence numbers so equal priorities are served FIFO."}}},
        {"src/simulation/engine.cpp",
         "Traffic simulation engine (ADS integration)",
         "Deterministic discrete-time engine. This curated file shows where the hand-written data "
         "structures are used: hash tables for lookups, linked queues for approach queues, a priority "
         "queue for emergency requests and fixed-size sampling for rolling metrics.",
         "Engine integration",
         0,
         {1, 5, 9, 10},
         {{"ads::ChainingHashTable<int, int> intersection_lookup;", "Custom hash table: intersection id -> runtime index."},
          {"ads::ChainingHashTable<long long, std::size_t> vehicle_lookup;", "Custom hash table: vehicle id -> index in the vehicle vector."},
          {"std::array<ads::LinkedQueue<long long>, kApproachCount> queues;", "Custom FIFO linked queue per approach (N, S, E, W)."},
          {"ads::PriorityQueue<EmergencyRequest, EmergencyCompare> emergency_requests{EmergencyCompare{}};", "Custom heap-backed priority queue ranking emergency requests by priority."},
          {"constexpr std::int64_t kReleaseIntervalMs = 2000;", "Release rule: at most one vehicle per served approach every 2000 ms of green."},
          {"void transition_state(IntersectionRuntime& rt", "All signal state changes pass through here, enforcing GREEN -> YELLOW -> ALL_RED -> GREEN."},
          {"metrics.congestion_score = std::round(100.0 * (0.6 * q + 0.4 * w) * 10.0) / 10.0;", "Transparent congestion index bounded to 0-100."},
          {"void record_samples() {", "One metrics sample per simulated second: a fixed-width tumbling window for charts."}}},
        {"src/strategies/strategies.cpp",
         "Signal strategies: Fixed-Time, Adaptive, Emergency-Priority",
         "The three signal controllers. Strategies only run at the ALL_RED decision point and return a "
         "desired phase plus green duration; the engine validates bounds and owns the transitions.",
         "Strategy",
         0,
         {1, 9, 10},
         {{"SignalDecision FixedTimeStrategy::decide", "Fixed-Time cycles through phases using each phase's default green."},
          {"SignalDecision AdaptiveStrategy::decide", "Adaptive scores every phase by queued demand and accumulated waiting time."},
          {"SignalDecision EmergencyPriorityStrategy::decide", "Emergency-Priority prioritises the phase that serves the highest-priority waiting emergency vehicle."}}},
    };
}

const SourceService::CuratedFile* SourceService::find_file(const std::string& id) const {
    for (const CuratedFile& file : files_) {
        if (file.id == id) return &file;
    }
    return nullptr;
}

bool SourceService::has_file(const std::string& id) const { return find_file(id) != nullptr; }

std::string SourceService::content(const std::string& id) const {
    const CuratedFile* file = find_file(id);
    if (file == nullptr) throw std::out_of_range("Unknown curated source id");
    for (const auto& entry : embedded::files()) {
        if (entry.first == id) return entry.second;
    }
    throw std::out_of_range("Curated source was not embedded at build time: " + id);
}

int SourceService::find_line(const std::string& code, const std::string& needle) {
    if (needle.empty()) return 0;
    std::size_t position = 0;
    int line = 1;
    while (position <= code.size()) {
        const std::size_t end = code.find('\n', position);
        // Annotations name a distinctive fragment, which may be indented in
        // the curated file. Search inside the line rather than only at its
        // start so line numbers stay correct when formatting changes.
        const std::size_t found = code.find(needle, position);
        if (found != std::string::npos && (end == std::string::npos || found < end)) return line;
        if (end == std::string::npos) break;
        position = end + 1;
        ++line;
    }
    return 0;
}

json SourceService::file_json(const CuratedFile& file, bool include_code) const {
    std::string code;
    try {
        code = content(file.id);
    } catch (const std::exception&) {
        code.clear();
    }
    json annotations = json::array();
    for (const Annotation& annotation : file.annotations) {
        const int line = find_line(code, annotation.find);
        annotations.push_back({{"line", line}, {"find", annotation.find}, {"note", annotation.note}});
    }
    json out = {
        {"id", file.id},
        {"path", file.id},
        {"title", file.title},
        {"summary", file.summary},
        {"category", file.category},
        {"module_number", file.module_number},
        {"modules", file.modules},
        {"language", "cpp"},
        {"line_count", count_lines(code)},
        {"annotations", std::move(annotations)},
    };
    if (include_code) out["code"] = std::move(code);
    return out;
}

json SourceService::list_files() const {
    json items = json::array();
    for (const CuratedFile& file : files_) items.push_back(file_json(file, false));
    const std::size_t count = items.size();
    return json{{"items", std::move(items)}, {"count", count}};
}

json SourceService::get_file(const std::string& id) const {
    const CuratedFile* file = find_file(id);
    if (file == nullptr) {
        throw api::not_found("SOURCE_NOT_FOUND", "No curated source file with id '" + id + "'",
                             {{"id", id}});
    }
    return file_json(*file, true);
}

json SourceService::source_for_algorithm(const std::string& algorithm, const std::string& source_id,
                                         const std::string& symbol) const {
    const CuratedFile* file = find_file(source_id);
    if (file == nullptr) {
        throw api::ApiError(500, "SOURCE_NOT_AVAILABLE",
                            "Source metadata for algorithm '" + algorithm + "' is not available");
    }
    json out = file_json(*file, true);
    out["algorithm"] = algorithm;
    out["source_id"] = source_id;
    out["symbol"] = symbol;
    out["highlight_line"] = find_line(out.value("code", std::string()), symbol);
    return out;
}

}  // namespace stms::services
