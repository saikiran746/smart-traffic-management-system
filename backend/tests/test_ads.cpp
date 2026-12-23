#include "catch.hpp"

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

#include "stms/ads/avl_tree.hpp"
#include "stms/ads/binary_tree.hpp"
#include "stms/ads/hash_table.hpp"
#include "stms/ads/heap.hpp"
#include "stms/ads/linked_list.hpp"
#include "stms/ads/queue.hpp"
#include "stms/ads/stack.hpp"
#include "stms/ads/window.hpp"

using namespace stms::ads;

TEST_CASE("Chaining hash table insert/find/remove/resize") {
    ChainingHashTable<std::string, int> table(4);
    REQUIRE(table.insert("alpha", 1));
    REQUIRE_FALSE(table.insert("alpha", 2));  // update, not insert
    REQUIRE(*table.find("alpha") == 2);
    for (int i = 0; i < 100; ++i) table.insert("key" + std::to_string(i), i);
    REQUIRE(table.size() == 101);
    REQUIRE(table.capacity() > 4);
    REQUIRE(*table.find("key99") == 99);
    REQUIRE(table.remove("alpha"));
    REQUIRE_FALSE(table.contains("alpha"));
    REQUIRE_FALSE(table.remove("missing"));
    REQUIRE(table.load_factor() <= 0.75 + 1e-9);
}

TEST_CASE("Open addressing handles collisions and tombstones") {
    OpenAddressingHashTable<int, int> table(8);
    REQUIRE(table.insert(1, 10));
    REQUIRE(table.insert(9, 90));  // collides with 1 for capacity 8
    REQUIRE(table.size() == 2);
    REQUIRE(*table.find(9) == 90);
    REQUIRE(table.remove(1));
    REQUIRE(table.tombstones() == 1);
    REQUIRE(table.insert(17, 170));  // should reuse tombstone or probe
    REQUIRE(*table.find(17) == 170);
    REQUIRE(table.find(1) == nullptr);
    for (int i = 0; i < 50; ++i) table.insert(100 + i, i);
    REQUIRE(table.size() == 52);
    REQUIRE(*table.find(149) == 49);
}

TEST_CASE("Pointer list operations, reversal and cycle detection") {
    PointerList<int> list;
    for (int i = 0; i < 5; ++i) list.push_back(i);
    list.push_front(-1);
    REQUIRE(list.to_vector() == std::vector<int>{-1, 0, 1, 2, 3, 4});
    list.reverse();
    REQUIRE(list.to_vector() == std::vector<int>{4, 3, 2, 1, 0, -1});
    REQUIRE(list.erase_at(0));
    REQUIRE(list.to_vector().front() == 3);
    REQUIRE(detect_cycle(list) == nullptr);
    list.make_cycle(2);
    auto* entry = detect_cycle(list);
    REQUIRE(entry != nullptr);
    REQUIRE(cycle_length<int>(entry) == 3);
    list.break_cycle();
}

TEST_CASE("Merge two sorted lists by splicing nodes") {
    PointerList<int> a;
    PointerList<int> b;
    for (int v : {1, 4, 7}) a.push_back(v);
    for (int v : {2, 3, 9}) b.push_back(v);
    auto merged = merge_sorted_lists(a, b);
    REQUIRE(merged.to_vector() == std::vector<int>{1, 2, 3, 4, 7, 9});
    REQUIRE(a.empty());
    REQUIRE(b.empty());
}

TEST_CASE("Stacks: LIFO, min stack and balanced parentheses") {
    LinkedStack<int> stack;
    REQUIRE_FALSE(stack.pop().has_value());
    stack.push(1);
    stack.push(2);
    REQUIRE(*stack.peek() == 2);
    REQUIRE(*stack.pop() == 2);
    REQUIRE(stack.size() == 1);

    MinStack<int> min_stack;
    for (int v : {5, 3, 7, 2, 8}) min_stack.push(v);
    REQUIRE(*min_stack.min() == 2);
    min_stack.pop();
    min_stack.pop();
    REQUIRE(*min_stack.min() == 3);

    REQUIRE(check_balanced("{[()()]}").ok);
    REQUIRE_FALSE(check_balanced("{[(])}").ok);
    REQUIRE_FALSE(check_balanced("((").ok);
    REQUIRE(check_balanced("no brackets").ok);
}

