# System Architecture

## 1. Architectural style
Use a modular monolith for the academic MVP. One C++ process exposes the REST API and owns the simulation services. The C++ core is a separate library so it can be tested independently. React is a separate development server/build and communicates only through the API. SQLite is the single local persistent store.

This is simpler to build and demonstrate than microservices, while preserving clean module boundaries.

## 2. Component diagram

```mermaid
flowchart TB
  U[Student / Demonstrator] --> UI[React + TypeScript UI]
  UI -->|HTTP + JSON| API[C++ REST API]
  API --> APP[Application Services]
  APP --> SM[Simulation Manager]
  SM --> ENG[Traffic Simulation Engine]
  ENG --> NET[Network and Vehicle Model]
  ENG --> SIG[Signal Strategy Interface]
  SIG --> FIX[Fixed-Time]
  SIG --> ADP[Adaptive]
  SIG --> PRI[Emergency-Priority]
  ENG --> ADS[Custom ADS Library]
  APP --> LAB[ADS Lab Service]
  APP --> REPO[Repository Interfaces]
  REPO --> DB[(SQLite)]
  ENG --> TRACE[Event / Trace Collector]
  TRACE --> REPO
```

## 3. Backend layers

### API layer
- Defines REST routes.
- Parses JSON, validates request shape and values.
- Converts request DTOs into domain commands.
- Maps domain outcomes to HTTP status and JSON responses.
- Does not implement traffic algorithms.

### Application services
- `SimulationService`: create and manage simulation runs.
- `ScenarioService`: return scenario/network definitions.
- `AnalyticsService`: read/aggregate run metrics.
- `AdsLabService`: route allow-listed ADS requests to compiled algorithms.

### Domain / simulation core
- Vehicle, road, intersection, signal phase and run types.
- `TrafficSimulationEngine` and signal strategy interface.
- Deterministic random number generator.
- Metrics calculator and execution trace collector.
- No SQLite, HTTP or frontend dependencies.

### ADS library
- Custom hash table, linked lists, stacks, queues, trees, heaps and algorithms.
- Independent unit tests.
- Clear separation between engine-integrated structures and educational-only demos.

### Persistence layer
- SQLite connection and migration manager.
- Repository implementations using prepared statements.
- Transactional batch writes for events and snapshots.

## 4. Frontend layers

- `app`: routing, layout, providers and global error handling.
- `features/scenarios`: scenario selection and configuration.
- `features/simulator`: network map, controls, event timeline and inspector.
- `features/analytics`: metrics and run comparison.
- `features/ads-lab`: module catalogue, input forms, visualizers and code panel.
- `shared/api`: typed fetch client and API DTOs.
- `shared/components`: buttons, cards, modals, tables, badges and charts.

## 5. Runtime data flow

### Create a run
1. User selects scenario and strategy in React.
2. React calls `POST /api/v1/simulations`.
3. API validates config and asks `SimulationService` to create an engine.
4. Repository stores run metadata.
5. API returns run ID and initial state.

### Advance a tick
1. React calls `POST /api/v1/simulations/{id}/step` in manual mode, or the frontend's run loop calls the same operation at a controlled interval.
2. API obtains the engine from `SimulationManager`.
3. Engine advances one simulated tick.
4. Engine emits typed events and an execution trace.
5. Repository persists important events and periodic snapshots.
6. API returns current state, new events and metrics.
7. React animates exactly the state received from the API.

### Analytics
1. React requests metrics for a completed or active run.
2. Analytics service reads snapshots and final run metrics.
3. API returns metric definitions and values.
4. React renders charts and comparisons.

## 6. Concurrency and lifecycle

- Use one mutex per active simulation instance or another clearly documented synchronization model.
- Do not hold a global manager lock while running an entire simulation tick or writing a large batch to SQLite.
- SQLite writes should be serialized through a repository/connection policy suitable for a single-process app.
- A run must not receive concurrent `step` calls that advance it twice unintentionally. Reject or serialize overlapping operations.
- On process restart, mark runs that were left `RUNNING` as `INTERRUPTED` unless a checkpoint/resume feature is deliberately implemented.

## 7. Deployment topology

Development:
- React Vite server: `http://localhost:5173`
- C++ API: `http://127.0.0.1:8080`
- SQLite file: `backend/data/stms.sqlite`

Local demonstration build:
- Build frontend static assets.
- Serve assets through a static server or separately documented hosting process.
- Run the C++ API locally.
- Keep database path configurable.

No external service or API key is required for the core simulation.
