# Development Plan and Milestones

Build in vertical slices. Each milestone must build, run and include tests before the next begins.

## Milestone 0 — Repository inspection and plan
- Inspect environment and any existing project files.
- Create implementation status tracker.
- Confirm compiler, CMake, Node and package manager.
- Set up `.gitignore`, `.env.example` and documentation locations.

**Exit criteria:** documented environment and a clean repository structure.

## Milestone 1 — C++ core and test harness
- Create CMake project and `stms_core` library.
- Define domain enums/types and `SimulationConfig`.
- Implement a minimal deterministic engine with one intersection, one phase and one queue.
- Add unit test for one tick and signal state progression.

**Exit criteria:** core builds and tests run without HTTP or SQLite.

## Milestone 2 — SQLite and repositories
- Initialize schema and sample network.
- Add migration/version mechanism.
- Implement scenario and simulation repositories.
- Add repository tests and foreign-key checks.

**Exit criteria:** app can load the four-intersection sample scenario from SQLite.

## Milestone 3 — HTTP API vertical slice
- Start `cpp-httplib` server.
- Implement health, scenarios, create simulation, state and step endpoints.
- Validate payloads and return standard errors.

**Exit criteria:** API can create a run, advance one tick and return actual engine state.

## Milestone 4 — React foundation
- Set up React + TypeScript + Vite + Tailwind.
- Implement app shell, navigation, dashboard and scenario form.
- Build typed API client and loading/error states.

**Exit criteria:** frontend loads scenarios from the C++ API.

## Milestone 5 — Simulator UI
- Draw sample network using SVG.
- Render intersections, roads, vehicles and signal states from API data.
- Implement start, pause, resume, step, stop and speed controls.
- Add event timeline and inspector.

**Exit criteria:** a user can run and step through a real simulation in the browser.

## Milestone 6 — Signal strategies and metrics
- Implement Fixed-Time, Adaptive and Emergency-Priority controllers.
- Add trace reasons and transition validation.
- Calculate metrics and store periodic snapshots.
- Implement analytics page.

**Exit criteria:** run the same scenario with each strategy and compare stored metrics.

## Milestone 7 — ADS implementations and ADS Lab
- Implement custom hash table, linked lists, stacks, queues, trees and heaps.
- Implement all module algorithms from `ADS_IMPLEMENTATION_MAP.md`.
- Add unit tests and trace DTOs.
- Add API catalog/execute endpoints and React visualizer components.

**Exit criteria:** each syllabus topic has at least one working C++ demo, tests and visualization path.

## Milestone 8 — Run comparison and polish
- Compare runs and show configuration differences.
- Add accessibility and responsive improvements.
- Add sample datasets and robust empty/error states.
- Improve README and screenshots.

**Exit criteria:** complete main user journeys and stable local demo.

## Milestone 9 — Final verification and academic handoff
- Run all tests and clean builds.
- Verify all ten syllabus modules against the mapping.
- Prepare architecture explanation, database ERD, algorithm complexity sheet and demo script.
- Record known limitations honestly.

**Exit criteria:** reproducible setup and a presentation-ready academic project.

## Time management guidance
Exams are approaching, so prioritize Milestones 0–6 and the core ADS topics first. Build the ADS Lab module-by-module in the same order as the syllabus. Keep optional route editing, authentication, cloud deployment and AI out of the critical path.
