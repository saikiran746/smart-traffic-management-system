import { describe, expect, it, vi, beforeEach } from 'vitest';
import { fireEvent, screen, waitFor } from '@testing-library/react';
import { api, ApiRequestError } from '../api/client';
import type { CatalogModule, NetworkDefinition, RunSummary, SimulationState } from '../api/types';
import { jsonResponse, renderWithProviders } from './helpers';
import OverviewPage from '../pages/OverviewPage';
import DashboardPage from '../pages/DashboardPage';
import SimulationConfigForm, { defaultConfig } from '../components/SimulationConfigForm';
import NetworkCanvas from '../components/NetworkCanvas';
import OperationPanel from '../ads/OperationPanel';
import SimulationControls from '../components/SimulationControls';

const NETWORK: NetworkDefinition = {
  scenario_id: 1,
  name: 'Four-Way Demo Network',
  description: 'Demo',
  intersections: [
    { id: 1, code: 'J1', name: 'Central Junction', zone_name: 'Central', x: 50, y: 50, max_queue_length: 30, is_active: true },
    { id: 2, code: 'J2', name: 'North Junction', zone_name: 'North', x: 50, y: 15, max_queue_length: 25, is_active: true },
  ],
  roads: [
    { id: 1, code: 'R1', name: 'Central-North', from_intersection_id: 1, to_intersection_id: 2, lane_count: 2, length_m: 500, speed_limit_kmh: 40, capacity_per_lane: 20, capacity: 40, is_bidirectional: false },
  ],
  signal_phases: [],
};

const RUN: RunSummary = {
  id: 'run-test123',
  scenario_id: 1,
  scenario_name: 'Four-Way Demo Network',
  name: 'Adaptive morning test',
  strategy: 'ADAPTIVE',
  status: 'RUNNING',
  random_seed: 42,
  tick_ms: 500,
  duration_limit_ms: 60000,
  arrival_rate_per_minute: 24,
  vehicle_mix: { CAR: 0.78, BUS: 0.1, AMBULANCE: 0.02, FIRE_ENGINE: 0.01, POLICE: 0.01, MOTORCYCLE: 0.08 },
  sim_time_ms: 12500,
  created_at_utc: '2026-01-01T00:00:00Z',
  started_at_utc: '2026-01-01T00:00:01Z',
  ended_at_utc: '',
  metrics: {
    total_vehicles: 12, completed_vehicles: 4, active_vehicles: 8, queued_vehicles: 3,
    average_wait_ms: 1200, max_queue_length: 5, throughput_per_minute: 19.2,
    average_travel_time_ms: 8000, congestion_score: 24.5,
  },
};

const STATE: SimulationState = {
  run_id: RUN.id,
  status: 'RUNNING',
  sim_time_ms: 12500,
  intersections: [
    {
      id: 1, code: 'J1', name: 'Central Junction', zone_name: 'Central', x: 50, y: 50,
      signal_state: 'GREEN', active_phase_id: 1, active_phase_name: 'North-South',
      phase_elapsed_ms: 5000, queued_vehicle_count: 2, emergency_request_count: 0,
      approach_queues: { N: 1, S: 1, E: 0, W: 0 },
      phases: [{ id: 1, phase_order: 0, name: 'North-South', state: 'GREEN', queued_vehicle_count: 2 }],
    },
    {
      id: 2, code: 'J2', name: 'North Junction', zone_name: 'North', x: 50, y: 15,
      signal_state: 'ALL_RED', active_phase_id: 3, active_phase_name: 'North-South',
      phase_elapsed_ms: 500, queued_vehicle_count: 0, emergency_request_count: 1,
      approach_queues: { N: 0, S: 0, E: 0, W: 0 },
      phases: [],
    },
  ],
  roads: [{ id: 1, code: 'R1', from_intersection_id: 1, to_intersection_id: 2, vehicle_count: 3, capacity: 40 }],
  vehicles: [{ code: 'AMB-0001', type: 'AMBULANCE', priority_score: 100, status: 'APPROACHING', current_road_id: 1, current_intersection_id: 0, position_pct: 40, cumulative_wait_ms: 0, emergency: true }],
  metrics: RUN.metrics,
};

