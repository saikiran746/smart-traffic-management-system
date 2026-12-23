# Single-file CLI handoff

For a first-pass agent run, send this file together with `CLI_AGENT_INSTRUCTIONS.md` and the `database/` folder. The complete multi-file specification is in `MASTER_IMPLEMENTATION_SPEC.md`.

# Master Implementation Specification
## Smart Traffic Management System (STMS)

**Audience:** CLI coding agents and student developers  
**Purpose:** Single source of truth for implementing the project  
**Implementation baseline:** C++20 backend, React + TypeScript frontend, SQLite database

---

## 1. Product definition

Build a browser-based **Smart Traffic Management System** that simulates traffic movement on a small configurable road network. It should let a user create and run a simulation, observe queues and traffic-light phases, compare signal-management strategies, inspect traffic metrics, and learn how Advanced Data Structures support the simulation.

The system is both:

1. A practical traffic-management **simulation** with meaningful dashboards and experiments.
2. An ADS **learning demonstrator** whose C++ data structures and algorithms are visible, testable and explained.

The product must not claim that a classroom simulation can safely manage real roads. No real traffic controller, signal cabinet, emergency-service system, vehicle telemetry unit or public-road device may be connected.

### 1.1 Primary users

- **Student / learner:** explores algorithms, runs simulations, observes data structures and studies code.
- **Demonstrator / faculty:** loads a prepared scenario, runs an experiment and explains the algorithmic behaviour.
- **Project operator:** adjusts the simulated road network and simulation parameters.

For the initial academic release, use a single local workspace with no authentication. Do not spend early milestones on login, user roles or cloud multi-tenancy.

### 1.2 Core user story

As a student, I can select a road-network scenario, choose Fixed-Time, Adaptive or Emergency-Priority mode, set traffic volume and vehicle mix, run or step through the simulation, and observe how the system manages vehicle queues and signal phases. I can then compare results and open the ADS Lab to see the C++ data structures responsible for the relevant operations.

---

## 2. Problem statement

Traffic congestion at intersections can cause long vehicle queues, delays and inefficient use of road capacity. Fixed signal timings may not respond to changing traffic demand, while priority handling for emergency vehicles is a difficult scheduling problem. For an academic ADS project, students also need to understand how queues, heaps, hash tables, linked lists, trees and sliding-window techniques can support traffic-related processing.

The project therefore provides a safe, reproducible simulation where traffic conditions and signal strategies can be varied and measured. It makes the underlying C++ data structures visible through execution traces and visualizations, helping students connect ADS theory with a concrete application.

### 2.1 Goals

- Model intersections, connecting roads, lanes, vehicles and traffic signals.
- Simulate vehicle arrivals, waiting, movement, passage and completion.
- Implement three signal strategies: Fixed-Time, Adaptive and Emergency-Priority.
- Display live simulated state and step-by-step events.
- Calculate useful metrics: average waiting time, maximum queue, throughput, average travel time and congestion score.
- Compare strategies using the same scenario and random seed.
- Implement syllabus data structures manually in C++ where they are the subject of study.
- Provide an ADS Lab with inputs, outputs, execution traces, C++ code and complexity notes.

### 2.2 Non-goals

- Controlling real traffic lights or public-road infrastructure.
- Predicting real-world traffic from live city data in the first release.
- Claiming production accuracy, safety certification or emergency-service integration.
- Building a navigation application or a commercial traffic-control system.
- Implementing machine learning in the MVP. Adaptive mode is rule-based and explainable.
- Replacing the C++ engine with JavaScript implementations. React is a presentation client only.

---

## 3. Functional requirements

### FR-01: Scenario and road network
- Display a default sample network containing at least four intersections and connecting roads.
- Represent the network as a custom SVG/canvas diagram, not a third-party map dependency.
- Display intersection labels, roads, direction, vehicle count and current signal state.
- Provide an operator view to inspect intersection and road configuration.
- Keep network editing to a later milestone unless the core simulator is stable.

### FR-02: Simulation configuration
- Let the user choose a scenario, strategy, random seed, simulation duration, vehicle arrival rate and vehicle-type distribution.
- Validate all values on the backend. The frontend must not be trusted to validate alone.
- Store each created run and its configuration.

### FR-03: Simulation lifecycle
- Support create, start, pause, resume, single-step and stop.
- The simulation must be deterministic for the same scenario, seed and configuration.
- Support a manual step mode for teaching and an auto-run mode for demonstrations.
- The engine must advance only simulated time; it must not use wall-clock time as the model's source of truth.

