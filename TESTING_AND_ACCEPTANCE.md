# Testing Strategy and Acceptance Criteria

## 1. C++ unit tests

### Hash table
- Insert, find, update and remove.
- Collision handling with separate chaining.
- Open addressing collision handling and tombstone behaviour if deletion is supported.
- Resize/load-factor boundary.
- Empty and missing-key cases.

### Linked lists
- Empty, one-node and many-node cases.
- Insert/delete at head, tail and middle.
- Reverse list.
- Floyd cycle detection and cycle length.
- Merge sorted lists, intersection and flattening.
- Ensure destructors release memory and copy/move semantics are safe.

### Stacks and queues
- Underflow and empty cases.
- Push/pop/peek and FIFO order.
- Linked and array-backed variants where required.
- Balanced parentheses and expression conversion/evaluation.
- Min Stack correctness.
- Stack using queue and queue using stack.
- Monotonic stack next greater/smaller examples.

### Trees and heaps
- Binary tree traversals.
- BST insertion, search, deletion and validation.
- Top and right view.
- AVL balance factors and all four rotation cases.
- Red-Black invariants after insert/delete.
- Min/Max heap insert, delete, heapify and sort.
- Priority queue order and deterministic tie-breaks.

## 2. Engine tests
- Same seed/config produces identical event sequence and metrics.
- Green -> Yellow -> All-Red -> next Green progression.
- Vehicle cannot cross during RED/YELLOW/ALL_RED under the model rules.
- FIFO ordering within each lane/approach.
- Emergency request selects a compatible phase only at a safe transition.
- Adaptive strategy selects the highest demand according to documented score and tie-break.
- Empty network queues do not crash.
- Zero arrivals produce zero throughput and valid zero metrics.
- Duration limit ends or stops the run consistently.
- Invalid route is rejected.

## 3. Database tests
- Fresh schema creation succeeds.
- Seed script creates the default scenario once.
- Foreign keys reject orphan records.
- Unique constraints reject duplicate codes within a scenario.
- Repositories use prepared statements and correctly persist/retrieve runs/events/snapshots.
- Migration from the previous schema works when schema changes are introduced.

## 4. API tests
- Health endpoint.
- List/load scenarios.
- Create valid run.
- Reject invalid strategy, seed range, duration, tick and vehicle distribution.
- Start/pause/resume/step/stop lifecycle.
- Unknown run returns 404.
- Invalid transition returns 409.
- Events support `after_id` and page limits.
- ADS endpoint rejects unknown algorithm names and malformed input.
- ADS endpoint never accepts source code for execution.

## 5. Frontend tests
- Scenario cards render from API data.
- Configuration form validates and shows backend errors.
- Simulator controls call the correct endpoints.
- Signal state and vehicles reflect API responses.
- Polling stops after run stop/pause or component unmount.
- Metrics and charts handle empty/zero data.
- ADS visualizer displays trace steps and complexity.
- Keyboard navigation and reduced-motion mode work.

## 6. End-to-end acceptance flow
1. Start SQLite/API and React app.
2. Open Scenarios and select Four-Way Demo Network.
3. Create an Adaptive run with a fixed seed.
4. Start and observe the network.
5. Pause, step once, and verify simulated time advances exactly one tick.
6. Resume and then stop.
7. Open Analytics and verify the run's stored metrics.
8. Create a second run with Emergency-Priority using the same seed and config.
9. Compare both runs and inspect the decision/event timeline.
10. Open ADS Lab, run Next Greater Element and one heap/priority-queue demonstration.

## 7. MVP acceptance checklist
- [ ] `cmake` configures and builds backend.
- [ ] C++ test suite passes.
- [ ] Frontend install/build/test succeeds.
- [ ] SQLite schema and seed initialize a fresh database.
- [ ] All core API endpoints work.
- [ ] Run lifecycle works from the UI.
- [ ] Network SVG uses backend state.
- [ ] Three strategies are implemented and explained.
- [ ] Metrics persist and reload.
- [ ] Every ADS module has a C++ implementation/demo path.
- [ ] Setup and troubleshooting documented.
- [ ] Simulation-only safety notice is visible.
