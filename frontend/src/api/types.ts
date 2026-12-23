// Types mirror the JSON contract in API_CONTRACT.md. The backend is the
// source of truth; the frontend never computes simulation state itself.

export type SignalStrategy = 'FIXED_TIME' | 'ADAPTIVE' | 'EMERGENCY_PRIORITY';
export type RunStatus = 'CREATED' | 'RUNNING' | 'PAUSED' | 'COMPLETED' | 'STOPPED' | 'INTERRUPTED';
export type SignalState = 'GREEN' | 'YELLOW' | 'ALL_RED' | 'RED';
export type VehicleType = 'CAR' | 'BUS' | 'AMBULANCE' | 'FIRE_ENGINE' | 'POLICE' | 'MOTORCYCLE';
export type VehicleStatus = 'SCHEDULED' | 'APPROACHING' | 'WAITING' | 'CROSSING' | 'COMPLETED' | 'CANCELLED';

export interface Health {
  status: string;
  database: string;
  api_version: string;
  runs_in_memory?: number;
}

export interface Scenario {
  id: number;
  name: string;
  description: string;
  is_default: boolean;
  intersection_count: number;
  road_count: number;
  phase_count: number;
}

export interface NetworkIntersection {
  id: number;
  code: string;
  name: string;
  zone_name: string;
  x: number;
  y: number;
  max_queue_length: number;
  is_active: boolean;
}

export interface NetworkRoad {
  id: number;
  code: string;
  name: string;
  from_intersection_id: number;
  to_intersection_id: number;
  lane_count: number;
  length_m: number;
  speed_limit_kmh: number;
  capacity_per_lane: number;
  capacity: number;
  is_bidirectional: boolean;
}

export interface SignalPhase {
  id: number;
  intersection_id: number;
  phase_order: number;
  name: string;
  movement_group: string[];
  served_approaches: string[];
  min_green_s: number;
  default_green_s: number;
  max_green_s: number;
  yellow_s: number;
  all_red_s: number;
  is_enabled: boolean;
}

export interface NetworkDefinition {
  scenario_id: number;
  name: string;
  description: string;
  intersections: NetworkIntersection[];
  roads: NetworkRoad[];
  signal_phases: SignalPhase[];
}

export interface ScenarioDetail extends Scenario {
  network: NetworkDefinition;
}

export interface VehicleMix {
  CAR: number;
  BUS: number;
  AMBULANCE: number;
  FIRE_ENGINE: number;
  POLICE: number;
  MOTORCYCLE: number;
}

export interface RunConfig {
  scenario_id: number;
  name: string;
  strategy: SignalStrategy;
  random_seed: number;
  tick_ms: number;
  duration_limit_ms: number;
  arrival_rate_per_minute: number;
  vehicle_mix: VehicleMix;
}

export interface Metrics {
  total_vehicles: number;
  completed_vehicles: number;
  active_vehicles: number;
  queued_vehicles: number;
  average_wait_ms: number;
  max_queue_length: number;
  throughput_per_minute: number;
  average_travel_time_ms: number;
  congestion_score: number;
}

export interface RunSummary {
  id: string;
  scenario_id: number;
  scenario_name: string;
  name: string;
  strategy: SignalStrategy;
  status: RunStatus;
  random_seed: number;
  tick_ms: number;
  duration_limit_ms: number;
  arrival_rate_per_minute: number;
  vehicle_mix: VehicleMix;
  sim_time_ms: number;
  created_at_utc: string;
  started_at_utc: string;
  ended_at_utc: string;
  metrics: Metrics;
}

export type RunDetails = RunSummary & {
  state?: SimulationState;
  new_events?: SimulationEvent[];
  trace?: TraceStep[];
};

export interface QueueView {
  approach: string;
  count: number;
}

export interface PhaseView {
  id: number;
  phase_order: number;
  name: string;
  state: SignalState;
  queued_vehicle_count: number;
}

export interface IntersectionView {
  id: number;
  code: string;
  name: string;
  zone_name: string;
  x: number;
  y: number;
  signal_state: SignalState;
  active_phase_id: number;
  active_phase_name: string;
  phase_elapsed_ms: number;
  queued_vehicle_count: number;
  emergency_request_count: number;
  approach_queues: Record<string, number>;
  phases: PhaseView[];
}