### FR-04: Vehicle model
- Support `CAR`, `BUS`, `AMBULANCE`, `FIRE_ENGINE`, `POLICE` and `MOTORCYCLE` vehicle types.
- Give vehicle categories configurable priority scores. Example defaults: emergency vehicle 100, bus 30, standard car 10. These are educational model values, not legal right-of-way rules.
- Track current location, route, status, accumulated wait time and completion.
- Use preconfigured routes in the MVP. A future route-finding module may be added separately.

### FR-05: Signal management
- Support `RED`, `GREEN`, `YELLOW` and `ALL_RED` signal states.
- Every phase change must obey the configured transition sequence. No strategy may switch directly from one green phase to another without the yellow and all-red transitions defined by the model.
- Fixed-Time uses configured cycle durations.
- Adaptive uses queue measurements to extend or shorten the next green within configured minimum and maximum bounds.
- Emergency-Priority can request a compatible phase for an approaching emergency vehicle, but it must still honour transition states and configured safety bounds.
- Explain the decision reason in the event trace.

### FR-06: Live visualization
- Show the road network, moving/queued vehicle indicators, signal states, selected intersection details and a simulation timeline.
- Include play, pause, step, reset/stop and speed controls.
- Provide an event feed such as `Vehicle arrived`, `Vehicle queued`, `Phase changed`, `Emergency priority requested` and `Vehicle cleared intersection`.
- Visual state must be derived from API state/events, not fabricated in the browser.

### FR-07: Analytics
- Show total vehicles, completed vehicles, average wait, maximum queue, throughput, average travel time and congestion score.
- Provide per-intersection and whole-network views.
- Compare two or more completed runs using the same scenario and seed where possible.
- Explain metric definitions in tooltips or a methodology panel.

### FR-08: ADS Lab
- Provide demonstrations for all topics listed in `ADS_IMPLEMENTATION_MAP.md`.
- Each demonstration must accept validated input, execute the C++ implementation, return a trace and display output.
- Show the algorithm's actual implementation source or a linked source excerpt. Do not simulate success using hardcoded output.
- Show time and space complexity with a short explanation.
- Topics without a natural traffic-engine use case must still be available as an explicitly labelled educational algorithm exercise with a traffic-themed example where practical.

### FR-09: Persistence
- Store scenario, network configuration, simulation metadata, vehicle events, signal events, periodic metrics snapshots and ADS execution records in SQLite.
- Keep fast-changing in-memory simulation state in the C++ engine. Persist events and periodic checkpoints/snapshots; do not query SQLite for every vehicle movement.
- Provide database migrations or a clearly versioned schema.

### FR-10: Reliability and user feedback
- Return structured validation errors.
- Handle an unknown simulation ID without crashing.
- Handle empty queues and no-vehicle scenarios.
- Show loading, empty, success and error UI states.

---

## 4. Non-functional requirements

- **Correctness:** data structure implementations must have unit tests and edge-case coverage.
- **Determinism:** same seed and configuration must produce the same event order and metrics within the same application version.
- **Performance target:** support a classroom demonstration with at least 4 intersections and 500 simulated vehicles without the UI freezing. This is a target to test, not a measured claim.
- **Maintainability:** separate core algorithms, simulation domain, persistence, HTTP API and frontend.
- **Explainability:** every signal strategy decision must have a reason string and relevant input metrics.
- **Portability:** provide CMake-based backend builds and npm-based frontend scripts; document Windows and Linux/macOS commands.
- **Accessibility:** keyboard-accessible controls, readable contrast, labels for status colours and reduced-motion support.
- **Security:** validate requests, cap request sizes and never execute user-supplied C++ source on the server in the MVP.

---

## 5. Recommended technology stack

| Layer | Selection | Responsibilities |
|---|---|---|
| Frontend | React + TypeScript + Vite | UI, dashboards, SVG road network, controls |
| Styling | Tailwind CSS | Design system and responsive layouts |
| Animation | Framer Motion or CSS transitions | UI and visualization transitions |
| Data fetching | TanStack Query or a small typed fetch layer | API requests, caching, polling |
| Charts | Recharts or equivalent | Metric charts |
| Backend language | C++20 | Simulation engine and ADS implementations |
| HTTP server | cpp-httplib | REST endpoints and CORS |
| JSON | nlohmann/json | Request/response serialization |
| Database | SQLite 3 | Persistent scenarios, runs, events and metrics |
| Build | CMake | Backend build and tests |
| C++ tests | Catch2 or GoogleTest | Unit and integration tests |
| Frontend tests | Vitest + React Testing Library | UI and component tests |
| E2E tests | Playwright (later milestone) | Main user journeys |