const CATALOG: CatalogModule[] = [
  {
    module_number: 1,
    title: 'Hashing & Windows',
    summary: 'Hashing and sliding windows',
    topics: [{
      slug: 'sliding-window',
      title: 'Sliding Window',
      concept: 'Maintain a contiguous window.',
      invariant: 'Running sum equals window contents.',
      traffic_use: 'Analyse congestion counts.',
      complexity: { time: 'O(n)', space: 'O(1)' },
      edge_cases: ['Empty values rejected'],
      module_number: 1,
      operations: [{
        algorithm: 'MAX_SUM_FIXED_WINDOW',
        label: 'Max sum fixed window',
        description: 'Slides a fixed window to find the largest sum.',
        module_number: 1,
        topic: 'sliding-window',
        operation: 'RUN',
        input_schema: { fields: [
          { name: 'values', type: 'int[]', required: true, description: 'Input series' },
          { name: 'k', type: 'int', required: true, description: 'Window size' },
        ] },
        sample_input: { values: [12, 7, 3, 10, 9], k: 3 },
        complexity: { time: 'O(n)', space: 'O(1)', explanation: 'Add entering, remove leaving.' },
        source_id: 'include/stms/ads/window.hpp',
        symbol: 'inline WindowResult max_sum_fixed_window',
      }],
    }],
  },
];

const EXECUTION = {
  execution_id: 'ads-test0001',
  module_number: 1,
  algorithm: 'MAX_SUM_FIXED_WINDOW',
  operation: 'RUN',
  input: { values: [12, 7, 3, 10, 9], k: 3 },
  output: { max_sum: 26, window_start: 2, window_end: 4, window_values: [3, 10, 9] },
  trace: [
    { sequence: 1, action: 'INITIALIZE', explanation: 'Start the first window at index zero.', window_start: 0, window_end: 2, values: [12, 7, 3, 10, 9] },
    { sequence: 2, action: 'RESULT', explanation: 'Best sum is 26 for the window at indices 2 to 4.', window_start: 2, window_end: 4, values: [12, 7, 3, 10, 9] },
  ],
  complexity: { time: 'O(n)', space: 'O(1)', explanation: 'Add entering, remove leaving.' },
  source_id: 'include/stms/ads/window.hpp',
  symbol: 'inline WindowResult max_sum_fixed_window',
  elapsed_us: 31,
  created_at_utc: '2026-01-01T00:00:00Z',
};