export interface RoadView {
  id: number;
  code: string;
  from_intersection_id: number;
  to_intersection_id: number;
  vehicle_count: number;
  capacity: number;
}

export interface VehicleView {
  code: string;
  type: VehicleType;
  priority_score: number;
  status: VehicleStatus;
  current_road_id: number;
  current_intersection_id: number;
  position_pct: number;
  cumulative_wait_ms: number;
  emergency: boolean;
}

export interface SimulationState {
  run_id: string;
  status: RunStatus;
  sim_time_ms: number;
  intersections: IntersectionView[];
  roads: RoadView[];
  vehicles: VehicleView[];
  metrics: Metrics;
}

export interface SimulationEvent {
  event_id: number;
  sim_time_ms: number;
  event_type: string;
  summary: string;
  details: Record<string, unknown>;
}

export interface TraceStep {
  sequence: number;
  sim_time_ms: number;
  component: string;
  action: string;
  summary: string;
  details: Record<string, unknown>;
}

export interface EventsPage {
  items: SimulationEvent[];
  next_after_id: number;
  returned: number;
  total: number;
  has_more: boolean;
}

export interface TracePage {
  items: TraceStep[];
  next_sequence: number;
  total: number;
  has_more: boolean;
}

export interface MetricsSample {
  sim_time_ms: number;
  active_vehicles: number;
  queued_vehicles: number;
  completed_vehicles: number;
  average_wait_ms: number;
  congestion_score: number;
}

export interface IntersectionMetric {
  intersection_id: number;
  code: string;
  name: string;
  vehicle_count: number;
  queued_count: number;
  average_wait_ms: number;
  max_wait_ms: number;
  max_queue_length: number;
  throughput_count: number;
  average_speed_kmh: number;
  congestion_score: number;
}

export interface Analytics {
  run_id: string;
  status: RunStatus;
  sim_time_ms: number;
  strategy: SignalStrategy;
  current: Metrics;
  series: MetricsSample[];
  intersection_series: unknown[];
  intersections: IntersectionMetric[];
  definitions: Record<string, string>;
}

export interface Transition {
  event_id: number;
  sim_time_ms: number;
  intersection_id: number;
  intersection_code: string;
  phase_name: string;
  from_state: string;
  to_state: string;
  reason_code: string;
  legal: boolean;
}

export interface TransitionsResponse {
  items: Transition[];
  summary: Record<string, number>;
}

export interface Comparison {
  runs: RunSummary[];
  comparable: boolean;
  differences: string[];
  notes: string[];
}

export interface CatalogField {
  name: string;
  type: 'int' | 'number' | 'string' | 'int[]' | 'json';
  required: boolean;
  default?: unknown;
  min?: number;
  max?: number;
  min_items?: number;
  max_items?: number;
  enum?: string[];
  description: string;
}

export interface CatalogOperation {
  algorithm: string;
  label: string;
  description: string;
  module_number: number;
  topic: string;
  operation: 'RUN';
  input_schema: { fields: CatalogField[] };
  sample_input: Record<string, unknown>;
  complexity: { time: string; space: string; explanation: string };
  source_id: string;
  symbol: string;
}

export interface CatalogTopic {
  slug: string;
  title: string;
  concept: string;
  invariant: string;
  traffic_use: string;
  complexity: { time: string; space: string };
  edge_cases: string[];
  module_number: number;
  operations: CatalogOperation[];
}

export interface CatalogModule {
  module_number: number;
  title: string;
  summary: string;
  topics: CatalogTopic[];
}

export interface AdTraceStep {
  sequence: number;
  action: string;
  explanation: string;
  [key: string]: unknown;
}

export interface AdExecution {
  execution_id: string;
  module_number: number;
  algorithm: string;
  operation: string;
  input: Record<string, unknown>;
  output: Record<string, unknown>;
  trace: AdTraceStep[];
  complexity: { time: string; space: string; explanation?: string };
  source_id: string;
  symbol: string;
  elapsed_us: number;
  created_at_utc: string;
}

export interface SourceAnnotation {
  line: number;
  find: string;
  note: string;
}

export interface SourceFile {
  id: string;
  path: string;
  title: string;
  summary: string;
  category: string;
  module_number: number;
  modules: number[];
  language: string;
  line_count: number;
  annotations: SourceAnnotation[];
  code?: string;
  algorithm?: string;
  source_id?: string;
  symbol?: string;
  highlight_line?: number;
}
