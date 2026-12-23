# Database Design

## 1. Database choice
Use SQLite for the academic/local MVP. It is simple to install, portable, file-based and sufficient for a single-user simulation. Use repository interfaces so SQLite can be replaced later without changing the simulation engine.

Database file default: `backend/data/stms.sqlite`.

## 2. Persistence principles

- In-memory C++ engine state is authoritative while the run is active.
- SQLite stores configuration, run metadata, meaningful events, periodic metrics and optional checkpoints.
- Use integer primary keys for local entities and text UUIDs for simulation runs where convenient.
- Store simulation time as integer milliseconds (`sim_time_ms`) rather than formatted timestamps.
- Store wall-clock audit timestamps as ISO-8601 UTC text.
- Use JSON text for variable configuration/route/event payloads; keep frequently filtered fields in typed columns.
- Enable foreign keys on every connection.

## 3. Entity catalogue

| Table | Purpose | Main relationships |
|---|---|---|
| `network_scenarios` | Named road-network templates | Parent of intersections and roads |
| `intersections` | Nodes in a scenario | Referenced by roads and signal phases |
| `roads` | Directed road segments | Connects two intersections |
| `signal_phases` | Ordered phases at an intersection | Parent intersection |
| `simulation_runs` | One configured execution | References scenario; parent of vehicles/events/snapshots |
| `simulated_vehicles` | Vehicle instance inside one run | References run, origin/destination, current road/intersection |
| `vehicle_events` | Vehicle lifecycle and queue events | References run and optional simulated vehicle/intersection |
| `signal_events` | Signal phase/state transitions | References run and intersection |
| `traffic_snapshots` | Periodic per-intersection metrics | References run and intersection |
| `algorithm_executions` | ADS Lab inputs, outputs and traces | Independent learning history |
| `simulation_checkpoints` | Optional serialized engine state | References run |
| `app_settings` | Local app preferences | Key/value |

## 4. Relationship summary

- One scenario has many intersections and roads.
- One intersection has many signal phases.
- One scenario has many simulation runs.
- One run has many simulated vehicles, vehicle events, signal events and traffic snapshots.
- One simulated vehicle has many vehicle events.
- One intersection can appear in many snapshots and signal events.
- ADS executions are independent from a simulation run, though an optional `run_id` can link a demonstration to a run.

See `diagrams/erd.mmd` and `database/schema.sql`.

## 5. Index strategy

- `roads(scenario_id, from_intersection_id)` for outgoing roads.
- `signal_phases(intersection_id, phase_order)` for ordered phases.
- `simulation_runs(created_at_utc, status)` for recent run history.
- `simulated_vehicles(run_id, status)` and `(run_id, vehicle_code)`.
- `vehicle_events(run_id, event_id)` for incremental event polling.
- `vehicle_events(run_id, sim_time_ms)` for timeline queries.
- `signal_events(run_id, sim_time_ms)`.
- `traffic_snapshots(run_id, intersection_id, sim_time_ms)`.

## 6. Retention and volume

Do not persist every visual interpolation frame. Persist meaningful domain events and periodic snapshots. A suitable MVP default is a snapshot every 1 simulated second and a final snapshot at stop/completion. Make the interval configurable. A run may generate many vehicle events, so batch inserts inside transactions.

## 7. Migrations

Use a `schema_migrations` table or `PRAGMA user_version`. Migrations must be ordered, repeatable only when safe, and tested on a fresh database. Do not silently overwrite a user's database during startup.
