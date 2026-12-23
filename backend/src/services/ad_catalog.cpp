#include "stms/services/ad_catalog.hpp"

#include <mutex>

namespace stms::services {

namespace {

const char* kCatalogJson = R"JSON(
[
  {
    "module_number": 1,
    "title": "Hashing, Sliding Window & Two-Pointer Techniques",
    "summary": "Constant-time lookups with hand-written hash tables, plus linear-time window and two-pointer scans over traffic count series.",
    "topics": [
      {
        "slug": "hash-table",
        "title": "Hash Tables: Chaining & Open Addressing",
        "concept": "A hash table maps a key to a bucket index with a hash function. Collisions are resolved either by chaining (each bucket owns a linked list of entries) or by open addressing (the entry probes forward to the next free slot, and deletions leave tombstones). The table grows when its load factor crosses a threshold.",
        "invariant": "Chaining: every entry lives in exactly one bucket chain and size equals the number of live nodes. Open addressing: every slot is FREE, OCCUPIED or a TOMBSTONE, and lookups stop only at a FREE slot.",
        "traffic_use": "The simulation engine uses the chaining table for vehicle, intersection and road identity lookups so that finding a vehicle is O(1) average instead of scanning every vehicle.",
        "complexity": {"time": "O(1) average per operation, O(n) worst case", "space": "O(n + m) for n entries in m buckets / slots"},
        "edge_cases": ["Empty input is rejected by validation", "Duplicate keys overwrite the stored value", "Deleting a key leaves a tombstone under open addressing", "Inserting past the load-factor threshold rehashes the table"],
        "operations": [
          {
            "algorithm": "CHAINING_DEMO",
            "label": "Separate chaining",
            "description": "Inserts every value into a chaining hash table, records collisions and resizes, deletes optional keys, then looks them up.",
            "input_schema": {"fields": [
              {"name": "values", "type": "int[]", "required": true, "min_items": 1, "max_items": 64, "description": "Keys to insert (duplicates overwrite)."},
              {"name": "capacity", "type": "int", "required": false, "default": 8, "min": 2, "max": 64, "description": "Initial bucket count."},
              {"name": "deletes", "type": "int[]", "required": false, "default": [], "description": "Keys to delete after all insertions."}
            ]},
            "sample_input": {"values": [18, 29, 37, 41, 53, 66, 79, 95], "capacity": 8, "deletes": [37]},
            "complexity": {"time": "O(1) average per insert/find/remove; O(n) rehash", "space": "O(n + m)", "explanation": "Each key hashes to a bucket and collisions are chained. The table doubles when (size + 1) / capacity exceeds 0.75, keeping average chains short."},
            "source_id": "include/stms/ads/hash_table.hpp",
            "symbol": "class ChainingHashTable"
          },
          {
            "algorithm": "OPEN_ADDRESSING_DEMO",
            "label": "Open addressing with linear probing",
            "description": "Inserts values into a fixed-table open-addressing table, marking tombstones on delete and probing forward in the slot grid.",
            "input_schema": {"fields": [
              {"name": "values", "type": "int[]", "required": true, "min_items": 1, "max_items": 48, "description": "Keys to insert (duplicates overwrite)."},
              {"name": "capacity", "type": "int", "required": false, "default": 8, "min": 2, "max": 64, "description": "Initial slot count."},
              {"name": "deletes", "type": "int[]", "required": false, "default": [], "description": "Keys to delete, leaving tombstones."},
              {"name": "lookups", "type": "int[]", "required": false, "default": [], "description": "Keys to look up after the deletes."}
            ]},
            "sample_input": {"values": [18, 29, 37, 41, 53], "capacity": 8, "deletes": [29], "lookups": [37, 29, 53]},
            "complexity": {"time": "O(1) average per operation; O(n) worst case", "space": "O(m) slots", "explanation": "Linear probing inspects successive slots until a FREE slot is reached; tombstones keep probe chains intact after deletion. The table doubles when occupied + tombstone entries exceed 70%."},
            "source_id": "include/stms/ads/hash_table.hpp",
            "symbol": "class OpenAddressingHashTable"
          }
        ]
      },
      {
        "slug": "sliding-window",
        "title": "Sliding Window, Two Pointers & Kadane",
        "concept": "A window is a contiguous slice of an array. A fixed-size window slides one step at a time, adding the entering value and removing the leaving one. A variable-size window grows its right edge and shrinks its left edge until a constraint holds. Two pointers walk a sorted array from both ends. Kadane's algorithm keeps a running best subarray sum.",
        "invariant": "Fixed window: the running sum always equals the sum of the current k elements. Variable window: after shrinking, no shorter valid window ends at the current right edge. Two pointers: one pointer only moves inward, so every pair is considered at most once.",
        "traffic_use": "Rolling windows summarise queue counts and flow rates without keeping every historical value. Kadane's algorithm finds the longest congestion streak over a series of per-second deltas.",
        "complexity": {"time": "O(n)", "space": "O(1) extra beyond the input"},
        "edge_cases": ["Window size larger than the array", "Target larger than the total sum", "All-negative delta series", "Duplicate values in the sorted array", "Sum with no matching pair"],
        "operations": [
          {
            "algorithm": "MAX_SUM_FIXED_WINDOW",
            "label": "Maximum sum fixed window",
            "description": "Finds the contiguous window of exactly k values with the largest sum.",
            "input_schema": {"fields": [
              {"name": "values", "type": "int[]", "required": true, "min_items": 1, "max_items": 512, "description": "Count series (for example vehicles per minute)."},
              {"name": "k", "type": "int", "required": true, "min": 1, "max": 512, "description": "Window size; must not exceed the number of values."}
            ]},
            "sample_input": {"values": [12, 7, 3, 10, 9, 15, 8, 11], "k": 3},
            "complexity": {"time": "O(n)", "space": "O(1)", "explanation": "The first k values seed the sum; each of the remaining slides adds one value and subtracts one value."},
            "source_id": "include/stms/ads/window.hpp",
            "symbol": "inline WindowResult max_sum_fixed_window"
          },
          {
            "algorithm": "MIN_SUBARRAY_LEN",
            "label": "Smallest window with sum >= target",
            "description": "Returns the length and bounds of the shortest contiguous window whose sum is at least the target.",
            "input_schema": {"fields": [
              {"name": "values", "type": "int[]", "required": true, "min_items": 1, "max_items": 512, "min_value": 0, "max_value": 100000, "description": "Non-negative count series."},
              {"name": "target", "type": "int", "required": true, "min": 1, "max": 1000000000, "description": "Required minimum sum."}
            ]},
            "sample_input": {"values": [4, 2, 2, 7, 8, 1, 2, 8, 10], "target": 15},
            "complexity": {"time": "O(n)", "space": "O(1)", "explanation": "The right edge advances once and the left edge advances at most once per element, so each element enters and leaves the window once."},
            "source_id": "include/stms/ads/window.hpp",
            "symbol": "inline WindowResult min_subarray_len_at_least"
          },
          {
            "algorithm": "PAIR_SUM",
            "label": "Two-pointer pair sum",
            "description": "Scans a sorted array with one pointer at each end and returns the indices of a pair that adds to the target (or -1, -1).",
            "input_schema": {"fields": [
              {"name": "values", "type": "int[]", "required": true, "min_items": 1, "max_items": 512, "description": "Values sorted in ascending order."},
              {"name": "target", "type": "int", "required": true, "min": -1000000000, "max": 1000000000, "description": "Desired pair sum."}
            ]},
            "sample_input": {"values": [2, 5, 8, 12, 16, 23, 38, 56], "target": 28},
            "complexity": {"time": "O(n)", "space": "O(1)", "explanation": "If the sum is too small the left pointer moves up; if it is too large the right pointer moves down. Each step discards one impossible pairing."},
            "source_id": "include/stms/ads/window.hpp",
            "symbol": "inline std::pair<int, int> two_pointer_pair_sum"
          },
          {
            "algorithm": "MAX_SUBARRAY_KADANE",
            "label": "Kadane maximum subarray",
            "description": "Finds the contiguous subarray with the largest total, used to measure the strongest congestion streak in a delta series.",
            "input_schema": {"fields": [
              {"name": "values", "type": "int[]", "required": true, "min_items": 1, "max_items": 512, "description": "Deltas or signed counts."}
            ]},
            "sample_input": {"values": [3, -1, 4, -1, 5, -9, 2, 6, -3, 4]},
            "complexity": {"time": "O(n)", "space": "O(1)", "explanation": "At each index the algorithm either extends the current subarray or restarts at the current value when the running sum is negative."},
            "source_id": "include/stms/ads/window.hpp",
            "symbol": "inline WindowResult max_subarray_kadane"
          }
        ]
      }
    ]
  },
  {
    "module_number": 2,
    "title": "Linked List Basics",
    "summary": "Hand-written singly, doubly and circular linked lists built from raw nodes, with insertion, deletion, search and traversal traces.",
    "topics": [
      {
        "slug": "linked-list",
        "title": "Singly, Doubly & Circular Linked Lists",
        "concept": "A linked list stores each value in a separately allocated node that points to its successor. A doubly linked list also stores a prev pointer so deletion and reverse traversal are O(1) from a node. A circular list links the tail back to the head so a walk returns to where it started.",
        "invariant": "next/prev links always agree (doubly), the tail's next is null (linear) or the head (circular), head and tail are null exactly when the list is empty, and nodes are owned by exactly one pool so splicing never double-frees.",
        "traffic_use": "The traffic engine uses the FIFO linked queue for lane queues and the pointer list to store event histories. The syllabus insert/delete/traverse operations are demonstrated here in the ADS Lab.",
        "complexity": {"time": "O(1) insert at head/tail, O(n) insert/delete by index or value, O(n) traversal", "space": "O(n) nodes"},
        "edge_cases": ["Deleting from an empty list returns false", "Inserting at an index larger than the size appends at the tail", "Removing a value that does not exist leaves the list unchanged", "A circular traversal must stop when it returns to the head"],
        "operations": [
          {
            "algorithm": "SINGLY_LINKED_LIST",
            "label": "Singly linked list operations",
            "description": "Starts from values and runs a list of insert, delete, search and traversal operations on the hand-written pointer list.",
            "input_schema": {"fields": [
              {"name": "values", "type": "int[]", "required": false, "default": [], "max_items": 24, "description": "Initial list values (appended in order)."},
              {"name": "operations", "type": "json", "required": true, "description": "Array of operations: INSERT_HEAD {value}, INSERT_TAIL {value}, INSERT_AT {index,value}, DELETE_AT {index}, DELETE_VALUE {value}, SEARCH {value}, TRAVERSE."}
            ]},
            "sample_input": {"values": [10, 20, 30], "operations": [{"op": "INSERT_HEAD", "value": 5}, {"op": "INSERT_AT", "index": 2, "value": 15}, {"op": "DELETE_VALUE", "value": 20}, {"op": "TRAVERSE"}]},
            "complexity": {"time": "O(1) head/tail insert, O(n) indexed insert/delete/search", "space": "O(n)", "explanation": "Only next links exist, so reaching index i walks i nodes from the head."},
            "source_id": "include/stms/ads/linked_list.hpp",
            "symbol": "class PointerList"
          },
          {
            "algorithm": "DOUBLY_LINKED_LIST",
            "label": "Doubly linked list operations",
            "description": "Same operations as the singly list plus TRAVERSE_REVERSE, which walks the prev pointers from tail to head.",
            "input_schema": {"fields": [
              {"name": "values", "type": "int[]", "required": false, "default": [], "max_items": 24, "description": "Initial list values."},
              {"name": "operations", "type": "json", "required": true, "description": "Array of operations: INSERT_HEAD, INSERT_TAIL, INSERT_AT, DELETE_AT, DELETE_VALUE, SEARCH, TRAVERSE, TRAVERSE_REVERSE."}
            ]},
            "sample_input": {"values": [10, 20, 30], "operations": [{"op": "INSERT_TAIL", "value": 40}, {"op": "DELETE_AT", "index": 1}, {"op": "INSERT_AT", "index": 1, "value": 15}, {"op": "TRAVERSE"}, {"op": "TRAVERSE_REVERSE"}]},
            "complexity": {"time": "O(1) head/tail insert, O(n) indexed operations and traversal", "space": "O(n)", "explanation": "Each node stores both next and prev, so a traversal can move in either direction and splicing updates both neighbours."},
            "source_id": "include/stms/ads/linked_list.hpp",
            "symbol": "class PointerList"
          },
          {
            "algorithm": "CIRCULAR_LINKED_LIST",
            "label": "Circular linked list operations",
            "description": "A ring with only a tail pointer (tail->next is the head). Inserts, deletes and traversal wrap around until the walk returns to the head.",
            "input_schema": {"fields": [
              {"name": "values", "type": "int[]", "required": false, "default": [], "max_items": 24, "description": "Initial ring values."},
              {"name": "operations", "type": "json", "required": true, "description": "Array of operations: INSERT_HEAD, INSERT_TAIL, INSERT_AT, DELETE_AT, DELETE_VALUE, SEARCH, TRAVERSE."}
            ]},
            "sample_input": {"values": [10, 20, 30], "operations": [{"op": "INSERT_TAIL", "value": 40}, {"op": "DELETE_AT", "index": 1}, {"op": "INSERT_HEAD", "value": 5}, {"op": "TRAVERSE"}]},
            "complexity": {"time": "O(1) head/tail insert, O(n) indexed operations and traversal", "space": "O(n)", "explanation": "Keeping only the tail pointer makes both head and tail reachable in O(1); every walk must stop when it returns to the head."},
            "source_id": "include/stms/ads/linked_list_algorithms.hpp",
            "symbol": "class CircularList"
          }
        ]
      }
    ]
  },
  {
    "module_number": 3,
    "title": "Linked List Algorithms",
    "summary": "Pointer-splicing algorithms on linked lists: reversal, Floyd cycle detection, merging, digit-wise addition, sorted intersection and multilevel flattening.",
    "topics": [
      {
        "slug": "linked-list-algorithms",
        "title": "Linked List Algorithms",
        "concept": "Because linked lists cannot be indexed in O(1), these algorithms rearrange next pointers rather than copying values. Floyd's tortoise-and-hare detects cycles with constant extra space. Splicing merges and flattening reuses existing nodes.",
        "invariant": "Reversal: prev pointers are mirrored with next. Floyd: the fast pointer moves two nodes for every one move of the slow pointer, so inside a cycle they must meet. Merge: the merged list is sorted and contains every input node exactly once.",
        "traffic_use": "Merging two time-ordered event feeds is a genuine traffic use: the simulation produces ordered event streams, and a sorted merge combines them without re-sorting.",
        "complexity": {"time": "O(n) or O(n + m) depending on the algorithm", "space": "O(1) extra for reversal, Floyd and merging"},
        "edge_cases": ["Single-node list reversal", "A cycle that starts at the head or in the middle", "An acyclic list (cycle_to = -1)", "Different-length numbers in add two numbers", "No common values when intersecting"],
        "operations": [
          {
            "algorithm": "REVERSE_LIST",
            "label": "Reverse a list",
            "description": "Rewires each next pointer in one pass and returns the reversed value order.",
            "input_schema": {"fields": [
              {"name": "values", "type": "int[]", "required": true, "min_items": 1, "max_items": 32, "description": "Values in list order."}
            ]},
            "sample_input": {"values": [10, 20, 30, 40, 50]},
            "complexity": {"time": "O(n)", "space": "O(1)", "explanation": "Three pointers (previous, current, next) walk forward once, flipping each next link."},
            "source_id": "include/stms/ads/linked_list.hpp",
            "symbol": "void reverse(std::vector<std::string>* trace = nullptr)"
          },
          {
            "algorithm": "FLOYD_CYCLE",
            "label": "Floyd cycle detection & length",
            "description": "Optionally links the tail back to cycle_to, then runs tortoise and hare to find the cycle entry and count its length.",
            "input_schema": {"fields": [
              {"name": "values", "type": "int[]", "required": true, "min_items": 1, "max_items": 24, "description": "Values in list order."},
              {"name": "cycle_to", "type": "int", "required": false, "default": -1, "min": -1, "max": 23, "description": "Index the tail links back to, or -1 for an acyclic list."}
            ]},
            "sample_input": {"values": [10, 20, 30, 40, 50, 60], "cycle_to": 2},
            "complexity": {"time": "O(n)", "space": "O(1)", "explanation": "Slow moves one step and fast moves two. Once they meet, restarting slow at the head and moving both one step at a time meets at the cycle entry; a final lap counts the cycle length."},
            "source_id": "include/stms/ads/linked_list.hpp",
            "symbol": "detect_cycle(PointerList<T>& list)"
          },
          {
            "algorithm": "MERGE_SORTED_LISTS",
            "label": "Merge two sorted lists",
            "description": "Splices the nodes of two ascending lists into one ascending list by repeatedly taking the smaller head.",
            "input_schema": {"fields": [
              {"name": "left", "type": "int[]", "required": true, "min_items": 0, "max_items": 32, "description": "First sorted list."},
              {"name": "right", "type": "int[]", "required": true, "min_items": 0, "max_items": 32, "description": "Second sorted list."}
            ]},
            "sample_input": {"left": [2, 6, 10, 14], "right": [1, 4, 8, 12, 16]},
            "complexity": {"time": "O(n + m)", "space": "O(1) extra", "explanation": "Each step removes the smaller head from one of the two lists and appends that same node to the merged list."},
            "source_id": "include/stms/ads/linked_list.hpp",
            "symbol": "PointerList<T> merge_sorted_lists(PointerList<T>& left, PointerList<T>& right)"
          },
          {
            "algorithm": "ADD_TWO_NUMBERS",
            "label": "Add two numbers stored as lists",
            "description": "Adds two non-negative integers whose decimal digits are stored least-significant first and returns the digit list of the sum.",
            "input_schema": {"fields": [
              {"name": "a", "type": "int[]", "required": true, "min_items": 1, "max_items": 32, "min_value": 0, "max_value": 9, "description": "Digits of the first number, least-significant first."},
              {"name": "b", "type": "int[]", "required": true, "min_items": 1, "max_items": 32, "min_value": 0, "max_value": 9, "description": "Digits of the second number, least-significant first."}
            ]},
            "sample_input": {"a": [2, 4, 3], "b": [5, 6, 4]},
            "complexity": {"time": "O(max(m, n))", "space": "O(max(m, n))", "explanation": "Walk both lists in parallel, add the digits plus the carry, emit sum mod 10 and carry sum / 10."},
            "source_id": "include/stms/ads/linked_list_algorithms.hpp",
            "symbol": "PointerList<T> add_two_numbers"
          },
          {
            "algorithm": "INTERSECT_SORTED_LISTS",
            "label": "Intersection of sorted lists",
            "description": "Returns the values that appear in both ascending lists, without modifying the inputs.",
            "input_schema": {"fields": [
              {"name": "left", "type": "int[]", "required": true, "min_items": 0, "max_items": 32, "description": "First sorted list."},
              {"name": "right", "type": "int[]", "required": true, "min_items": 0, "max_items": 32, "description": "Second sorted list."}
            ]},
            "sample_input": {"left": [1, 2, 4, 6, 9], "right": [2, 3, 4, 8, 9]},
            "complexity": {"time": "O(n + m)", "space": "O(k) for k shared values", "explanation": "Both pointers advance together only on a match; otherwise the pointer at the smaller value advances."},
            "source_id": "include/stms/ads/linked_list_algorithms.hpp",
            "symbol": "PointerList<T> intersect_sorted_lists"
          },
          {
            "algorithm": "FLATTEN_MULTILEVEL",
            "label": "Flatten a multilevel list",
            "description": "Splices each node's child chain directly after the node, then continues into the child, producing a single-level order.",
            "input_schema": {"fields": [
              {"name": "nodes", "type": "json", "required": true, "description": "Array of {value, child} where child is another such array (max depth 8, max 64 nodes)."}
            ]},
            "sample_input": {"nodes": [{"value": 1, "child": [{"value": 2}, {"value": 3, "child": [{"value": 5}]}]}, {"value": 4}]},
            "complexity": {"time": "O(n)", "space": "O(n) nodes, O(1) extra link rewiring", "explanation": "Every node is visited once while child chains are spliced into the main next chain."},
            "source_id": "include/stms/ads/linked_list_algorithms.hpp",
            "symbol": "std::vector<int> flatten(std::vector<std::string>* steps = nullptr)"
          }
        ]
      }
    ]
  },
  {
    "module_number": 4,
    "title": "Stacks",
    "summary": "LIFO linked stacks, O(1) minimum queries, balanced-symbol checking, infix-to-postfix conversion and postfix evaluation.",
    "topics": [
      {
        "slug": "stacks",
        "title": "Stacks, Min Stack & Expression Evaluation",
        "concept": "A stack is a LIFO container: push and pop act only on the top. A Min Stack stores the running minimum alongside every value so the minimum is always available at the top of a parallel stack. Stacks also drive bracket matching and expression conversion/evaluation.",
        "invariant": "The stack top is the most recently pushed value that has not been popped. MinStack: the top of the minimum stack always equals the minimum of all values currently in the value stack. Postfix evaluation leaves exactly one value on the stack for a well-formed expression.",
        "traffic_use": "The engine can record signal decisions on a stack so the most recent decision can be undone or inspected. Expression tools are classic syllabus exercises labelled as educational in the lab.",
        "complexity": {"time": "O(1) per stack operation; O(n) per expression pass", "space": "O(n)"},
        "edge_cases": ["Popping or peeking an empty stack", "Min stack with negative values", "Unmatched opening or closing bracket", "Unbalanced infix parentheses", "Division by zero in postfix evaluation", "Operator with too few operands"],
        "operations": [
          {
            "algorithm": "LINKED_STACK_OPS",
            "label": "Linked stack operations",
            "description": "Runs push, pop and peek operations on the linked stack and shows the stack contents after each step.",
            "input_schema": {"fields": [
              {"name": "operations", "type": "json", "required": true, "description": "Array (1-64) of {op: PUSH|POP|PEEK, value?}; value is required for PUSH."}
            ]},
            "sample_input": {"operations": [{"op": "PUSH", "value": 9}, {"op": "PUSH", "value": 3}, {"op": "PUSH", "value": 7}, {"op": "PEEK"}, {"op": "POP"}, {"op": "POP"}, {"op": "POP"}, {"op": "POP"}]},
            "complexity": {"time": "O(1) per operation", "space": "O(n)", "explanation": "Each push allocates a node pointing at the previous top; pop unlinks and frees the top node."},
            "source_id": "include/stms/ads/stack.hpp",
            "symbol": "class LinkedStack"
          },
          {
            "algorithm": "MIN_STACK_OPS",
            "label": "Min stack operations",
            "description": "Runs push, pop and MIN operations on a stack that retrieves the minimum in O(1).",
            "input_schema": {"fields": [
              {"name": "operations", "type": "json", "required": true, "description": "Array (1-64) of {op: PUSH|POP|PEEK|MIN, value?}; value is required for PUSH."}
            ]},
            "sample_input": {"operations": [{"op": "PUSH", "value": 5}, {"op": "PUSH", "value": 2}, {"op": "PUSH", "value": 8}, {"op": "MIN"}, {"op": "POP"}, {"op": "MIN"}, {"op": "POP"}, {"op": "MIN"}]},
            "complexity": {"time": "O(1) per operation including MIN", "space": "O(n)", "explanation": "Every push also pushes min(newValue, currentMin) onto a parallel stack; every pop removes one entry from both stacks."},
            "source_id": "include/stms/ads/stack.hpp",
            "symbol": "class MinStack"
          },
          {
            "algorithm": "BALANCED_SYMBOLS",
            "label": "Balanced brackets checker",
            "description": "Scans an expression and reports whether (), [] and {} are correctly nested and matched.",
            "input_schema": {"fields": [
              {"name": "expression", "type": "string", "required": true, "max_length": 256, "description": "Any text; only bracket characters affect the result."}
            ]},
            "sample_input": {"expression": "{[()()]} + (12 * [3])"},
            "complexity": {"time": "O(n)", "space": "O(n)", "explanation": "Opening brackets are pushed; a closing bracket must match the current top, which is then popped. Any leftover or mismatched bracket makes the text unbalanced."},
            "source_id": "include/stms/ads/stack.hpp",
            "symbol": "inline ExpressionResult check_balanced"
          },
          {
            "algorithm": "INFIX_TO_POSTFIX",
            "label": "Infix to postfix",
            "description": "Converts an infix expression with + - * / ^ and parentheses into postfix notation using an operator stack.",
            "input_schema": {"fields": [
              {"name": "expression", "type": "string", "required": true, "max_length": 128, "description": "Infix expression, for example a + b * (c - d) ^ e / f."}
            ]},
            "sample_input": {"expression": "a + b * (c - d) ^ e / f"},
            "complexity": {"time": "O(n)", "space": "O(n)", "explanation": "Operands are emitted immediately; operators wait on the stack while a higher-or-equal precedence operator (left-associative) stays on top."},
            "source_id": "include/stms/ads/stack.hpp",
            "symbol": "inline ExpressionResult infix_to_postfix"
          },
          {
            "algorithm": "EVALUATE_POSTFIX",
            "label": "Evaluate postfix expression",
            "description": "Evaluates a postfix expression of non-negative numbers and + - * / ^ operators, returning the numeric result.",
            "input_schema": {"fields": [
              {"name": "expression", "type": "string", "required": true, "max_length": 128, "description": "Postfix tokens separated by spaces, for example 3 4 + 2 *."}
            ]},
            "sample_input": {"expression": "3 4 + 2 * 7 /"},
            "complexity": {"time": "O(n)", "space": "O(n)", "explanation": "Numbers are pushed; an operator pops the top two numbers, computes the result and pushes it back. A valid expression ends with exactly one value on the stack."},
            "source_id": "include/stms/ads/stack.hpp",
            "symbol": "inline ExpressionResult evaluate_postfix"
          }
        ]
      }
    ]
  },
  {
    "module_number": 5,
    "title": "Monotonic Stack & Queues",
    "summary": "Monotonic stacks for next greater/smaller elements, the linked FIFO queue used for approach queues, and the stack/queue cross-implementations.",
    "topics": [
      {
        "slug": "monotonic-queue",
        "title": "Monotonic Stack & Queues",
        "concept": "A monotonic stack keeps its values in sorted order so that each new value resolves every waiting element it dominates. A queue is FIFO: enqueue at the back, dequeue at the front. Two queues can simulate a stack, and two stacks can simulate a queue with amortised O(1) operations.",
        "invariant": "Next greater: indices on the stack have strictly decreasing values from bottom to top, and every unresolved index waits for a larger value. LinkedQueue: head is the front, tail is the back, and both are null exactly when the queue is empty. QueueUsingStacks: outbox is always empty or has its top as the queue front.",
        "traffic_use": "The engine keeps one custom linked queue per approach; monotonic stack analysis of a queue-length series finds the next time each approach becomes busier than it is now.",
        "complexity": {"time": "O(n) for next element scans; O(1) amortised for queue operations", "space": "O(n)"},
        "edge_cases": ["Strictly decreasing values (no greater element)", "Duplicate values", "Dequeue or front on an empty queue", "Popping an empty stack simulation", "Queue refill when the outbox is empty"],
        "operations": [
          {
            "algorithm": "NEXT_GREATER_ELEMENT",
            "label": "Next greater element",
            "description": "For each value, finds the first later value that is strictly greater, or -1 when none exists.",
            "input_schema": {"fields": [
              {"name": "values", "type": "int[]", "required": true, "min_items": 1, "max_items": 64, "description": "Count series."}
            ]},
            "sample_input": {"values": [4, 5, 2, 10, 8]},
            "complexity": {"time": "O(n)", "space": "O(n)", "explanation": "Each index is pushed once and popped at most once; when a larger value arrives it resolves every smaller index on top of the stack."},
            "source_id": "include/stms/ads/window.hpp",
            "symbol": "inline MonotonicResult next_greater_element"
          },
          {
            "algorithm": "NEXT_SMALLER_ELEMENT",
            "label": "Next smaller element",
            "description": "For each value, finds the first later value that is strictly smaller, or -1 when none exists.",
            "input_schema": {"fields": [
              {"name": "values", "type": "int[]", "required": true, "min_items": 1, "max_items": 64, "description": "Count series."}
            ]},
            "sample_input": {"values": [4, 5, 2, 10, 8]},
            "complexity": {"time": "O(n)", "space": "O(n)", "explanation": "The stack keeps indices with increasing values; a new smaller value pops and resolves every larger index above it."},
            "source_id": "include/stms/ads/window.hpp",
            "symbol": "inline MonotonicResult next_smaller_element"
          },
          {
            "algorithm": "LINKED_QUEUE_OPS",
            "label": "Linked queue operations",
            "description": "Runs ENQUEUE, DEQUEUE, FRONT, BACK and TRAVERSE operations on the custom linked FIFO queue.",
            "input_schema": {"fields": [
              {"name": "operations", "type": "json", "required": true, "description": "Array (1-64) of {op: ENQUEUE|DEQUEUE|FRONT|BACK|TRAVERSE, value?}; value is required for ENQUEUE."}
            ]},
            "sample_input": {"operations": [{"op": "ENQUEUE", "value": 4}, {"op": "ENQUEUE", "value": 7}, {"op": "FRONT"}, {"op": "DEQUEUE"}, {"op": "ENQUEUE", "value": 2}, {"op": "BACK"}, {"op": "TRAVERSE"}]},
            "complexity": {"time": "O(1) per enqueue/dequeue/front/back, O(n) traverse", "space": "O(n)", "explanation": "Head and tail pointers are both maintained, so adding at the back and removing from the front need no walking."},
            "source_id": "include/stms/ads/queue.hpp",
            "symbol": "class LinkedQueue"
          },
          {
            "algorithm": "STACK_USING_QUEUES",
            "label": "Stack using two queues",
            "description": "Simulates a LIFO stack with two FIFO queues by moving all elements so the newest value sits at the front.",
            "input_schema": {"fields": [
              {"name": "operations", "type": "json", "required": true, "description": "Array (1-32) of {op: PUSH|POP|TOP, value?}; value is required for PUSH."}
            ]},
            "sample_input": {"operations": [{"op": "PUSH", "value": 3}, {"op": "PUSH", "value": 5}, {"op": "TOP"}, {"op": "POP"}, {"op": "PUSH", "value": 7}, {"op": "TOP"}]},
            "complexity": {"time": "O(n) push, O(1) pop and top", "space": "O(n)", "explanation": "A push enqueues the new value and then moves every older value behind it by rotating elements between the two queues."},
            "source_id": "include/stms/ads/queue.hpp",
            "symbol": "class StackUsingQueues"
          },
          {
            "algorithm": "QUEUE_USING_STACKS",
            "label": "Queue using two stacks",
            "description": "Simulates a FIFO queue with an inbox stack and an outbox stack; the outbox is refilled by reversing the inbox.",
            "input_schema": {"fields": [
              {"name": "operations", "type": "json", "required": true, "description": "Array (1-32) of {op: ENQUEUE|DEQUEUE|FRONT, value?}; value is required for ENQUEUE."}
            ]},
            "sample_input": {"operations": [{"op": "ENQUEUE", "value": 3}, {"op": "ENQUEUE", "value": 5}, {"op": "FRONT"}, {"op": "DEQUEUE"}, {"op": "ENQUEUE", "value": 7}, {"op": "FRONT"}]},
            "complexity": {"time": "O(1) amortised per operation", "space": "O(n)", "explanation": "Each value is pushed onto the inbox once and moved to the outbox at most once, so the total cost over n operations is O(n)."},
            "source_id": "include/stms/ads/queue.hpp",
            "symbol": "class QueueUsingStacks"
          }
        ]
      }
    ]
  },
  {
    "module_number": 6,
    "title": "Binary Trees",
    "summary": "Level-order construction of a binary tree with preorder, inorder, postorder and level-order traversals plus top and right views.",
    "topics": [
      {
        "slug": "binary-tree",
        "title": "Binary Tree Construction & Traversals",
        "concept": "A binary tree is a hierarchy where every node has at most a left and a right child. Level-order input fills nodes top to bottom, left to right; null marks an absent node. Traversals visit every node in a different order, and views project the tree from the top or the right side.",
        "invariant": "Each node has at most two children and exactly one parent except the root. The level-order build uses a FIFO queue of parents so children always attach in breadth-first order.",
        "traffic_use": "An optional zone / corridor hierarchy can be modelled as a tree for teaching. It is not used for vehicle routing, which stays on the road graph.",
        "complexity": {"time": "O(n) per traversal, O(n) build", "space": "O(n)"},
        "edge_cases": ["Single-node tree", "Null markers at the end of the array", "Skewed tree (height equals node count)", "A null node never receives children"],
        "operations": [
          {
            "algorithm": "BUILD_AND_TRAVERSE",
            "label": "Build tree and run all traversals",
            "description": "Builds a binary tree from level-order values with null markers and returns all four traversals, height, top view, right view and a structured tree for the visualiser.",
            "input_schema": {"fields": [
              {"name": "values", "type": "json", "required": true, "description": "Level-order array of integers and nulls (1-63 entries), for example [1,2,3,4,5,null,6]."}
            ]},
            "sample_input": {"values": [1, 2, 3, 4, 5, null, 6, null, null, 7]},
            "complexity": {"time": "O(n) build and O(n) per traversal", "space": "O(n)", "explanation": "Every node is created once and visited once per traversal; the level-order build keeps a queue of nodes still waiting for children."},
            "source_id": "include/stms/ads/binary_tree.hpp",
            "symbol": "class BinaryTree"
          }
        ]
      }
    ]
  },
  {
    "module_number": 7,
    "title": "Binary Search Trees",
    "summary": "Ordered binary tree with insertion, search, deletion (including the two-children successor case), validation and top/right views.",
    "topics": [
      {
        "slug": "binary-search-tree",
        "title": "Binary Search Tree Operations",
        "concept": "In a binary search tree every value in a node's left subtree is smaller and every value in its right subtree is larger. Searching follows one root-to-leaf path, and an inorder traversal yields the values in sorted order. Deletion of a node with two children replaces it with its inorder successor.",
        "invariant": "For every node, all left descendants are strictly smaller and all right descendants are strictly larger. validate() proves this by propagating open (low, high) bounds down the tree.",
        "traffic_use": "A BST can index a simulation's ordered event identifiers or priority values as an optional in-memory experiment; the engine itself uses the hash table and heap for core lookups.",
        "complexity": {"time": "O(h) per operation where h is the height (O(log n) balanced, O(n) skewed)", "space": "O(n)"},
        "edge_cases": ["Deleting a leaf, a one-child node, and a two-child node", "Inserting a duplicate value (rejected)", "Searching for a missing value", "A skewed insertion order (increasing values)"],
        "operations": [
          {
            "algorithm": "BST_OPERATIONS",
            "label": "BST insert, search, delete",
            "description": "Builds a BST from initial values and applies insert/search/delete operations, tracing the comparison path taken at each step.",
            "input_schema": {"fields": [
              {"name": "initial_values", "type": "int[]", "required": false, "default": [], "max_items": 24, "description": "Values inserted first (duplicates ignored)."},
              {"name": "operations", "type": "json", "required": true, "description": "Array (1-32) of {op: INSERT|SEARCH|DELETE, value}."}
            ]},
            "sample_input": {"initial_values": [50, 30, 70, 20, 40, 60, 80], "operations": [{"op": "INSERT", "value": 35}, {"op": "SEARCH", "value": 60}, {"op": "SEARCH", "value": 65}, {"op": "DELETE", "value": 30}, {"op": "INSERT", "value": 90}]},
            "complexity": {"time": "O(h) per operation, O(n) for a full traversal or validation", "space": "O(n)", "explanation": "Each comparison discards one whole subtree, so the work is proportional to the tree height h."},
            "source_id": "include/stms/ads/binary_tree.hpp",
            "symbol": "class BinarySearchTree"
          }
        ]
      }
    ]
  },
  {
    "module_number": 8,
    "title": "Balanced & Self-Balancing Trees",
    "summary": "AVL trees with balance factors and rotations, CLRS-style Red-Black trees with recolouring, and a side-by-side comparison.",
    "topics": [
      {
        "slug": "balanced-trees",
        "title": "AVL & Red-Black Trees",
        "concept": "Unbalanced search trees degrade to linked lists. An AVL tree stores a height per node and restores |balance factor| <= 1 after every change using at most two rotations. A Red-Black tree colours nodes and enforces root-black, no-red-red and equal black-height properties, using recolouring and rotations.",
        "invariant": "AVL: every node's balance factor (left height minus right height) is -1, 0 or +1. Red-Black: the root is black, a red node has only black children, and every path from a node to its sentinel leaves contains the same number of black nodes.",
        "traffic_use": "Balanced trees are an optional in-memory ordered-index experiment for comparing worst-case lookup heights; the simulation engine does not require them for core operation.",
        "complexity": {"time": "O(log n) search/insert/delete for both trees", "space": "O(n)"},
        "edge_cases": ["Inserting sorted values (forces rotations)", "LL, RR, LR and RL AVL cases", "Deleting a node with two children", "Deleting a black leaf (triggers Red-Black fixup)", "Duplicate inserts are ignored"],
        "operations": [
          {
            "algorithm": "AVL_OPERATIONS",
            "label": "AVL insert, search, delete",
            "description": "Applies operations to an AVL tree, reporting every rotation performed, balance factors and the tree after each operation.",
            "input_schema": {"fields": [
              {"name": "initial_values", "type": "int[]", "required": false, "default": [], "max_items": 24, "description": "Values inserted first."},
              {"name": "operations", "type": "json", "required": true, "description": "Array (1-32) of {op: INSERT|SEARCH|DELETE, value}."}
            ]},
            "sample_input": {"initial_values": [], "operations": [{"op": "INSERT", "value": 10}, {"op": "INSERT", "value": 20}, {"op": "INSERT", "value": 30}, {"op": "INSERT", "value": 40}, {"op": "INSERT", "value": 50}, {"op": "INSERT", "value": 25}, {"op": "DELETE", "value": 40}, {"op": "SEARCH", "value": 25}]},
            "complexity": {"time": "O(log n) per operation", "space": "O(n)", "explanation": "After a recursive insert or delete, heights are refreshed on the way back up; the first node whose balance factor leaves [-1, 1] is fixed with one single or double rotation."},
            "source_id": "include/stms/ads/avl_tree.hpp",
            "symbol": "class AVLTree"
          },
          {
            "algorithm": "RED_BLACK_OPERATIONS",
            "label": "Red-Black insert, search, delete",
            "description": "Applies operations to a Red-Black tree, showing node colours, the sentinel-based render and the invariant check after each operation.",
            "input_schema": {"fields": [
              {"name": "initial_values", "type": "int[]", "required": false, "default": [], "max_items": 24, "description": "Values inserted first."},
              {"name": "operations", "type": "json", "required": true, "description": "Array (1-32) of {op: INSERT|SEARCH|DELETE, value}."}
            ]},
            "sample_input": {"initial_values": [], "operations": [{"op": "INSERT", "value": 10}, {"op": "INSERT", "value": 20}, {"op": "INSERT", "value": 30}, {"op": "INSERT", "value": 40}, {"op": "INSERT", "value": 50}, {"op": "INSERT", "value": 25}, {"op": "DELETE", "value": 40}, {"op": "SEARCH", "value": 25}]},
            "complexity": {"time": "O(log n) per operation", "space": "O(n)", "explanation": "A new node is coloured red. insert_fixup recolours an uncle or rotates while the parent is red; delete_fixup repairs a double-black deficit after removing a black node."},
            "source_id": "include/stms/ads/avl_tree.hpp",
            "symbol": "class RedBlackTree"
          },
          {
            "algorithm": "COMPARE_AVL_RB",
            "label": "Compare AVL and Red-Black",
            "description": "Inserts the same values into both trees and compares heights, inorder order, renderings and invariant checks.",
            "input_schema": {"fields": [
              {"name": "values", "type": "int[]", "required": true, "min_items": 1, "max_items": 32, "description": "Insertion order (duplicates are ignored by both trees)."}
            ]},
            "sample_input": {"values": [10, 20, 30, 40, 50, 25, 5, 60, 70, 15]},
            "complexity": {"time": "O(n log n) for all insertions", "space": "O(n)", "explanation": "Both trees guarantee logarithmic height; AVL is usually slightly shorter, while Red-Black performs fewer rotations because it tolerates looser balance."},
            "source_id": "include/stms/ads/avl_tree.hpp",
            "symbol": "class AVLTree"
          }
        ]
      }
    ]
  },
  {
    "module_number": 9,
    "title": "Heaps",
    "summary": "Array-backed binary heaps: Floyd bottom-up construction, sift up/down, heapsort, and a min/max conversion demonstration.",
    "topics": [
      {
        "slug": "heaps",
        "title": "Binary Heaps (Min / Max)",
        "concept": "A binary heap is a complete binary tree stored in an array: the children of index i are 2i+1 and 2i+2. In a max-heap every parent is at least as large as its children; in a min-heap it is at most as large. The root is therefore always the extreme value.",
        "invariant": "For every index i > 0, data[i] never outranks its parent data[(i-1)/2]. Floyd's build calls sift-down on indices n/2-1 down to 0, which establishes the invariant in O(n) total time.",
        "traffic_use": "The engine uses a heap-backed priority queue to rank emergency requests and a heap sort demonstration ranks waiting vehicles by priority or wait time.",
        "complexity": {"time": "O(n) build, O(log n) insert/extract, O(n log n) heapsort", "space": "O(n)"},
        "edge_cases": ["Single-element heap", "Duplicate values", "Extracting from an empty heap returns null", "Already-heap input still runs the build loop", "Inserting a new maximum or minimum", "An array that is not a valid min-heap"],
        "operations": [
          {
            "algorithm": "BUILD_HEAP",
            "label": "Floyd heap construction",
            "description": "Builds a max-heap or min-heap in place bottom-up and shows the array after each sift-down.",
            "input_schema": {"fields": [
              {"name": "values", "type": "int[]", "required": true, "min_items": 1, "max_items": 64, "description": "Unsorted values."},
              {"name": "heap_type", "type": "string", "required": false, "default": "MAX", "enum": ["MAX", "MIN"], "description": "Heap ordering."}
            ]},
            "sample_input": {"values": [3, 9, 2, 1, 4, 5], "heap_type": "MAX"},
            "complexity": {"time": "O(n)", "space": "O(1) extra", "explanation": "Sifting down from the last internal node to the root touches O(n) nodes in total because most nodes are near the bottom."},
            "source_id": "include/stms/ads/heap.hpp",
            "symbol": "class BinaryHeap"
          },
          {
            "algorithm": "HEAP_INSERT_EXTRACT",
            "label": "Heap insert & extract root",
            "description": "Builds a heap from values and then runs insert and extract-root operations, reporting the array after each change.",
            "input_schema": {"fields": [
              {"name": "values", "type": "int[]", "required": true, "min_items": 1, "max_items": 64, "description": "Initial values (heapified first)."},
              {"name": "heap_type", "type": "string", "required": false, "default": "MAX", "enum": ["MAX", "MIN"], "description": "Heap ordering."},
              {"name": "operations", "type": "json", "required": true, "description": "Array (1-32) of {op: INSERT, value} or {op: EXTRACT}."}
            ]},
            "sample_input": {"values": [4, 10, 3, 5, 1], "heap_type": "MAX", "operations": [{"op": "INSERT", "value": 8}, {"op": "EXTRACT"}, {"op": "INSERT", "value": 12}, {"op": "EXTRACT"}]},
            "complexity": {"time": "O(log n) per insert/extract, O(n) initial build", "space": "O(1) extra", "explanation": "Insert appends at the end and sifts up; extract swaps the root with the last element, shrinks the array and sifts down."},
            "source_id": "include/stms/ads/heap.hpp",
            "symbol": "class BinaryHeap"
          },
          {
            "algorithm": "HEAP_SORT",
            "label": "Heapsort",
            "description": "Builds the chosen heap and repeatedly extracts the root, producing descending order for a max-heap and ascending order for a min-heap.",
            "input_schema": {"fields": [
              {"name": "values", "type": "int[]", "required": true, "min_items": 1, "max_items": 64, "description": "Values to sort."},
              {"name": "heap_type", "type": "string", "required": false, "default": "MAX", "enum": ["MAX", "MIN"], "description": "MAX yields descending, MIN yields ascending."}
            ]},
            "sample_input": {"values": [5, 1, 9, 3, 7, 2], "heap_type": "MAX"},
            "complexity": {"time": "O(n log n)", "space": "O(n) for the extracted result", "explanation": "Building the heap costs O(n); each of the n extractions costs O(log n)."},
            "source_id": "include/stms/ads/heap.hpp",
            "symbol": "std::vector<T> heap_sort()"
          },
          {
            "algorithm": "CONVERT_HEAP",
            "label": "Convert min-heap to max-heap",
            "description": "Checks whether the input array is a valid min-heap, then rebuilds the same elements as a max-heap using Floyd's method.",
            "input_schema": {"fields": [
              {"name": "values", "type": "int[]", "required": true, "min_items": 1, "max_items": 64, "description": "Candidate min-heap array in level order."}
            ]},
            "sample_input": {"values": [1, 3, 2, 7, 4, 5, 6]},
            "complexity": {"time": "O(n)", "space": "O(1) extra", "explanation": "Instead of swapping elements pairwise, the array is heapified again with the opposite comparator; each sift-down moves a parent below the better child."},
            "source_id": "include/stms/ads/heap.hpp",
            "symbol": "void build(const std::vector<T>& values, std::vector<std::vector<T>>* states = nullptr)"
          }
        ]
      }
    ]
  },
  {
    "module_number": 10,
    "title": "Priority Queues",
    "summary": "Heap-backed priority queue with deterministic FIFO tie-breaking, simulated emergency request processing and heap sort of vehicles.",
    "topics": [
      {
        "slug": "priority-queue",
        "title": "Priority Queue & Heap Sort Applications",
        "concept": "A priority queue serves the highest-priority item first regardless of insertion order. This implementation is backed by the custom binary heap and stores an insertion sequence number so items of equal priority are served in FIFO order.",
        "invariant": "The root entry outranks every other entry: a higher-priority key wins, and on equal keys the smaller insertion sequence wins. Every removal extracts the root and sifts the last entry down.",
        "traffic_use": "The engine's emergency-priority strategy pushes emergency vehicle requests into a heap-backed priority queue; the highest-priority waiting request decides which phase is served next.",
        "complexity": {"time": "O(log n) push/pop, O(n log n) to process n requests, O(n log n) heap sort", "space": "O(n)"},
        "edge_cases": ["Equal priorities keep FIFO insertion order", "Serve count larger than the queue (stop when empty)", "Pop on an empty queue returns null", "Tie-breaking in heap sort by wait time and then code"],
        "operations": [
          {
            "algorithm": "PRIORITY_QUEUE_OPS",
            "label": "Priority queue enqueue & process",
            "description": "Enqueues simulated traffic requests and serves the top-priority requests one by one, showing the heap snapshot after each change.",
            "input_schema": {"fields": [
              {"name": "requests", "type": "json", "required": true, "description": "Array (1-32) of {code, priority (1-10 higher wins), wait_ms}."},
              {"name": "serve_count", "type": "int", "required": false, "min": 0, "max": 32, "description": "How many requests to serve; defaults to all."}
            ]},
            "sample_input": {"requests": [{"code": "AMB-01", "priority": 9, "wait_ms": 1200}, {"code": "CAR-04", "priority": 4, "wait_ms": 800}, {"code": "FIRE-02", "priority": 9, "wait_ms": 2000}, {"code": "BUS-07", "priority": 6, "wait_ms": 2400}, {"code": "POL-03", "priority": 8, "wait_ms": 900}], "serve_count": 3},
            "complexity": {"time": "O(n log n) to enqueue and serve n requests", "space": "O(n)", "explanation": "Each push and pop sifts through at most the height of the heap, O(log n); ties fall back to the insertion sequence number."},
            "source_id": "include/stms/ads/heap.hpp",
            "symbol": "class PriorityQueue"
          },
          {
            "algorithm": "HEAP_SORT_REQUESTS",
            "label": "Heap sort vehicles by wait or priority",
            "description": "Builds a max-heap of vehicle requests keyed by wait time or priority and extracts the sorted order using the heap.",
            "input_schema": {"fields": [
              {"name": "entries", "type": "json", "required": true, "description": "Array (1-32) of {code, priority (1-10), wait_ms}."},
              {"name": "sort_by", "type": "string", "required": false, "default": "wait_ms", "enum": ["wait_ms", "priority"], "description": "Key to sort by, largest first."}
            ]},
            "sample_input": {"entries": [{"code": "AMB-01", "priority": 9, "wait_ms": 1200}, {"code": "CAR-04", "priority": 4, "wait_ms": 800}, {"code": "FIRE-02", "priority": 9, "wait_ms": 2000}, {"code": "BUS-07", "priority": 6, "wait_ms": 2400}], "sort_by": "wait_ms"},
            "complexity": {"time": "O(n log n)", "space": "O(n)", "explanation": "Floyd's O(n) build is followed by n root extractions of O(log n) each. Equal keys are ordered by the other key and then by code for determinism."},
            "source_id": "include/stms/ads/heap.hpp",
            "symbol": "class BinaryHeap"
          }
        ]
      }
    ]
  }
]
)JSON";

}  // namespace

