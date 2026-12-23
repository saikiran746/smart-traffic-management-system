import { useCallback, useEffect, useRef, useState } from 'react';
import { Link, useParams } from 'react-router-dom';
import { useQuery, useQueryClient } from '@tanstack/react-query';
import { AlertCircle, BarChart3, RefreshCw } from 'lucide-react';
import { api, errorMessage } from '../api/client';
import type { RunDetails, SimulationEvent } from '../api/types';
import PageHeader from '../components/PageHeader';
import { MetricCard, StatusBadge, StrategyBadge } from '../components/Badges';
import { EmptyState, ErrorState, LoadingState } from '../components/States';
import NetworkCanvas from '../components/NetworkCanvas';
import SimulationControls from '../components/SimulationControls';
import type { LifecycleAction } from '../components/SimulationControls';
import EventTimeline from '../components/EventTimeline';
import IntersectionInspector from '../components/IntersectionInspector';
import { formatMs, formatNumber } from '../lib/format';
import { isActiveRun } from '../lib/labels';

export default function SimulatorPage() {
  const { runId: paramRunId } = useParams();
  const queryClient = useQueryClient();
  const runs = useQuery({ queryKey: ['runs', 20], queryFn: () => api.runs(20), enabled: !paramRunId });
  const runId = paramRunId ?? runs.data?.items[0]?.id;

  const [speed, setSpeed] = useState(500);
  const [busy, setBusy] = useState(false);
  const [actionError, setActionError] = useState<string | undefined>();
  const [selectedIntersectionId, setSelectedIntersectionId] = useState<number | null>(null);
  const [selectedEvent, setSelectedEvent] = useState<SimulationEvent | null>(null);
  const [events, setEvents] = useState<SimulationEvent[]>([]);
  const afterIdRef = useRef(0);
  const eventsRunRef = useRef<string | undefined>(undefined);

  const run = useQuery({
    queryKey: ['run', runId],
    queryFn: () => api.run(runId as string),
    enabled: !!runId,
  });
  const state = useQuery({
    queryKey: ['state', runId],
    queryFn: () => api.state(runId as string),
    enabled: !!runId && !!run.data?.state,
    refetchOnMount: false,
  });
  const network = useQuery({
    queryKey: ['network', run.data?.scenario_id],
    queryFn: () => api.network(run.data?.scenario_id ?? 1),
    enabled: !!run.data?.scenario_id,
  });

  const status = run.data?.status;
  const simTimeMs = state.data?.sim_time_ms ?? run.data?.sim_time_ms ?? 0;

  const pollEvents = useCallback(async (id: string) => {
    const page = await api.events(id, afterIdRef.current, 100);
    if (page.items.length > 0) {
      afterIdRef.current = page.next_after_id;
      setEvents((current) => [...current, ...page.items].slice(-200));
    }
  }, []);

  // Incremental event polling with stable after_id, bounded to the last 200.
  useEffect(() => {
    if (!runId) return;
    if (eventsRunRef.current !== runId) {
      eventsRunRef.current = runId;
      afterIdRef.current = 0;
      setEvents([]);
      setSelectedEvent(null);
    }
    void pollEvents(runId).catch((error) => setActionError(errorMessage(error)));
  }, [runId, simTimeMs, pollEvents]);

  useEffect(() => {
    if (!state.data?.intersections.length) return;
    setSelectedIntersectionId((current) =>
      current && state.data?.intersections.some((node) => node.id === current)
        ? current
        : state.data?.intersections[0]?.id ?? null,
    );
  }, [state.data]);

  const applyRunUpdate = (updated: RunDetails) => {
    queryClient.setQueryData(['run', runId], updated);
    if (updated.state) queryClient.setQueryData(['state', runId], updated.state);
    void queryClient.invalidateQueries({ queryKey: ['state', runId] });
    if (runId) void pollEvents(runId).catch(() => {});
    setActionError(undefined);
  };

  const performAction = async (action: LifecycleAction) => {
    if (!runId || busy) return;
    setBusy(true);
    try {
      applyRunUpdate(await api.lifecycle(runId, action));
    } catch (error) {
      // Never imply progress when the request failed; keep last confirmed state.
      setActionError(errorMessage(error));
    } finally {
      setBusy(false);
    }
  };

  // Client-driven auto-run: exactly one runner owns a RUNNING run. It waits
  // for each step to finish before scheduling the next one, and stops on
  // unmount, on a status change, or on any API error.
  useEffect(() => {
    if (!runId || status !== 'RUNNING') return;
    let cancelled = false;
    let timer: ReturnType<typeof setTimeout> | undefined;
    const tick = async () => {
      if (cancelled) return;
      try {
        applyRunUpdate(await api.lifecycle(runId, 'step'));
      } catch (error) {
        if (!cancelled) setActionError(errorMessage(error));
        return;
      }
      if (!cancelled) timer = setTimeout(tick, speed);
    };
    timer = setTimeout(tick, speed);
    return () => {
      cancelled = true;
      if (timer) clearTimeout(timer);
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [runId, status, speed]);

  if (!runId) {
    return (
      <>
        <PageHeader title="Traffic Simulator" description="Visualise a live or recorded simulation run." />
        <EmptyState title="No simulation selected">
          <Link to="/scenarios">Configure a scenario</Link> to start a run.
        </EmptyState>
      </>
    );
  }
  if (runs.isError && !paramRunId) return <ErrorState error={runs.error} onRetry={() => runs.refetch()} />;
  if (run.isLoading) return <LoadingState label="Loading simulation…" />;
  if (run.isError) return <ErrorState error={run.error} onRetry={() => run.refetch()} />;
  if (!run.data) return <EmptyState title="Run not found" />;

  const live = state.data;
  const metrics = live?.metrics ?? run.data.metrics;
  const selectedIntersection =
    live?.intersections.find((node) => node.id === selectedIntersectionId) ?? null;

  return (
    <>
      <PageHeader
        eyebrow="Traffic Simulator"
        title={run.data.name}
        description="Server-authoritative state rendered tick by tick. Signal transitions are enforced by the engine; strategies only choose the next phase at ALL_RED."
        actions={
          <div className="row">
            <StatusBadge status={run.data.status} />
            <StrategyBadge strategy={run.data.strategy} />
            <span className="small faint">{run.data.scenario_name} · seed {run.data.random_seed}</span>
            <button type="button" className="btn" aria-label="Refresh simulation" onClick={() => {
              void run.refetch();
              void state.refetch();
              void pollEvents(runId);
            }}>
              <RefreshCw size={14} aria-hidden /> Refresh
            </button>
          </div>
        }
      />

      <div className="sim-layout">
        <SimulationControls
          status={run.data.status}
          simTimeMs={simTimeMs}
          speed={speed}
          busy={busy}
          actionError={actionError}
          onAction={(action) => void performAction(action)}
          onSpeedChange={setSpeed}
        />

        <div className="stack">
          <div className="card">
            <div className="card-header">
              <h2 className="card-title">Road network</h2>
              <span className="small faint">
                {isActiveRun(run.data.status) ? 'Live state' : 'Last confirmed state'}
              </span>
            </div>
            {network.isLoading && <LoadingState label="Loading network…" />}
            {network.isError && <ErrorState error={network.error} onRetry={() => network.refetch()} />}
            <NetworkCanvas
              network={network.data ?? null}
              state={live ?? null}
              selectedIntersectionId={selectedIntersectionId}
              onSelectIntersection={setSelectedIntersectionId}
            />
          </div>

          <div className="grid grid-4">
            <MetricCard label="Vehicles" value={formatNumber(metrics.total_vehicles, 0)} hint={`${metrics.completed_vehicles} completed`} tone="cyan" />
            <MetricCard label="Avg wait" value={`${formatNumber(metrics.average_wait_ms, 0)} ms`} tone="violet" />
            <MetricCard label="Max queue" value={formatNumber(metrics.max_queue_length, 0)} tone="amber" />
            <MetricCard label="Congestion" value={formatNumber(metrics.congestion_score, 1)} hint="0–100 index" tone="green" />
          </div>

          <div className="card">
            <div className="card-header">
              <h2 className="card-title">Event timeline</h2>
              <span className="small faint">Incremental after_id polling · last {events.length} event(s)</span>
            </div>
            <EventTimeline
              events={events}
              selectedEventId={selectedEvent?.event_id}
              onSelect={setSelectedEvent}
            />
            {selectedEvent && (
              <div className="notice" style={{ marginTop: 12 }}>
                <div className="spread">
                  <strong>{selectedEvent.summary}</strong>
                  <button type="button" className="btn btn-ghost" onClick={() => setSelectedEvent(null)}>Close</button>
                </div>
                <div className="small faint">{selectedEvent.event_type} · t={formatMs(selectedEvent.sim_time_ms)}</div>
                <pre className="code-block" style={{ maxHeight: 140, marginTop: 8 }}>
                  {JSON.stringify(selectedEvent.details, null, 2)}
                </pre>
              </div>
            )}
          </div>
        </div>

        <div className="card sim-inspector">
          <div className="card-header"><h2 className="card-title">Intersection inspector</h2></div>
          {state.isError ? (
            <div className="notice notice-warning">
              <AlertCircle size={14} aria-hidden /> {errorMessage(state.error)}
            </div>
          ) : (
            <IntersectionInspector intersection={selectedIntersection} />
          )}
          <div style={{ marginTop: 14 }}>
            <Link to={`/analytics/${runId}`} className="btn" style={{ width: '100%' }}>
              <BarChart3 size={14} aria-hidden /> Open analytics
            </Link>
          </div>
        </div>
      </div>
    </>
  );
}
