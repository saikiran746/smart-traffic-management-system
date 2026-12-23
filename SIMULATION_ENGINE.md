# Simulation Engine Design

## 1. Model type
Use a deterministic discrete-time simulation. The engine advances simulated time by one fixed `tick_ms` per `step()` call. The UI may call `step()` repeatedly to animate a run. Do not make algorithm results depend on browser frame rate or wall-clock delays.

## 2. Core entities

### Network
- `NetworkDefinition`: scenario ID, intersections, directed roads and signal phases.
- `Intersection`: ID, label, display coordinates, approaches and phase definitions.
- `Road`: ID, from/to intersection, lane count, length, speed limit and storage capacity.
- `SignalPhase`: ordered phase, compatible movement identifiers, green/yellow/all-red durations and bounds.

### Vehicle
- `Vehicle`: unique ID, vehicle type, priority score, route, route index, current road/intersection, position, status, arrival time, accumulated waiting time and travel time.
- `LaneQueue`: FIFO queue of waiting vehicle IDs for one approach/movement.

Vehicle types: `CAR`, `BUS`, `AMBULANCE`, `FIRE_ENGINE`, `POLICE`, `MOTORCYCLE`.

Suggested demo priorities (editable configuration): emergency vehicles 100, bus 30, standard vehicles 10. Priority values are simplified model parameters, not legal right-of-way rules.

## 3. Tick lifecycle

For every `step()`:

1. **Advance clock:** increment `sim_time_ms` by `tick_ms`.
2. **Scheduled arrivals:** create any vehicles whose deterministic arrival time is due. Use a seeded PRNG so the same configuration is repeatable.
3. **Network admission:** place new vehicles onto their configured road/approach if capacity permits; otherwise emit a blocked-arrival event.
4. **Demand measurement:** compute queue lengths and waiting demand by signal phase.
5. **Priority requests:** identify emergency vehicles waiting on approaches and build/update the priority request structure.
6. **Strategy decision:** ask the selected strategy for the desired next phase or green extension.
7. **Signal transition:** progress `GREEN -> YELLOW -> ALL_RED -> GREEN(next)`. Strategy decisions may request a future phase but cannot skip transitions.
8. **Vehicle release/movement:** release eligible vehicles from queues according to the active green movement and simple capacity rules.
9. **Waiting updates:** increment wait time for vehicles that remain queued.
10. **Metrics:** update queue, wait, throughput and congestion measurements.
11. **Trace and persistence:** emit ordered events and execution trace steps; persist events in batches and snapshots at the configured interval.
12. **Return snapshot:** provide state required for UI rendering.

Document the precise order in code and tests. Avoid hidden side effects between steps.

## 4. Signal strategies

### Fixed-Time
- Cycles through configured phases in order.
- Uses a fixed default green duration per phase.
- Transitions to yellow, then all-red, then next green.
- Decision reason: `FIXED_CYCLE_ADVANCE` or `FIXED_GREEN_EXPIRED`.

### Adaptive
- Calculates demand per phase, for example `demand = queued_vehicle_count + weighted_wait_component`.
- Chooses the highest-demand phase at a decision boundary.
- Uses deterministic tie-breaking: retain current phase if scores tie; otherwise lower phase order wins.
- Green duration can be scaled by demand but clamped to `[min_green_s, max_green_s]`.
- Decision trace includes per-phase demand values, selected phase and clamped duration.

### Emergency-Priority
- Detects waiting `AMBULANCE`, `FIRE_ENGINE` or `POLICE` vehicles.
- Chooses a phase compatible with the emergency vehicle's approach.
- Requests the phase at the next safe transition opportunity.
- Does not bypass yellow or all-red states.
- After a request is served, applies a configurable cooldown or returns to the normal strategy.
- Decision trace must explain the request and transition.

## 5. Queue and movement simplifications

- Each approach has a FIFO lane queue.
- A green phase serves only compatible movements.
- Vehicles are removed from an approach queue in FIFO order in the MVP. Emergency priority affects phase selection, not physical queue-jumping.
- A vehicle advances to the next road in its preconfigured route, or becomes `COMPLETED` when its route ends.
- If route consistency fails, reject the vehicle at configuration validation rather than allowing an invalid movement.

## 6. Deterministic arrivals

Use a seed supplied in `SimulationConfig`. Do not call an unseeded global random function. Store the seed with the run. For automated tests, allow an explicit arrival schedule to avoid statistical flakiness.

## 7. Metrics definitions

- `total_vehicles`: number of vehicles created.
- `completed_vehicles`: number reaching destination.
- `average_wait_ms`: sum of cumulative queue waiting time divided by the number of vehicles included in the metric. Specify whether only completed vehicles or all vehicles with wait data are included; use the same definition in UI and API.
- `max_queue_length`: greatest queue size observed during the run.
- `average_travel_time_ms`: average total time from spawn to completion for completed vehicles.
- `throughput_per_minute`: completed vehicle count / simulated elapsed minutes; 0 for zero elapsed minutes.
- `congestion_score`: define a transparent normalized formula, e.g. weighted combination of queue occupancy and average waiting time, clamped to 0–100. Put formula and input bounds in code comments and UI help.

## 8. Event types

At minimum:
- `VEHICLE_SPAWNED`
- `VEHICLE_ADMITTED`
- `VEHICLE_BLOCKED`
- `VEHICLE_QUEUED`
- `VEHICLE_RELEASED`
- `VEHICLE_COMPLETED`
- `SIGNAL_STATE_CHANGED`
- `SIGNAL_PHASE_SELECTED`
- `EMERGENCY_PRIORITY_REQUESTED`
- `EMERGENCY_PRIORITY_SERVED`
- `METRICS_SNAPSHOT_CREATED`

Every event should include run ID, monotonically increasing event ID or sequence, simulated time, event type and a compact payload.

## 9. Engine trace format

A trace step should contain:
- `sequence`: increasing integer within one execution.
- `sim_time_ms`.
- `component`: `ARRIVAL`, `QUEUE`, `SIGNAL`, `PRIORITY`, `MOVEMENT`, `METRICS` or `ADS`.
- `action`: stable action code.
- `summary`: short human-readable description.
- `details`: structured JSON fields.
- `highlight`: optional entity IDs to highlight in the UI.

Do not serialize internal pointers or memory addresses into traces.

## 10. ADS structures used by the engine

Recommended genuine uses:
- Custom hash table: vehicle ID -> vehicle state/index; road/intersection lookup.
- Custom linked list: event history or a selected list-based route/event representation where insertion/removal semantics are demonstrated.
- Custom FIFO queue: vehicles waiting at each lane/approach.
- Custom priority queue / heap: rank emergency requests or schedule the next simulated event.
- Monotonic stack: calculate next greater observed queue/congestion level in a metrics analysis view.
- Sliding window: rolling queue/flow metrics.

The engine does not need to force every structure into the same operational path. AVL/Red-Black trees and several classic linked-list exercises can be demonstrated in ADS Lab using traffic-themed inputs.
