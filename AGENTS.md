# CLI Agent Instructions — Smart Traffic Management System

You are the lead implementation agent for this repository. Build the project described in `MASTER_IMPLEMENTATION_SPEC.md`. This file is the execution contract.

## 1. Before editing

1. Inspect the current repository and identify its operating system, installed compiler, CMake, Node.js and package manager.
2. Read `README.md`, `MASTER_IMPLEMENTATION_SPEC.md`, `PROJECT_SCOPE_AND_REQUIREMENTS.md`, `DATABASE_DESIGN.md`, `SIMULATION_ENGINE.md`, `API_CONTRACT.md`, `ADS_IMPLEMENTATION_MAP.md`, `FRONTEND_SPEC.md`, `DEVELOPMENT_PLAN.md` and `TESTING_AND_ACCEPTANCE.md`.
3. If code already exists, inspect it before replacing anything. Preserve working functionality unless a change is required by the spec.
4. Create `IMPLEMENTATION_STATUS.md` with milestones, completed work, test results, known issues and next actions.
5. Present a short implementation plan in the terminal, then proceed without waiting for user confirmation unless credentials, destructive operations or a genuinely blocking ambiguity are involved.

## 2. Non-negotiable architecture rules

- C++20 is the authoritative implementation for simulation logic and ADS operations.
- React is a client. Do not reimplement the real simulation in TypeScript.
- Keep the core C++ library independent of HTTP, SQLite and UI.
- SQLite is the persistent store. Use prepared statements, foreign keys and transactions.
- Use the SQL in `database/schema.sql` and `database/seed.sql` as the baseline; update these documents if implementation changes are necessary.
- Implement the data structures being taught manually in C++. Do not substitute STL containers for the core educational structures.
- The UI must display actual C++ backend state and execution traces. Do not hardcode visual results.
- Same seed + same scenario + same configuration must yield deterministic simulation output within the same application version.
- This is simulation-only. Never add a feature that controls real traffic signals or connects to public-road infrastructure.

## 3. Work incrementally

Implement one complete vertical slice before expanding:

1. CMake C++ project builds.
2. SQLite opens, applies schema and seeds a demo network.
3. Core simulation can advance one tick without HTTP.
4. HTTP health and scenario endpoints work.
5. React can load scenarios from the API.
6. React can create a run, call one `step`, and render returned state/events.
7. Add auto-run, pause/resume/stop and metrics.
8. Add other strategies and ADS Lab topics.

After every milestone:
- Build the backend and frontend.
- Run relevant automated tests.
- Fix failures before continuing.
- Update `IMPLEMENTATION_STATUS.md`.
- Record exact commands and results. Never claim a test passed if it was not run.

## 4. Coding standards

### C++
- Use C++20, CMake and clear namespaces (`stms::domain`, `stms::simulation`, `stms::ads`, `stms::persistence`, `stms::api`).
- Prefer RAII, value semantics, `std::unique_ptr` for owned tree nodes, const-correctness and explicit error handling.
- Avoid global mutable state.
- Avoid raw owning pointers and memory leaks.
- Add comments for algorithm intent, invariants and non-obvious steps; do not comment every trivial line.
- Add unit tests for normal, boundary and invalid cases.
- Keep algorithms independently testable.
- Never execute arbitrary C++ code submitted through an HTTP request. The ADS Lab selects from compiled, allow-listed algorithms and passes validated inputs to them.

### API
- Use versioned routes under `/api/v1`.
- Return JSON with stable field names.
- Validate enum values, IDs, numeric bounds, array sizes and JSON shapes.
- Return structured errors with `code`, `message` and optional `details`.
- Add CORS for the configured local frontend origin only; make the allowed origin configurable.

### Frontend
- Use TypeScript strict mode.
- Build reusable components and typed API clients.
- Keep API state separate from temporary UI state.
- Provide loading, empty, success and error states.
- Support keyboard controls and reduced motion.
- Never make up network state or metrics when the API is unavailable.

### Database
- Enable `PRAGMA foreign_keys = ON` for each connection.
- Use prepared statements for all values.
- Use transactions for batch event inserts.
- Add schema versioning/migrations.
- Do not store every animation frame in SQLite; persist meaningful events and periodic snapshots.

## 5. Required deliverables

- Working frontend application.
- Working C++ API server and separate core library.
- SQLite schema, seed data and migration/init mechanism.
- Unit and integration tests.
- API documentation consistent with implementation.
- Architecture and setup documentation.
- `IMPLEMENTATION_STATUS.md`.
- `.env.example` for configurable ports/origins/paths, with no secrets.

## 6. Suggested environment configuration

Use safe local defaults and document them:

```env
STMS_API_HOST=127.0.0.1
STMS_API_PORT=8080
STMS_FRONTEND_ORIGIN=http://localhost:5173
STMS_DATABASE_PATH=./data/stms.sqlite
```

Frontend may use `VITE_API_BASE_URL=http://127.0.0.1:8080/api/v1`.

Do not commit actual credentials or personal data.

## 7. Dependencies

Use the stack in the master spec: React + TypeScript + Vite, Tailwind, C++20, CMake, cpp-httplib, nlohmann/json and SQLite. Choose compatible current stable versions at implementation time, lock them where appropriate, and document installation. Avoid adding large dependencies without a clear reason.

## 8. Expected terminal scripts

Frontend `package.json` should provide at least:
- `dev`
- `build`
- `lint`
- `test`

Backend CMake should provide targets for:
- `stms_core`
- `stms_server`
- `stms_tests`

A root README should document configure, build, run and test commands for Windows PowerShell and Linux/macOS. If a command differs by OS, state that explicitly.

## 9. Do not do these things

- Do not build a production traffic-light controller.
- Do not connect to live traffic APIs or real hardware in the MVP.
- Do not use external map tiles or require API keys for the core demo.
- Do not store the entire simulation state only in React.
- Do not use STL `priority_queue`/`queue`/`stack` for the structures whose implementation is being assessed.
- Do not claim all ADS algorithms naturally control traffic. Keep less-natural topics in the educational ADS Lab and explain their role honestly.
- Do not generate a huge untested codebase in one pass.
- Do not silently delete existing files, database data or user changes.

## 10. Final handoff format

At the end of each session, report:
1. What was implemented.
2. Files created/changed.
3. Commands executed.
4. Exact build/test outcomes.
5. Known issues or limitations.
6. The next recommended milestone.

Start now by inspecting the repository and implementing Milestone 1 from `DEVELOPMENT_PLAN.md`.
