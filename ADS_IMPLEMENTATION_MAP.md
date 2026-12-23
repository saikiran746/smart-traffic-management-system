# ADS Syllabus-to-Project Implementation Map

The ADS project should demonstrate every syllabus module. The following mapping distinguishes genuine engine use from educational demonstrations. It avoids pretending that every textbook exercise is required for traffic control.

| Module | Syllabus topics | Engine use / traffic context | ADS Lab implementation and visualization |
|---|---|---|---|
| 1. Hashing, Sliding Window and Two-Pointer Techniques | Hash tables, hash functions, collisions, chaining, open addressing, fixed/variable sliding window, two pointers, Kadane | Hash table for vehicle/intersection lookup; rolling window for queue/flow metrics; maximum congestion streak analysis | Chaining and open-addressing collision demo; fixed/variable window on traffic counts; two-pointer comparison of two sorted lane/event sequences; Kadane on congestion delta series |
| 2. Linked List Basics | Singly, doubly and circular lists; traversal, insertion, deletion | Custom list can hold an event/history sequence in a demonstration; use FIFO queue separately for lanes | Visual node insertion/deletion/traversal and comparison of singly, doubly and circular lists |
| 3. Linked List Algorithms | Reversal, Floyd cycle finding, cycle length, adding two numbers, merging, intersection, flattening | Merge two time-ordered event feeds as an educational operation; cycle detection can validate a deliberately cyclic route/list test | Implement each syllabus algorithm with pointer-by-pointer traces; use traffic event IDs/timestamps as example data where appropriate |
| 4. Stacks | ADT/LIFO, linked-list stack, push/pop/peek, infix/prefix/postfix conversion/evaluation, balanced parentheses, Min Stack | Stack can support undo of operator scenario edits or inspect recent signal decisions | Stack animation; expression parser/evaluator; balanced symbol checker; Min Stack with queue-wait samples |
| 5. Monotonic Stack and Queues | Increasing/decreasing stacks, next greater/smaller, FIFO queue, linked queue, stack using queue, queue using stack | Custom FIFO queues represent lane queues; monotonic stack can analyze next higher queue size or congestion peak | Next Greater/Smaller Element; monotonic stack state; queue operations; stack-via-queue and queue-via-stack demonstrations |
| 6. Binary Trees | Tree terminology, representation, types, construction, inorder/preorder/postorder/level-order, insertion | Optional tree view of a zone/intersection hierarchy for learning, not traffic routing | Build a binary tree and animate construction and all four traversals |
| 7. Binary Search Trees | Ordering, search, insertion, deletion, traversals, top/right views, validation | BST can index a simulation's ordered IDs or event values in a lab benchmark | Interactive BST operations, validation, traversals, top view and right view |
| 8. Balanced and Self-Balancing Trees | Balanced trees, AVL balance factor/rotations/insertion/deletion, Red-Black properties/rotations/insertion/deletion, compare AVL/RB | Balanced indexes can be shown as an optional in-memory lookup experiment; do not require them for core engine operation | Full AVL and Red-Black operation visualizers, with balance factor/colour, rotations and invariants shown |
| 9. Heaps | Heap property, representation, min/max heap, construction, conversion, insertion/deletion | Max-heap can rank high-congestion intersections; min-heap can schedule next simulation event | Build, insert, delete root, heapify, convert min/max and show array/tree representations |
| 10. Priority Queues | Priority Queue ADT, applications, Heap Sort, priority-based processing | Priority queue schedules emergency-priority requests or ranks waiting demands; preserve transition rules | Custom heap-based priority queue; process simulated requests; heap sort vehicles by wait time or priority |

## Engine-integrated versus ADS Lab

### Genuine engine-integrated structures
- Hash table for fast identity lookup.
- FIFO queue for each lane/approach.
- Heap/priority queue for priority requests or scheduled simulation events.
- Sliding-window accumulator for rolling traffic statistics.

### Demonstrated in ADS Lab
Some topics (for example adding two numbers represented by linked lists, expression conversion, binary tree views or Red-Black rotations) are classic ADS curriculum exercises and do not naturally belong in a traffic-signal engine. Implement them correctly in a dedicated lab with clear traffic-themed datasets where possible. Do not force them into the simulation logic.

## Required explanation format per topic
1. Problem and use case.
2. Data structure invariant.
3. C++ implementation.
4. Operations with step trace.
5. Sample input and output.
6. Time and space complexity.
7. Edge cases and tests.
8. Optional link to its traffic-simulation usage.
