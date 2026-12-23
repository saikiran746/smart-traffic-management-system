# Frontend Specification

## 1. Design direction

Create a modern operations-room / developer-dashboard interface. Use a dark navy/slate base, subtle cyan/blue/violet highlights, clean typography and clear status indicators. Avoid excessive glassmorphism and avoid clutter. Provide a responsive layout that works on laptop and tablet; mobile should support viewing and basic controls, even if detailed network editing is desktop-first.

Use text labels and icons in addition to colour for signal status. Respect reduced-motion preferences.

## 2. Global navigation

- Overview
- Dashboard
- Traffic Simulator
- Scenarios
- Analytics
- Compare Runs
- ADS Lab
- Code Explorer

## 3. Pages

### Landing / Overview (`/`)
- Short project description and simulation-only note.
- CTA: Open Simulator.
- Cards for three strategies.
- Small preview of network and key metrics.

### Dashboard (`/dashboard`)
- Current/latest run status.
- Total vehicles, completed, average waiting time, maximum queue and throughput.
- Recent runs table.
- Quick actions: New Simulation, Continue/Inspect Run, Open ADS Lab.

### Scenarios (`/scenarios`)
- Cards or table of available networks.
- Scenario details: intersection count, road count and description.
- Configuration form: strategy, random seed, duration, tick size, arrival rate and vehicle mix.
- Clear validation messages and default values.

### Traffic Simulator (`/simulator/:runId` or `/simulator`)
Recommended desktop layout:

```text
+-------------------------------------------------------------+
| Top bar: Scenario | Strategy | Run state | Simulated clock  |
+-------------+------------------------------+----------------+
| Controls    |                              | Inspector      |
| Play/Pause  |     SVG Road Network         | Selected       |
| Step        |     Intersections            | Intersection   |
| Stop        |     Roads / Vehicles         | Signal phase   |
| Speed       |                              | Queues         |
+-------------+------------------------------+----------------+
| Event timeline + metric summary                              |
+-------------------------------------------------------------+
```

Required controls: Start, Pause, Resume, Step, Stop, speed selector. Display current simulated time and strategy. Clicking an intersection opens its inspector. Use API state and events to position vehicles and change signal indicators.

### Analytics (`/analytics/:runId`)
- Summary metric cards.
- Time-series charts for queue count, average wait and congestion score.
- Per-intersection table.
- Event/strategy decision summary.
- Metric definitions and formula notes.

### Compare Runs (`/compare`)
- Select 2–4 completed runs.
- Compare strategy, seed, volume, average wait, throughput, max queue and congestion score.
- Clearly warn when scenarios/configurations differ and are not directly comparable.

### ADS Lab (`/ads-lab` and `/ads-lab/:topic`)
- Module catalogue with 10 modules.
- Each topic page: concept, operation selectors, input form, visualizer, step controls, code explanation, complexity and test cases.
- Use backend-produced trace steps. Do not create independent fake logic in React.

### Code Explorer (`/code-explorer`)
- Curated source catalogue grouped by module.
- Show read-only C++ source and explanatory annotations.
- Do not allow arbitrary source execution from the browser.

## 4. Reusable components

- `AppShell`, `Sidebar`, `Topbar`, `PageHeader`
- `MetricCard`, `StatusBadge`, `StrategyBadge`
- `ScenarioCard`, `SimulationConfigForm`
- `NetworkCanvas`, `IntersectionNode`, `RoadSegment`, `VehicleMarker`, `SignalIndicator`
- `SimulationControls`, `EventTimeline`, `IntersectionInspector`
- `MetricChart`, `RunComparisonTable`
- `ModuleCard`, `OperationPanel`, `ExecutionStepper`, `CodeViewer`, `ComplexityPanel`
- `LoadingState`, `EmptyState`, `ErrorState`, `ConfirmDialog`

## 5. State management

- Server state: API queries and mutations. TanStack Query is recommended but not mandatory.
- UI state: selected intersection, selected event, speed, open panels and current visualizer step.
- Do not keep the simulation's authoritative state only in React.
- Poll state and events while a run is active. Use `after_id` for incremental events. Stop polling when stopped or when the route is left.
- Avoid unbounded event arrays; use a rolling display window and allow paginated history.

## 6. Interaction details

- Manual Step calls the backend once and advances one tick.
- Auto-run repeats controlled step calls or uses a documented backend runner. Ensure only one runner owns a run at a time.
- Speed controls change polling/animation pacing, not simulation algorithm results.
- A paused run should not silently continue advancing.
- If API communication fails, show an error and retain only the last confirmed state; never imply live progress.

## 7. Accessibility and responsiveness

- All buttons have accessible names.
- Keyboard focus is visible.
- Signal states include labels such as GREEN / YELLOW / RED.
- Charts include readable legends and textual summaries.
- Reduced-motion mode disables nonessential movement animation.
- On small screens, stack inspector and metrics panels below the network or allow them in a drawer.