TEST_CASE("Expression conversion and evaluation") {
    auto postfix = infix_to_postfix("3 + 4 * 2 / ( 1 - 5 ) ^ 2");
    REQUIRE(postfix.ok);
    auto value = evaluate_postfix(postfix.value);
    REQUIRE(value.ok);
    REQUIRE(std::stod(value.value) == Approx(3.5).epsilon(0.001));
    REQUIRE_FALSE(infix_to_postfix("(3+4").ok);
    REQUIRE_FALSE(evaluate_postfix("+").ok);
}

TEST_CASE("Queues and queue/stack adapters") {
    LinkedQueue<int> queue;
    REQUIRE_FALSE(queue.pop().has_value());
    for (int i = 0; i < 4; ++i) queue.push(i);
    REQUIRE(*queue.front() == 0);
    REQUIRE(*queue.pop() == 0);
    REQUIRE(queue.size() == 3);

    StackUsingQueues<int> stack;
    stack.push(1);
    stack.push(2);
    stack.push(3);
    REQUIRE(*stack.pop() == 3);
    REQUIRE(*stack.pop() == 2);

    QueueUsingStacks<int> adapter;
    adapter.push(1);
    adapter.push(2);
    adapter.push(3);
    REQUIRE(*adapter.pop() == 1);
    adapter.push(4);
    REQUIRE(*adapter.pop() == 2);
    REQUIRE(*adapter.pop() == 3);
    REQUIRE(*adapter.pop() == 4);
}

TEST_CASE("Monotonic stack next greater and smaller") {
    auto greater = next_greater_element({4, 5, 2, 10, 8});
    REQUIRE(greater.output == std::vector<int>{5, 10, 10, -1, -1});
    auto smaller = next_smaller_element({4, 5, 2, 10, 8});
    REQUIRE(smaller.output == std::vector<int>{2, 2, -1, 8, -1});
}

TEST_CASE("Sliding window, two pointers and Kadane") {
    auto fixed = max_sum_fixed_window({2, 1, 5, 1, 3, 2}, 3);
    REQUIRE(fixed.value == 9);
    REQUIRE(fixed.start == 2);

    auto variable = min_subarray_len_at_least({2, 3, 1, 2, 4, 3}, 7);
    REQUIRE(variable.value == 2);
    REQUIRE(variable.start == 4);

    auto [left, right] = two_pointer_pair_sum({1, 2, 4, 7, 11, 15}, 15);
    REQUIRE(left == 2);
    REQUIRE(right == 4);

    auto kadane = max_subarray_kadane({-2, 1, -3, 4, -1, 2, 1, -5, 4});
    REQUIRE(kadane.value == 6);
    REQUIRE(kadane.start == 3);
    REQUIRE(kadane.end == 7);
}

TEST_CASE("Binary tree traversals and views") {
    BinaryTree<int> tree;
    tree.build_level_order({1, 2, 3, 4, 5, std::nullopt, 6});
    REQUIRE(tree.preorder() == std::vector<int>{1, 2, 4, 5, 3, 6});
    REQUIRE(tree.inorder() == std::vector<int>{4, 2, 5, 1, 3, 6});
    REQUIRE(tree.postorder() == std::vector<int>{4, 5, 2, 6, 3, 1});
    REQUIRE(tree.level_order() == std::vector<int>{1, 2, 3, 4, 5, 6});
    REQUIRE(tree.height() == 3);
    REQUIRE(tree.right_view() == std::vector<int>{1, 3, 6});
    REQUIRE(tree.top_view() == std::vector<int>{4, 2, 1, 3, 6});
}

