# REST API Contract

Local base URL: `http://127.0.0.1:8080/api/v1`  
Deployed base URL: `https://<backend-host>/api/v1` (Render). The frontend `VITE_API_BASE_URL` may point at either the bare backend origin or the `/api/v1` base; the client normalizes it.  
Format: JSON. All response examples are illustrative; keep the implementation's field names consistent with this contract.

## 1. Standard error response

```json
{
  "error": {
    "code": "VALIDATION_ERROR",
    "message": "tick_ms must be greater than zero",
    "details": {"field": "tick_ms"}
  }
}
```

Use 400 for invalid values, 404 for unknown IDs, 409 for invalid state transitions, 500 for unexpected errors.

## 2. Health

### 2.1 Platform liveness probe (root, outside `/api/v1`)

`GET /health`

```json
{"status":"ok","api_version":"v1"}
```

This is the lightweight health check used by Render (`healthCheckPath: /health`) and the container `HEALTHCHECK`. It returns only availability metadata, does not expose filesystem paths or configuration, and is not a database integrity check.

### 2.2 API health (relative to the `/api/v1` base)

`GET /api/v1/health`

```json
{"status":"ok","database":"ok","api_version":"v1"}
```

Both endpoints include `X-Request-Id` and JSON `Content-Type`; CORS headers are emitted only for the configured `STMS_FRONTEND_ORIGIN` (or single-origin `STMS_CORS_ORIGINS` alias). Neither is an authentication mechanism.

## 3. Scenarios

`GET /scenarios`

```json
{"items":[{"id":1,"name":"Four-Way Demo Network","description":"...","is_default":true}]}
```

`GET /scenarios/{id}/network`

```json
{
  "scenario_id": 1,
  "intersections": [
    {"id":1,"code":"J1","name":"Central Junction","x":50,"y":50,"max_queue_length":30}
  ],
  "roads": [
    {"id":1,"code":"R1","from_intersection_id":1,"to_intersection_id":2,"lane_count":2,"length_m":500,"speed_limit_kmh":40}
  ],
  "signal_phases": [
    {"id":1,"intersection_id":1,"phase_order":0,"name":"North-South","movement_group":["N_TO_S","S_TO_N"],"min_green_s":5,"default_green_s":15,"max_green_s":40,"yellow_s":3,"all_red_s":1}
  ]
}
```

## 4. Create simulation

`POST /simulations`

Request:

```json
{
  "scenario_id": 1,
  "name": "Adaptive morning test",
  "strategy": "ADAPTIVE",
  "random_seed": 42,
  "tick_ms": 500,
  "duration_limit_ms": 180000,
  "arrival_rate_per_minute": 24,
  "vehicle_mix": {"CAR": 0.78, "BUS": 0.10, "AMBULANCE": 0.02, "FIRE_ENGINE": 0.01, "POLICE": 0.01, "MOTORCYCLE": 0.08}
}
```

Response:

```json
{
  "id":"run-example-id",
  "status":"CREATED",
  "strategy":"ADAPTIVE",
  "sim_time_ms":0,
  "state": {"intersections":[],"vehicles":[],"metrics":{}}
}
```

Validation: probabilities must be non-negative and sum to 1 within a documented tolerance; arrival rate and duration must be within safe configured bounds; strategy must be allow-listed.

## 5. Lifecycle

- `POST /simulations/{id}/start`
- `POST /simulations/{id}/pause`
- `POST /simulations/{id}/resume`
- `POST /simulations/{id}/step`
- `POST /simulations/{id}/stop`

Each action returns the current `status`, `sim_time_ms`, `state`, `new_events` and `metrics` where appropriate.

`step` advances exactly one configured tick. It must return 409 if the simulation is in a state where stepping is not allowed. Decide and document whether manual stepping is permitted in `PAUSED` or only in `CREATED`/`PAUSED`; recommended: allow one explicit step in `CREATED` or `PAUSED`, but do not allow it while auto-run owns the simulation loop.

## 6. State response

`GET /simulations/{id}/state`

```json
{
  "run_id":"run-example-id",
  "status":"RUNNING",
  "sim_time_ms":15000,
  "intersections":[
    {"id":1,"signal_state":"GREEN","active_phase_id":1,"active_phase_name":"North-South","phase_elapsed_ms":5000,"queued_vehicle_count":7,"approach_queues":{"N":3,"S":2,"E":1,"W":1}}
  ],
  "roads":[{"id":1,"vehicle_count":4,"capacity":40}],
  "vehicles":[{"code":"CAR-0001","type":"CAR","priority_score":10,"status":"WAITING","current_intersection_id":1,"current_road_id":1,"position_pct":35}],
  "metrics":{"total_vehicles":20,"completed_vehicles":8,"average_wait_ms":2400,"max_queue_length":9,"throughput_per_minute":3.2,"average_travel_time_ms":12000,"congestion_score":38.5}
}
```

The response may be paginated or filtered for larger simulations. Keep a predictable upper limit on returned vehicle markers.

## 7. Events

`GET /simulations/{id}/events?after_id=100&limit=100`