beforeEach(() => {
  vi.stubGlobal('fetch', vi.fn(async (input: RequestInfo | URL) => {
    const url = String(input);
    if (url.endsWith('/health')) return jsonResponse({ status: 'ok', database: 'ok', api_version: 'v1', runs_in_memory: 1 });
    if (url.endsWith('/scenarios')) return jsonResponse({ items: [{ id: 1, name: 'Four-Way Demo Network', description: 'Demo', is_default: true, intersection_count: 2, road_count: 1, phase_count: 2 }] });
    if (url.endsWith('/scenarios/1/network')) return jsonResponse(NETWORK);
    if (url.includes('/simulations/compare')) return jsonResponse({ runs: [RUN, RUN], comparable: true, differences: [], notes: ['Comparable'] });
    if (url.endsWith('/simulations') || url.includes('/simulations?')) return jsonResponse({ items: [RUN, { ...RUN, id: 'run-test456', name: 'Fixed-time test', strategy: 'FIXED_TIME', status: 'COMPLETED' }], limit: 20 });
    if (url.includes('/events')) return jsonResponse({ items: [], next_after_id: 0, returned: 0, total: 0, has_more: false });
    if (url.includes('/state')) return jsonResponse(STATE);
    if (url.includes('/metrics')) return jsonResponse({ ...RUN, run_id: RUN.id, current: RUN.metrics, series: [{ sim_time_ms: 1000, active_vehicles: 1, queued_vehicles: 2, completed_vehicles: 0, average_wait_ms: 400, congestion_score: 12 }, { sim_time_ms: 2000, active_vehicles: 4, queued_vehicles: 3, completed_vehicles: 1, average_wait_ms: 900, congestion_score: 24 }], intersection_series: [], intersections: [], definitions: { congestion_score: 'Bounded index' } });
    if (url.includes('/transitions')) return jsonResponse({ items: [], summary: {} });
    if (url.endsWith('/ads/catalog')) return jsonResponse(CATALOG);
    if (url.endsWith('/ads/execute')) return jsonResponse(EXECUTION);
    if (url.includes('/ads/source/')) return jsonResponse({ id: 'include/stms/ads/window.hpp', path: 'include/stms/ads/window.hpp', title: 'Window', summary: 'Sliding windows', category: 'ADS', module_number: 1, modules: [1], language: 'cpp', line_count: 3, annotations: [{ line: 1, find: 'max_sum_fixed_window', note: 'Core loop' }], code: 'int a = 1;\ninline WindowResult max_sum_fixed_window() {}\nreturn 0;', algorithm: 'MAX_SUM_FIXED_WINDOW', highlight_line: 2 });
    if (url.endsWith('/ads/executions?limit=8')) return jsonResponse({ items: [EXECUTION], count: 1, limit: 8 });
    if (url.endsWith('/sources')) return jsonResponse({ items: [], count: 0 });
    if (url.includes('/api/v1/simulations/')) return jsonResponse({ ...RUN, state: STATE, new_events: [] });
    return jsonResponse({ error: { code: 'NOT_FOUND', message: 'Unmocked endpoint ' + url, details: {} } }, 404);
  }));
});

describe('API client', () => {
  it('throws structured ApiRequestError on error responses', async () => {
    vi.stubGlobal('fetch', vi.fn(async () =>
      jsonResponse({ error: { code: 'VALIDATION_ERROR', message: 'tick_ms must be >= 100', details: { field: 'tick_ms' } } }, 400),
    ));
    await expect(api.createRun(defaultConfig(1))).rejects.toMatchObject({
      status: 400, code: 'VALIDATION_ERROR', details: { field: 'tick_ms' },
    });
    await expect(api.health()).rejects.toBeInstanceOf(ApiRequestError);
  });
});

describe('Overview and dashboard', () => {
  it('shows the simulation-only safety note, strategies and network preview', async () => {
    renderWithProviders(<OverviewPage />);
    expect(screen.getByText(/Simulation only/i)).toBeInTheDocument();
    expect(screen.getByRole('link', { name: /Open Simulator/i })).toBeInTheDocument();
    expect(await screen.findByText('Four-Way Demo Network')).toBeInTheDocument();
    expect(await screen.findByRole('img', { name: /Traffic network with 2 intersections/i })).toBeInTheDocument();
  });

  it('renders recent runs and navigation actions on the dashboard', async () => {
    renderWithProviders(<DashboardPage />);
    expect((await screen.findAllByText('Adaptive morning test')).length).toBeGreaterThan(0);
    expect(screen.getByRole('link', { name: /Open ADS Lab/i })).toBeInTheDocument();
    expect((await screen.findAllByText(/12.5 s/)).length).toBeGreaterThan(0);
  });
});