const nlohmann::json& ad_catalog() {
    static const nlohmann::json catalog = [] {
        nlohmann::json parsed = nlohmann::json::parse(kCatalogJson);
        // Attach a module-level operation index and normalise topic/module ids.
        for (auto& module : parsed) {
            for (auto& topic : module["topics"]) {
                topic["module_number"] = module["module_number"];
                for (auto& operation : topic["operations"]) {
                    operation["module_number"] = module["module_number"];
                    operation["topic"] = topic["slug"];
                    operation["operation"] = "RUN";
                }
            }
        }
        return parsed;
    }();
    return catalog;
}

const nlohmann::json* ad_find_operation(int module_number, const std::string& algorithm) {
    for (const auto& module : ad_catalog()) {
        if (module["module_number"].get<int>() != module_number) continue;
        for (const auto& topic : module["topics"]) {
            for (const auto& operation : topic["operations"]) {
                if (operation["algorithm"].get<std::string>() == algorithm) return &operation;
            }
        }
    }
    return nullptr;
}

const nlohmann::json* ad_find_topic(const std::string& slug) {
    for (const auto& module : ad_catalog()) {
        for (const auto& topic : module["topics"]) {
            if (topic["slug"].get<std::string>() == slug) return &topic;
        }
    }
    return nullptr;
}

std::string ad_operation_source_id(const nlohmann::json& operation) {
    return operation.value("source_id", std::string());
}

}  // namespace stms::services
