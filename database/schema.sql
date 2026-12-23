-- Smart Traffic Management System — SQLite schema
-- The application must run PRAGMA foreign_keys = ON for every connection.

PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS schema_migrations (
    version INTEGER PRIMARY KEY,
    applied_at_utc TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS network_scenarios (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    name TEXT NOT NULL UNIQUE,
    description TEXT NOT NULL DEFAULT '',
    is_default INTEGER NOT NULL DEFAULT 0 CHECK (is_default IN (0, 1)),
    created_at_utc TEXT NOT NULL,
    updated_at_utc TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS intersections (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    scenario_id INTEGER NOT NULL,
    code TEXT NOT NULL,
    name TEXT NOT NULL,
    zone_name TEXT NOT NULL DEFAULT '',
    x_coord REAL NOT NULL DEFAULT 0,
    y_coord REAL NOT NULL DEFAULT 0,
    max_queue_length INTEGER NOT NULL DEFAULT 30 CHECK (max_queue_length > 0),
    is_active INTEGER NOT NULL DEFAULT 1 CHECK (is_active IN (0, 1)),
    created_at_utc TEXT NOT NULL,
    UNIQUE (scenario_id, code),
    FOREIGN KEY (scenario_id) REFERENCES network_scenarios(id) ON DELETE CASCADE
);

CREATE TABLE IF NOT EXISTS roads (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    scenario_id INTEGER NOT NULL,
    code TEXT NOT NULL,
    name TEXT NOT NULL,
    from_intersection_id INTEGER NOT NULL,
    to_intersection_id INTEGER NOT NULL,
    lane_count INTEGER NOT NULL DEFAULT 1 CHECK (lane_count BETWEEN 1 AND 12),
    length_m REAL NOT NULL CHECK (length_m > 0),
    speed_limit_kmh REAL NOT NULL CHECK (speed_limit_kmh > 0),
    capacity_per_lane INTEGER NOT NULL DEFAULT 20 CHECK (capacity_per_lane > 0),
    is_bidirectional INTEGER NOT NULL DEFAULT 0 CHECK (is_bidirectional IN (0, 1)),
    created_at_utc TEXT NOT NULL,
    UNIQUE (scenario_id, code),
    CHECK (from_intersection_id <> to_intersection_id),
    FOREIGN KEY (scenario_id) REFERENCES network_scenarios(id) ON DELETE CASCADE,
    FOREIGN KEY (from_intersection_id) REFERENCES intersections(id),
    FOREIGN KEY (to_intersection_id) REFERENCES intersections(id)
);

CREATE TABLE IF NOT EXISTS signal_phases (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    intersection_id INTEGER NOT NULL,
    phase_order INTEGER NOT NULL CHECK (phase_order >= 0),
    name TEXT NOT NULL,
    movement_group_json TEXT NOT NULL,
    min_green_s INTEGER NOT NULL DEFAULT 5 CHECK (min_green_s > 0),
    default_green_s INTEGER NOT NULL DEFAULT 15 CHECK (default_green_s > 0),
    max_green_s INTEGER NOT NULL DEFAULT 45 CHECK (max_green_s > 0),
    yellow_s INTEGER NOT NULL DEFAULT 3 CHECK (yellow_s >= 0),
    all_red_s INTEGER NOT NULL DEFAULT 1 CHECK (all_red_s >= 0),
    is_enabled INTEGER NOT NULL DEFAULT 1 CHECK (is_enabled IN (0, 1)),
    UNIQUE (intersection_id, phase_order),
    CHECK (min_green_s <= default_green_s AND default_green_s <= max_green_s),
    FOREIGN KEY (intersection_id) REFERENCES intersections(id) ON DELETE CASCADE
);

CREATE TABLE IF NOT EXISTS simulation_runs (
    id TEXT PRIMARY KEY,
    scenario_id INTEGER NOT NULL,
    name TEXT NOT NULL,
    strategy TEXT NOT NULL CHECK (strategy IN ('FIXED_TIME', 'ADAPTIVE', 'EMERGENCY_PRIORITY')),
    status TEXT NOT NULL CHECK (status IN ('CREATED', 'RUNNING', 'PAUSED', 'COMPLETED', 'STOPPED', 'INTERRUPTED')),
    random_seed INTEGER NOT NULL,
    tick_ms INTEGER NOT NULL CHECK (tick_ms > 0),
    duration_limit_ms INTEGER NOT NULL CHECK (duration_limit_ms > 0),
    config_json TEXT NOT NULL,
    total_vehicles INTEGER NOT NULL DEFAULT 0 CHECK (total_vehicles >= 0),
    completed_vehicles INTEGER NOT NULL DEFAULT 0 CHECK (completed_vehicles >= 0),
    created_at_utc TEXT NOT NULL,
    started_at_utc TEXT,
    ended_at_utc TEXT,
    FOREIGN KEY (scenario_id) REFERENCES network_scenarios(id)
);

CREATE TABLE IF NOT EXISTS simulated_vehicles (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    run_id TEXT NOT NULL,
    vehicle_code TEXT NOT NULL,
    vehicle_type TEXT NOT NULL CHECK (vehicle_type IN ('CAR', 'BUS', 'AMBULANCE', 'FIRE_ENGINE', 'POLICE', 'MOTORCYCLE')),
    priority_score INTEGER NOT NULL DEFAULT 10,
    origin_intersection_id INTEGER NOT NULL,
    destination_intersection_id INTEGER NOT NULL,
    current_road_id INTEGER,
    current_intersection_id INTEGER,
    route_json TEXT NOT NULL,
    route_index INTEGER NOT NULL DEFAULT 0 CHECK (route_index >= 0),
    status TEXT NOT NULL CHECK (status IN ('SCHEDULED', 'APPROACHING', 'WAITING', 'CROSSING', 'COMPLETED', 'CANCELLED')),
    spawned_at_ms INTEGER NOT NULL DEFAULT 0 CHECK (spawned_at_ms >= 0),
    completed_at_ms INTEGER,
    cumulative_wait_ms INTEGER NOT NULL DEFAULT 0 CHECK (cumulative_wait_ms >= 0),
    total_travel_ms INTEGER NOT NULL DEFAULT 0 CHECK (total_travel_ms >= 0),
    position_pct REAL NOT NULL DEFAULT 0 CHECK (position_pct BETWEEN 0 AND 100),
    UNIQUE (run_id, vehicle_code),
    FOREIGN KEY (run_id) REFERENCES simulation_runs(id) ON DELETE CASCADE,
    FOREIGN KEY (origin_intersection_id) REFERENCES intersections(id),
    FOREIGN KEY (destination_intersection_id) REFERENCES intersections(id),
    FOREIGN KEY (current_road_id) REFERENCES roads(id),
    FOREIGN KEY (current_intersection_id) REFERENCES intersections(id)
);

CREATE TABLE IF NOT EXISTS vehicle_events (
    event_id INTEGER PRIMARY KEY AUTOINCREMENT,
    run_id TEXT NOT NULL,
    simulated_vehicle_id INTEGER,
    intersection_id INTEGER,
    event_type TEXT NOT NULL,
    sim_time_ms INTEGER NOT NULL CHECK (sim_time_ms >= 0),
    wait_ms INTEGER CHECK (wait_ms IS NULL OR wait_ms >= 0),
    details_json TEXT NOT NULL DEFAULT '{}',
    FOREIGN KEY (run_id) REFERENCES simulation_runs(id) ON DELETE CASCADE,
    FOREIGN KEY (simulated_vehicle_id) REFERENCES simulated_vehicles(id) ON DELETE SET NULL,
    FOREIGN KEY (intersection_id) REFERENCES intersections(id)
);

CREATE TABLE IF NOT EXISTS signal_events (
    event_id INTEGER PRIMARY KEY AUTOINCREMENT,
    run_id TEXT NOT NULL,
    intersection_id INTEGER NOT NULL,
    previous_phase_id INTEGER,
    current_phase_id INTEGER,
    previous_state TEXT,
    current_state TEXT NOT NULL CHECK (current_state IN ('RED', 'GREEN', 'YELLOW', 'ALL_RED')),
    reason_code TEXT NOT NULL,
    sim_time_ms INTEGER NOT NULL CHECK (sim_time_ms >= 0),
    duration_ms INTEGER,
    details_json TEXT NOT NULL DEFAULT '{}',
    FOREIGN KEY (run_id) REFERENCES simulation_runs(id) ON DELETE CASCADE,
    FOREIGN KEY (intersection_id) REFERENCES intersections(id),
    FOREIGN KEY (previous_phase_id) REFERENCES signal_phases(id),
    FOREIGN KEY (current_phase_id) REFERENCES signal_phases(id)
);

CREATE TABLE IF NOT EXISTS traffic_snapshots (
    snapshot_id INTEGER PRIMARY KEY AUTOINCREMENT,
    run_id TEXT NOT NULL,
    intersection_id INTEGER NOT NULL,
    sim_time_ms INTEGER NOT NULL CHECK (sim_time_ms >= 0),
    vehicle_count INTEGER NOT NULL DEFAULT 0 CHECK (vehicle_count >= 0),
    queued_count INTEGER NOT NULL DEFAULT 0 CHECK (queued_count >= 0),
    average_wait_ms REAL NOT NULL DEFAULT 0 CHECK (average_wait_ms >= 0),
    max_wait_ms INTEGER NOT NULL DEFAULT 0 CHECK (max_wait_ms >= 0),
    max_queue_length INTEGER NOT NULL DEFAULT 0 CHECK (max_queue_length >= 0),
    throughput_count INTEGER NOT NULL DEFAULT 0 CHECK (throughput_count >= 0),
    average_speed_kmh REAL NOT NULL DEFAULT 0 CHECK (average_speed_kmh >= 0),
    congestion_score REAL NOT NULL DEFAULT 0 CHECK (congestion_score BETWEEN 0 AND 100),
    UNIQUE (run_id, intersection_id, sim_time_ms),
    FOREIGN KEY (run_id) REFERENCES simulation_runs(id) ON DELETE CASCADE,
    FOREIGN KEY (intersection_id) REFERENCES intersections(id)
);

CREATE TABLE IF NOT EXISTS algorithm_executions (
    id TEXT PRIMARY KEY,
    module_number INTEGER NOT NULL CHECK (module_number BETWEEN 1 AND 10),
    algorithm_name TEXT NOT NULL,
    operation_name TEXT NOT NULL,
    input_json TEXT NOT NULL,
    output_json TEXT NOT NULL,
    trace_json TEXT NOT NULL,
    time_complexity TEXT NOT NULL,
    space_complexity TEXT NOT NULL,
    elapsed_us INTEGER CHECK (elapsed_us IS NULL OR elapsed_us >= 0),
    created_at_utc TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS simulation_checkpoints (
    checkpoint_id INTEGER PRIMARY KEY AUTOINCREMENT,
    run_id TEXT NOT NULL,
    tick_number INTEGER NOT NULL CHECK (tick_number >= 0),
    sim_time_ms INTEGER NOT NULL CHECK (sim_time_ms >= 0),
    engine_state_json TEXT NOT NULL,
    created_at_utc TEXT NOT NULL,
    UNIQUE (run_id, tick_number),
    FOREIGN KEY (run_id) REFERENCES simulation_runs(id) ON DELETE CASCADE
);

CREATE TABLE IF NOT EXISTS app_settings (
    setting_key TEXT PRIMARY KEY,
    value_json TEXT NOT NULL,
    updated_at_utc TEXT NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_intersections_scenario ON intersections(scenario_id);
CREATE INDEX IF NOT EXISTS idx_roads_scenario_from ON roads(scenario_id, from_intersection_id);
CREATE INDEX IF NOT EXISTS idx_signal_phases_intersection_order ON signal_phases(intersection_id, phase_order);
CREATE INDEX IF NOT EXISTS idx_runs_created_status ON simulation_runs(created_at_utc, status);
CREATE INDEX IF NOT EXISTS idx_vehicles_run_status ON simulated_vehicles(run_id, status);
CREATE INDEX IF NOT EXISTS idx_vehicles_run_code ON simulated_vehicles(run_id, vehicle_code);
CREATE INDEX IF NOT EXISTS idx_vehicle_events_run_event ON vehicle_events(run_id, event_id);
CREATE INDEX IF NOT EXISTS idx_vehicle_events_run_time ON vehicle_events(run_id, sim_time_ms);
CREATE INDEX IF NOT EXISTS idx_signal_events_run_time ON signal_events(run_id, sim_time_ms);
CREATE INDEX IF NOT EXISTS idx_snapshots_run_intersection_time ON traffic_snapshots(run_id, intersection_id, sim_time_ms);
CREATE INDEX IF NOT EXISTS idx_checkpoints_run_tick ON simulation_checkpoints(run_id, tick_number);