The CLI agent must check compatible current stable package versions when it creates package manifests. Do not hardcode a version based on this document if the package registry or compiler shows an incompatibility. Keep dependencies minimal and record versions in lockfiles/manifests.

### 5.1 Core implementation rule

Implement the ADS structures being demonstrated manually in C++. Do not use `std::queue`, `std::stack`, `std::priority_queue`, `std::map` or `std::unordered_map` as substitutes for the core data structures that are part of this course project. Standard containers may be used for non-educational infrastructure when justified, but document that use. The algorithm lab must invoke the custom implementations.

---

## 6. High-level architecture

```text
Browser
  |
  v
React + TypeScript UI
  |  REST/JSON (polling for MVP)
  v
C++ HTTP API (cpp-httplib)
  |
  +--> Application services / DTO validation
  |
  +--> SimulationManager
  |       |
  |       +--> TrafficSimulationEngine
  |       |      +--> Network model
  |       |      +--> Signal controllers
  |       |      +--> Vehicle/lane state
  |       |      +--> Custom ADS structures
  |       |      +--> Trace/event collector
  |       |
  |       +--> MetricsCalculator
  |
  +--> ADS Lab service
  |
  +--> Repository layer
          |
          v
        SQLite
```

Keep the `traffic_core` library independent of HTTP, React and SQLite. It should be possible to compile and test the core engine without starting a server or opening a database.

---

## 7. Backend component responsibilities

### 7.1 Domain model

Create typed C++ domain objects/enums for:
- `VehicleType`, `VehicleStatus`, `SignalState`, `SignalStrategy`, `SimulationStatus`, `EventType`.
- `Intersection`, `Road`, `SignalPhase`, `Vehicle`, `LaneQueue`.
- `SimulationConfig`, `SimulationMetrics`, `SimulationEvent`, `ExecutionTraceStep`.

Avoid passing raw JSON deep into the algorithm layer. Parse and validate JSON in the API/service boundary, convert to typed domain objects, then serialize response DTOs.

### 7.2 TrafficSimulationEngine

Responsibilities:
- Own one simulation's in-memory state.
- Advance the simulation by one deterministic tick.
- Generate vehicle arrivals using a seeded pseudo-random generator or deterministic arrival schedule.
- Update vehicle movement and waiting time.
- Ask the selected signal controller for decisions.
- Emit domain events and execution trace steps.
- Update metrics.

Suggested public interface:

```cpp
class TrafficSimulationEngine {
public:
    explicit TrafficSimulationEngine(SimulationConfig config, NetworkDefinition network);
    void start();
    void pause();
    void resume();
    void stop();
    StepResult step();
    SimulationSnapshot snapshot() const;
    SimulationMetrics metrics() const;
};
```

Use RAII, const-correctness and clear ownership. Avoid raw owning pointers. Raw pointers may be used for non-owning links inside a manually implemented linked structure only where lifetime is clearly controlled; smart pointers are preferred for owning tree nodes.

### 7.3 Signal controllers

Use an interface such as:

```cpp
class ISignalStrategy {
public:
    virtual ~ISignalStrategy() = default;
    virtual SignalDecision decide(const IntersectionView& view,
                                  const SimulationConfig& config) = 0;
};
```

Implement:
- `FixedTimeStrategy`
- `AdaptiveStrategy`
- `EmergencyPriorityStrategy`

`SignalDecision` must include desired phase, reason code/string and the relevant queue/priority values used for the decision. The engine—not the strategy—must enforce legal state transitions within the simplified model.

### 7.4 ADS library

Place custom structures in a reusable `ads` namespace/library. The simulation may use selected structures (hash lookup, lane queues, priority heap, rolling metrics). Other syllabus algorithms are exposed through ADS Lab endpoints and tested independently.

### 7.5 Persistence

Use repository interfaces so simulation logic does not depend directly on SQLite. Suggested interfaces: `ScenarioRepository`, `SimulationRepository`, `EventRepository`, `MetricsRepository`, `AlgorithmRunRepository`.

For the academic MVP, a single SQLite database file is sufficient. Use prepared statements, transactions for batches, foreign keys and indexes. Never create SQL by concatenating user-provided strings.

---

## 8. Simulation model and rules

The simulation is a simplified, discrete-time model. One engine `step()` advances simulated time by a configured `tick_ms` (default 250 ms or 500 ms; choose one and keep it consistent). It does not attempt to reproduce every physical traffic behaviour.