```json
{
  "items":[
    {"event_id":101,"sim_time_ms":15000,"event_type":"EMERGENCY_PRIORITY_REQUESTED","summary":"Ambulance requested the north-south phase","details":{"vehicle_code":"AMB-0003","intersection_id":1,"requested_phase_id":1}}
  ],
  "next_after_id":101
}
```

Use stable event IDs for incremental polling. Limit `limit` to a server-defined maximum.

## 8. Metrics and comparison

`GET /simulations/{id}/metrics`

Return current/final metric values, time series and metric definitions.

`GET /simulations/compare?ids=run-a,run-b`

Return a comparison object with run IDs, strategy, scenario, seed and the common metric set. Reject more than a small configured number of IDs (e.g. 4).

## 9. ADS Lab

`GET /ads/catalog`

Returns module numbers, topics, supported operation names, input schema summaries, complexity notes and source identifiers.

`POST /ads/execute`

```json
{
  "module_number": 5,
  "algorithm": "NEXT_GREATER_ELEMENT",
  "operation": "RUN",
  "input": {"values":[4,5,2,10,8]}
}
```

Response:

```json
{
  "execution_id":"ads-example-id",
  "algorithm":"NEXT_GREATER_ELEMENT",
  "output":{"values":[5,10,10,-1,-1]},
  "trace":[
    {"sequence":1,"action":"PUSH","value":4,"stack":[0],"explanation":"Index 0 is pushed because no greater value has been found yet."}
  ],
  "complexity":{"time":"O(n)","space":"O(n)","explanation":"Each element is pushed and popped at most once."},
  "source_id":"monotonic_stack/next_greater_element.cpp"
}
```

Only allow-listed compiled algorithms can be selected. Never accept a C++ source string to compile or execute through this endpoint.

## 10. API consistency rules

- Use `snake_case` in JSON.
- Use milliseconds for simulation-time fields.
- Use stable enum strings.
- Include a request ID in logs for troubleshooting.
- Do not expose absolute local file paths or internal memory addresses.
- Document any intentional deviation in this file and in the implementation status.

## 11. Implemented endpoints and intentional deviations

Additional endpoints beyond the baseline contract (all under `/api/v1`):
- `GET /simulations` — list recent runs (`?limit=1..200`).
- `GET /simulations/{id}/trace?after_sequence=0&limit=200` — engine ADS/execution trace.
- `GET /simulations/{id}/transitions` — legal signal-state transitions and summary.
- `GET /ads/executions?limit=1..100` — persisted ADS Lab executions (including their traces).
- `GET /ads/source/{algorithm}?module_number=1..10` — curated source for an allow-listed algorithm.
- `GET /sources` and `GET /sources/{id}` — curated source catalogue and read-only file content for Code Explorer.

Intentional deviations (also recorded in `IMPLEMENTATION_STATUS.md`):
1. **Client-driven stepping, no server-side auto-run thread.** `POST /simulations/{id}/step` advances exactly one tick and is the only way simulation time progresses. Auto-run is owned by the frontend, which repeats `step` calls at a user-selected speed; only one runner may own a run.
2. **Manual steps allowed in `CREATED`, `RUNNING` and `PAUSED`.** Stepping from `CREATED` advances the clock without implicitly changing status to `RUNNING` (so `start` remains available). `409 INVALID_STATE` is returned for terminal runs (`COMPLETED`, `STOPPED`, `INTERRUPTED`) or when a persisted run has no live engine in memory.
3. **Event IDs are run-local `1..n`.** `after_id` maps directly to an index in memory and to `OFFSET` in the database fallback. Event summaries are stored in `vehicle_events.details_json` under the reserved `_summary` key and stripped when listing events.
4. **Strict ADS Lab allow-list.** `POST /ads/execute` requires `module_number` (1–10), `algorithm` (catalog name), optional `operation` (`RUN`, default `RUN`) and `input` (object). Unknown top-level fields and source/code-like fields (`code`, `source`, `source_code`, `cpp`, `compile`, …) are rejected with `400 VALIDATION_ERROR`. Non-allow-listed algorithms return `400 UNSUPPORTED_ALGORITHM`. Response includes `complexity`, `source_id`, `symbol`, `elapsed_us` and `created_at_utc` in addition to the baseline fields.
5. **Source files are curated and embedded at build time.** `/sources` and `/ads/source/...` only serve files listed in `cmake/EmbedSources.cmake`; arbitrary paths are never read from disk.
6. **Request correlation and CORS.** Every response carries `X-Request-Id`; `OPTIONS` preflight returns `204`. Only the configured `STMS_FRONTEND_ORIGIN` receives `Access-Control-Allow-Origin`, and requests from other origins have that header removed.
7. **`/ads/catalog` returns a JSON array of 10 modules**, each containing `topics` with `slug`, concept, invariant, traffic use, complexity, edge cases and `operations` (36 total). Each operation carries `module_number`, `topic`, `operation: "RUN"`, `input_schema` fields, `sample_input`, `complexity`, `source_id` and `symbol`.

