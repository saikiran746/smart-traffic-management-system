import type {
  AdExecution,
  Analytics,
  CatalogModule,
  Comparison,
  EventsPage,
  Health,
  NetworkDefinition,
  RunConfig,
  RunDetails,
  RunSummary,
  Scenario,
  ScenarioDetail,
  SimulationState,
  SourceFile,
  TracePage,
  TransitionsResponse,
} from './types';

export function resolveApiBase(raw: string | undefined): string {
  const value = raw?.trim();
  if (!value) return '/api/v1';
  const base = value.replace(/\/+$/, '');
  if (!base) return '/api/v1';
  // Accept either the backend origin (https://backend.onrender.com) or the
  // full API base (/api/v1 or https://backend.onrender.com/api/v1) so the
  // endpoint paths are never duplicated or missing the /api/v1 prefix.
  return /\/api\/v1$/.test(base) ? base : `${base}/api/v1`;
}

const API_BASE = resolveApiBase(import.meta.env.VITE_API_BASE_URL as string | undefined);

export class ApiRequestError extends Error {
  readonly status: number;
  readonly code: string;
  readonly details: Record<string, unknown>;

  constructor(status: number, code: string, message: string, details: Record<string, unknown>) {
    super(message);
    this.name = 'ApiRequestError';
    this.status = status;
    this.code = code;
    this.details = details;
  }
}

async function request<T>(path: string, init: RequestInit = {}): Promise<T> {
  let response: Response;
  try {
    response = await fetch(`${API_BASE}${path}`, {
      ...init,
      headers: {
        ...(init.body !== undefined ? { 'Content-Type': 'application/json' } : {}),
        ...init.headers,
      },
    });
  } catch (cause) {
    throw new ApiRequestError(
      0,
      'NETWORK_ERROR',
      `Cannot reach the STMS backend at ${API_BASE}. Is it running?`,
      { cause: String(cause) },
    );
  }

  const text = await response.text();
  let payload: unknown = null;
  if (text) {
    try {
      payload = JSON.parse(text) as unknown;
    } catch {
      payload = null;
    }
  }
  if (!response.ok) {
    const error =
      payload !== null && typeof payload === 'object' && 'error' in payload
        ? (payload as { error: { code?: string; message?: string; details?: Record<string, unknown> } }).error
        : {};
    throw new ApiRequestError(
      response.status,
      error.code ?? 'REQUEST_FAILED',
      error.message ?? `Request failed with HTTP ${response.status}`,
      error.details ?? {},
    );
  }
  return payload as T;
}

function query(params: Record<string, string | number | undefined>): string {
  const search = new URLSearchParams();
  for (const [key, value] of Object.entries(params)) {
    if (value !== undefined) search.set(key, String(value));
  }
  const text = search.toString();
  return text ? `?${text}` : '';
}

export const api = {
  health: () => request<Health>('/health'),
  scenarios: () => request<{ items: Scenario[] }>('/scenarios'),
  scenario: (id: number) => request<ScenarioDetail>(`/scenarios/${id}`),
  network: (id: number) => request<NetworkDefinition>(`/scenarios/${id}/network`),

  runs: (limit = 20) => request<{ items: RunSummary[]; limit: number }>(`/simulations${query({ limit })}`),
  run: (id: string) => request<RunDetails>(`/simulations/${encodeURIComponent(id)}`),
  createRun: (config: RunConfig) =>
    request<RunDetails>('/simulations', { method: 'POST', body: JSON.stringify(config) }),
  lifecycle: (id: string, action: 'start' | 'pause' | 'resume' | 'step' | 'stop') =>
    request<RunDetails>(`/simulations/${encodeURIComponent(id)}/${action}`, { method: 'POST' }),
  state: (id: string) => request<SimulationState>(`/simulations/${encodeURIComponent(id)}/state`),
  events: (id: string, afterId = 0, limit = 100) =>
    request<EventsPage>(
      `/simulations/${encodeURIComponent(id)}/events${query({ after_id: afterId, limit })}`,
    ),
  trace: (id: string, afterSequence = 0, limit = 200) =>
    request<TracePage>(
      `/simulations/${encodeURIComponent(id)}/trace${query({ after_sequence: afterSequence, limit })}`,
    ),
  metrics: (id: string) => request<Analytics>(`/simulations/${encodeURIComponent(id)}/metrics`),
  transitions: (id: string) =>
    request<TransitionsResponse>(`/simulations/${encodeURIComponent(id)}/transitions`),
  compare: (ids: string[]) =>
    request<Comparison>(`/simulations/compare${query({ ids: ids.join(',') })}`),

  catalog: () => request<CatalogModule[]>('/ads/catalog'),
  execute: (moduleNumber: number, algorithm: string, input: Record<string, unknown>) =>
    request<AdExecution>('/ads/execute', {
      method: 'POST',
      body: JSON.stringify({ module_number: moduleNumber, algorithm, operation: 'RUN', input }),
    }),
  executions: (limit = 20) =>
    request<{ items: AdExecution[]; count: number; limit: number }>(`/ads/executions${query({ limit })}`),
  adsSource: (algorithm: string, moduleNumber?: number) =>
    request<SourceFile>(
      `/ads/source/${encodeURIComponent(algorithm)}${query({ module_number: moduleNumber })}`,
    ),

  sources: () => request<{ items: SourceFile[]; count: number }>('/sources'),
  source: (id: string) => request<SourceFile>(`/sources/${id}`),
};

export function errorMessage(error: unknown): string {
  if (error instanceof ApiRequestError) return error.message;
  if (error instanceof Error) return error.message;
  return 'An unexpected error occurred';
}