### 8.1 Road network

- A scenario contains intersections and directed road segments.
- Each road has lane count, length, speed limit and approximate storage capacity.
- Each approach/lane has a FIFO queue.
- MVP routes are predefined sequences of road IDs. Validate that consecutive roads connect.

### 8.2 Vehicles

Each vehicle has an ID, type, priority score, route, route index, current location, status, speed and waiting time.

Suggested states:
`SCHEDULED -> APPROACHING -> WAITING -> CROSSING -> COMPLETED`  
`SCHEDULED/APPROACHING/WAITING -> CANCELLED` may be supported for test scenarios.

The MVP can simplify movement to queue admission and intersection release. If visual movement along road segments is implemented, keep animation based on simulation position values returned by the backend.

### 8.3 Signal phases

An intersection has ordered phases. Each phase describes a compatible movement group (e.g., north-south or east-west) and configured green, yellow and all-red durations.

State transitions:
`GREEN -> YELLOW -> ALL_RED -> GREEN(next phase)`.

All timings use simulation milliseconds or seconds consistently. Validate `min_green <= default_green <= max_green` and all transition durations are non-negative.

### 8.4 Strategies

**Fixed-Time**
- Cycle phases in configured order.
- Use the configured green duration per phase.
- Emit a reason such as `FIXED_TIMER_EXPIRED`.

**Adaptive**
- Measure queue lengths for each compatible phase.
- At the decision point, select the phase with the largest demand score, with deterministic tie-breaking by phase order.
- Extend or shorten green time only within configured minimum and maximum bounds.
- Emit queue values and selected score.

**Emergency-Priority**
- Detect an emergency vehicle waiting on an approach served by a phase.
- Request that phase at the next safe transition opportunity.
- Do not bypass the green-to-yellow-to-all-red transition sequence.
- Do not teleport vehicles or allow vehicles to pass a red signal.
- Emit `EMERGENCY_PRIORITY_REQUESTED`, `EMERGENCY_PHASE_SELECTED` and `EMERGENCY_REQUEST_CLEARED` events as appropriate.

These are simplified teaching strategies, not official road rules.

### 8.5 Metrics

Define metrics precisely:
- `total_vehicles`: vehicles created in the run.
- `completed_vehicles`: vehicles reaching their final destination.
- `throughput_per_minute`: completed vehicles divided by elapsed simulated minutes; return 0 if elapsed time is 0.
- `average_wait_ms`: average cumulative time spent waiting at intersections for all vehicles with a wait measurement; document whether incomplete vehicles are included.
- `max_queue_length`: maximum observed queue size across all approaches/intersections during the run.
- `average_travel_time_ms`: average completed vehicle travel time.
- `congestion_score`: a documented 0–100 score derived from normalized queue occupancy and/or wait time. Keep the formula visible in docs and UI; do not present it as a government standard.

---

## 9. Database architecture

Use SQLite with a normalized relational model. See `DATABASE_DESIGN.md`, `database/schema.sql` and `database/seed.sql`.

Core entities:
- `network_scenarios`
- `intersections`
- `roads`
- `signal_phases`
- `simulation_runs`
- `simulated_vehicles`
- `vehicle_events`
- `signal_events`
- `traffic_snapshots`
- `algorithm_executions`
- `simulation_checkpoints` (optional resume/replay enhancement)
- `app_settings`

Store structured configurations and variable event details in JSON text columns where appropriate, but keep join keys, dates/times, status fields and indexed query fields as normal columns.

### 9.1 Data lifecycle

- In-memory engine state is the source of truth while a run is executing.
- Persist simulation metadata at creation/start/stop.
- Batch-persist events at each step or at a small batch interval.
- Persist metrics snapshots periodically (e.g., every 1 simulated second) and at run completion.
- Optional checkpoints can store serialized engine state every N ticks to support resume/replay.

---

## 10. REST API contract

Base path: `/api/v1`  
Content type: `application/json`  
MVP update model: frontend polls state/events every 250–1000 ms while a run is active. Use a configurable interval and stop polling when paused/stopped.

Required endpoints:

