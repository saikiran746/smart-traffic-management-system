-- Small deterministic sample network for local demos.
-- The application should run this seed only when the scenario does not already exist.

INSERT OR IGNORE INTO network_scenarios
(id, name, description, is_default, created_at_utc, updated_at_utc)
VALUES
(1, 'Four-Way Demo Network', 'A compact four-intersection network for demonstrating signal strategies.', 1, '2026-01-01T00:00:00Z', '2026-01-01T00:00:00Z');

INSERT OR IGNORE INTO intersections
(id, scenario_id, code, name, zone_name, x_coord, y_coord, max_queue_length, is_active, created_at_utc)
VALUES
(1, 1, 'J1', 'Central Junction', 'Central', 50, 50, 30, 1, '2026-01-01T00:00:00Z'),
(2, 1, 'J2', 'North Junction', 'North', 50, 15, 25, 1, '2026-01-01T00:00:00Z'),
(3, 1, 'J3', 'East Junction', 'East', 85, 50, 25, 1, '2026-01-01T00:00:00Z'),
(4, 1, 'J4', 'South Junction', 'South', 50, 85, 25, 1, '2026-01-01T00:00:00Z');

INSERT OR IGNORE INTO roads
(id, scenario_id, code, name, from_intersection_id, to_intersection_id, lane_count, length_m, speed_limit_kmh, capacity_per_lane, is_bidirectional, created_at_utc)
VALUES
(1, 1, 'R1', 'Central-North', 1, 2, 2, 500, 40, 20, 0, '2026-01-01T00:00:00Z'),
(2, 1, 'R2', 'North-Central', 2, 1, 2, 500, 40, 20, 0, '2026-01-01T00:00:00Z'),
(3, 1, 'R3', 'Central-East', 1, 3, 2, 450, 40, 20, 0, '2026-01-01T00:00:00Z'),
(4, 1, 'R4', 'East-Central', 3, 1, 2, 450, 40, 20, 0, '2026-01-01T00:00:00Z'),
(5, 1, 'R5', 'Central-South', 1, 4, 2, 500, 40, 20, 0, '2026-01-01T00:00:00Z'),
(6, 1, 'R6', 'South-Central', 4, 1, 2, 500, 40, 20, 0, '2026-01-01T00:00:00Z'),
(7, 1, 'R7', 'North-East', 2, 3, 1, 420, 30, 15, 0, '2026-01-01T00:00:00Z'),
(8, 1, 'R8', 'East-North', 3, 2, 1, 420, 30, 15, 0, '2026-01-01T00:00:00Z');

INSERT OR IGNORE INTO signal_phases
(id, intersection_id, phase_order, name, movement_group_json, min_green_s, default_green_s, max_green_s, yellow_s, all_red_s, is_enabled)
VALUES
(1, 1, 0, 'North-South', '{"movements":["N_TO_S","S_TO_N"]}', 5, 15, 40, 3, 1, 1),
(2, 1, 1, 'East-West', '{"movements":["E_TO_W","W_TO_E"]}', 5, 15, 40, 3, 1, 1),
(3, 2, 0, 'North-South', '{"movements":["N_TO_S","S_TO_N"]}', 5, 12, 35, 3, 1, 1),
(4, 2, 1, 'East-West', '{"movements":["E_TO_W","W_TO_E"]}', 5, 12, 35, 3, 1, 1),
(5, 3, 0, 'North-South', '{"movements":["N_TO_S","S_TO_N"]}', 5, 12, 35, 3, 1, 1),
(6, 3, 1, 'East-West', '{"movements":["E_TO_W","W_TO_E"]}', 5, 12, 35, 3, 1, 1),
(7, 4, 0, 'North-South', '{"movements":["N_TO_S","S_TO_N"]}', 5, 12, 35, 3, 1, 1),
(8, 4, 1, 'East-West', '{"movements":["E_TO_W","W_TO_E"]}', 5, 12, 35, 3, 1, 1);