TEST_CASE("Binary search tree insert/search/delete/validate") {
    BinarySearchTree<int> bst;
    for (int v : {50, 30, 70, 20, 40, 60, 80}) REQUIRE(bst.insert(v));
    REQUIRE_FALSE(bst.insert(50));
    REQUIRE(bst.contains(40));
    REQUIRE_FALSE(bst.contains(45));
    REQUIRE(bst.is_valid());
    REQUIRE(bst.inorder() == std::vector<int>{20, 30, 40, 50, 60, 70, 80});
    REQUIRE(*bst.min_value() == 20);
    REQUIRE(*bst.max_value() == 80);
    REQUIRE(bst.remove(50));  // two children
    REQUIRE_FALSE(bst.contains(50));
    REQUIRE(bst.is_valid());
    REQUIRE(bst.inorder() == std::vector<int>{20, 30, 40, 60, 70, 80});
    REQUIRE_FALSE(bst.remove(999));
}

TEST_CASE("AVL rotations keep the tree balanced") {
    AVLTree<int> avl;
    for (int v : {30, 20, 10}) avl.insert(v);  // LL
    REQUIRE(avl.height() == 2);
    REQUIRE(avl.is_balanced());
    REQUIRE(avl.inorder() == std::vector<int>{10, 20, 30});
    REQUIRE(avl.rotations().size() == 1);

    for (int v : {40, 50, 25}) avl.insert(v);  // RR + LR
    REQUIRE(avl.is_balanced());
    REQUIRE(avl.size() == 6);

    REQUIRE(avl.remove(20));
    REQUIRE(avl.is_balanced());
    REQUIRE(avl.contains(30));
    REQUIRE_FALSE(avl.contains(20));

    AVLTree<int> large;
    for (int v = 0; v < 100; ++v) large.insert(v);
    REQUIRE(large.is_balanced());
    REQUIRE(large.height() <= 8);
    for (int v = 0; v < 50; ++v) large.remove(v);
    REQUIRE(large.is_balanced());
}

TEST_CASE("Red-black tree invariants after insert and delete") {
    RedBlackTree<int> tree;
    for (int v : {10, 20, 30, 15, 25, 5, 1, 35, 40}) {
        REQUIRE(tree.insert(v));
        REQUIRE(tree.is_valid());
    }
    REQUIRE_FALSE(tree.insert(20));
    REQUIRE(tree.size() == 9);
    REQUIRE(tree.inorder() == std::vector<int>{1, 5, 10, 15, 20, 25, 30, 35, 40});
    REQUIRE(tree.remove(20));
    REQUIRE(tree.is_valid());
    REQUIRE_FALSE(tree.contains(20));
    for (int v : {10, 30, 5}) {
        REQUIRE(tree.remove(v));
        REQUIRE(tree.is_valid());
    }
    REQUIRE_FALSE(tree.remove(999));
}

TEST_CASE("Binary heap operations and heapsort") {
    MaxHeap<int> heap;
    for (int v : {3, 1, 6, 5, 2, 4}) heap.insert(v);
    REQUIRE(heap.is_valid_heap());
    REQUIRE(*heap.top() == 6);
    REQUIRE(*heap.extract_root() == 6);
    REQUIRE(heap.is_valid_heap());
    auto sorted = heap.heap_sort();
    REQUIRE(std::is_sorted(sorted.rbegin(), sorted.rend()));  // MaxHeap -> descending

    MinHeap<int> min_heap;
    min_heap.build({9, 4, 7, 1, 2});
    REQUIRE(min_heap.is_valid_heap());
    REQUIRE(*min_heap.top() == 1);

    MaxHeap<int> empty;
    REQUIRE_FALSE(empty.extract_root().has_value());
    REQUIRE(empty.empty());
}

TEST_CASE("Priority queue orders by priority with FIFO tie-break") {
    struct Request {
        int id;
        int priority;
    };
    PriorityQueue<Request, std::function<bool(const Request&, const Request&)>> queue(
        [](const Request& a, const Request& b) { return a.priority > b.priority; });
    queue.push({1, 10});
    queue.push({2, 100});
    queue.push({3, 100});
    queue.push({4, 30});
    REQUIRE(queue.pop()->id == 2);
    REQUIRE(queue.pop()->id == 3);
    REQUIRE(queue.pop()->id == 4);
    REQUIRE(queue.pop()->id == 1);
    REQUIRE(queue.empty());
}