describe('SimulationConfigForm', () => {
  it('validates tick, seed and vehicle mix before submitting', async () => {
    const onSubmit = vi.fn();
    renderWithProviders(
      <SimulationConfigForm
        scenarios={[{ id: 1, name: 'Four-Way Demo Network', description: '', is_default: true, intersection_count: 2, road_count: 1, phase_count: 2 }]}
        onSubmit={onSubmit}
      />,
    );
    fireEvent.change(screen.getByLabelText('CAR'), { target: { value: '0.5' } });
    fireEvent.click(screen.getByRole('button', { name: /Create simulation/i }));
    expect(await screen.findByText(/Vehicle mix must sum to 1.00/i)).toBeInTheDocument();
    expect(onSubmit).not.toHaveBeenCalled();

    fireEvent.change(screen.getByLabelText('Tick size (ms)'), { target: { value: '10' } });
    fireEvent.click(screen.getByRole('button', { name: /Create simulation/i }));
    expect(await screen.findByText(/Tick must be a multiple of 50/i)).toBeInTheDocument();

    fireEvent.change(screen.getByLabelText('Tick size (ms)'), { target: { value: '500' } });
    fireEvent.change(screen.getByLabelText('CAR'), { target: { value: '0.78' } });
    fireEvent.click(screen.getByRole('button', { name: /Create simulation/i }));
    await waitFor(() => expect(onSubmit).toHaveBeenCalledWith(expect.objectContaining({ tick_ms: 500, scenario_id: 1 })));
  });
});

describe('NetworkCanvas and controls', () => {
  it('renders backend signal/vehicle state and supports keyboard selection', async () => {
    const onSelect = vi.fn();
    renderWithProviders(<NetworkCanvas network={NETWORK} state={STATE} onSelectIntersection={onSelect} />);
    expect(screen.getByText('J1')).toBeInTheDocument();
    expect(screen.getByText(/AMB-0001/)).toBeInTheDocument();
    const node = screen.getByRole('button', { name: /J1 Central Junction, signal GREEN, queue 2/i });
    fireEvent.keyDown(node, { key: 'Enter' });
    expect(onSelect).toHaveBeenCalledWith(1);
  });

  it('enables only legal lifecycle actions for a RUNNING run', () => {
    const onAction = vi.fn();
    renderWithProviders(
      <SimulationControls status="RUNNING" simTimeMs={5000} speed={500} busy={false} onAction={onAction} onSpeedChange={vi.fn()} />,
    );
    expect(screen.getByRole('button', { name: 'Pause simulation' })).toBeEnabled();
    expect(screen.getByRole('button', { name: 'Resume simulation' })).toBeDisabled();
    expect(screen.getByRole('button', { name: 'Start simulation' })).toBeDisabled();
    fireEvent.click(screen.getByRole('button', { name: 'Step one tick' }));
    expect(onAction).toHaveBeenCalledWith('step');
  });
});

describe('ADS Lab OperationPanel', () => {
  it('renders a schema-driven form, executes via backend and steps the trace', async () => {
    const onExecute = vi.fn();
    renderWithProviders(
      <OperationPanel operation={CATALOG[0].topics[0].operations[0]} onExecute={onExecute} busy={false} execution={EXECUTION} />,
    );
    expect(screen.getByLabelText(/values/)).toHaveValue('12, 7, 3, 10, 9');
    fireEvent.click(screen.getByRole('button', { name: /Run algorithm/i }));
    expect(onExecute).toHaveBeenCalledWith({ values: [12, 7, 3, 10, 9], k: 3 });

    expect(await screen.findByText('Execution trace')).toBeInTheDocument();
    fireEvent.click(screen.getByRole('button', { name: 'Last step' }));
    expect(screen.getByText(/Best sum is 26/i)).toBeInTheDocument();
    fireEvent.click(screen.getByRole('button', { name: /First step/i }));
    expect(screen.getByText(/Start the first window/i)).toBeInTheDocument();
    expect(screen.getByText(/Time O\(n\)/)).toBeInTheDocument();
    expect(await screen.findByText(/Guided annotations/i)).toBeInTheDocument();
  });

  it('rejects malformed array input locally', async () => {
    renderWithProviders(
      <OperationPanel operation={CATALOG[0].topics[0].operations[0]} onExecute={vi.fn()} busy={false} />,
    );
    fireEvent.change(screen.getByLabelText(/values/), { target: { value: '1, oops, 3' } });
    fireEvent.click(screen.getByRole('button', { name: /Run algorithm/i }));
    expect(await screen.findByText(/comma-separated list of integers/i)).toBeInTheDocument();
  });
});