| Method | Endpoint | Purpose |
|---|---|---|
| GET | `/health` | API and database health |
| GET | `/scenarios` | List scenarios |
| GET | `/scenarios/{id}` | Scenario details/network |
| GET | `/scenarios/{id}/network` | Intersections, roads, phases |
| POST | `/simulations` | Create a run |
| GET | `/simulations` | List runs |
| GET | `/simulations/{id}` | Run metadata/status |
| POST | `/simulations/{id}/start` | Start run |
| POST | `/simulations/{id}/pause` | Pause run |
| POST | `/simulations/{id}/resume` | Resume run |
| POST | `/simulations/{id}/step` | Advance exactly one tick |
| POST | `/simulations/{id}/stop` | Stop run |
| GET | `/simulations/{id}/state` | Full current visualization snapshot |
| GET | `/simulations/{id}/events?after_id=` | Incremental event feed |
| GET | `/simulations/{id}/metrics` | Current/final metrics |
| GET | `/simulations/compare?ids=id1,id2` | Compare runs |
| POST | `/ads/execute` | Execute a named ADS lab operation |
| GET | `/ads/catalog` | List supported ADS demos and metadata |
| GET | `/ads/source/{algorithm}` | Return source excerpt or source metadata (optional; avoid reading arbitrary paths) |

All route parameters and request bodies must be validated. Add pagination/limits to history endpoints. Return HTTP 400 for invalid input, 404 for unknown resource, 409 for invalid lifecycle transition and 500 only for unexpected server errors.

See `API_CONTRACT.md` for JSON examples and error schema.

---

## 11. Frontend product structure

Required routes:
- `/` — landing/overview
- `/dashboard` — current and recent simulation summary
- `/simulator` — network view and simulation controls
- `/scenarios` — scenario selection and configuration
- `/analytics/:runId` — run analytics
- `/compare` — compare runs
- `/ads-lab` — ADS topic catalogue
- `/ads-lab/:topic` — visualizer + code + explanation
- `/code-explorer` — C++ source index and explanations (curated source only)

Main simulator layout:
- **Top bar:** project name, scenario, strategy, run status.
- **Left control panel:** play/pause/step/stop, speed, simulation configuration.
- **Center canvas:** SVG road network, intersections, roads, queues and vehicle markers.
- **Right inspector:** selected intersection, signal phase, queue lengths, priority requests.
- **Bottom drawer:** live event timeline and metrics mini-cards.

ADS Lab layout:
- **Left:** topic and operation selector.
- **Center:** animated data structure.
- **Right:** explanation, current step, complexity and operation controls.
- **Code panel:** C++ source with highlighted current line where feasible.

Visual direction: dark developer/operations dashboard; deep navy/slate surfaces, restrained cyan/blue/violet accents, clear status colours, readable typography and subtle motion. Never rely on colour alone: pair status with text/icons. Add a light theme only after the dark theme and core workflows are stable.

---

## 12. ADS syllabus coverage

The project must cover the ten modules described in `ADS_IMPLEMENTATION_MAP.md`. Keep a distinction between:

- **Engine-integrated structures:** data structures used by the traffic simulation itself.
- **ADS Lab demonstrations:** syllabus algorithms implemented in C++ and visualized independently where direct traffic-engine use would be forced or misleading.

This distinction is important for honest academic explanation. Do not claim every syllabus topic is essential to traffic signal control.

---

## 13. Testing requirements

- Unit-test each custom data structure and algorithm.
- Test engine transitions and deterministic simulation output.
- Test all signal strategies with controlled scenarios.
- Test SQL schema, foreign keys and repository operations.
- Test API validation and lifecycle errors.
- Test React loading, empty and error states.
- Run one end-to-end flow: create run -> start -> step/poll -> pause -> resume -> stop -> view analytics.

Detailed checklist: `TESTING_AND_ACCEPTANCE.md`.

---

## 14. Definition of done

The MVP is complete only when:
1. Frontend starts and communicates with the C++ API.
2. SQLite initializes from schema and seed scripts.
3. A user can create, start, pause, step, resume and stop a simulation.
4. The simulation changes vehicle queues and signal states through real C++ logic.
5. The UI displays backend state/events rather than fabricated animation.
6. Fixed-Time, Adaptive and Emergency-Priority strategies produce explainable, measurable results.
7. Analytics are persisted and can be viewed after a run completes.
8. At least one working demonstration exists for every ADS syllabus module, with all listed subtopics represented in the lab catalogue.
9. Core custom ADS implementations are manually coded and unit-tested.
10. README contains setup, run, test and troubleshooting instructions.
11. The application clearly states that it is a simulation and not connected to real traffic infrastructure.

---

## 15. Build order

Follow `DEVELOPMENT_PLAN.md`. Start with the backend core and a single small network. Do not build every screen before the first end-to-end vertical slice works. Prefer complete, tested increments over large unverified code dumps.
