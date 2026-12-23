import { Link, useParams } from 'react-router-dom';
import { useQuery } from '@tanstack/react-query';
import { api } from '../api/client';
import PageHeader from '../components/PageHeader';
import { MetricCard, StatusBadge, StrategyBadge } from '../components/Badges';
import { EmptyState, ErrorState, LoadingState } from '../components/States';
import MetricChart from '../components/MetricChart';
import { formatMs, formatNumber, humanize } from '../lib/format';

export default function AnalyticsPage() {
  const { runId: paramRunId } = useParams();
  const runs = useQuery({ queryKey: ['runs', 20], queryFn: () => api.runs(20), enabled: !paramRunId });
  const runId = paramRunId ?? runs.data?.items[0]?.id;

  const metrics = useQuery({
    queryKey: ['metrics', runId],
    queryFn: () => api.metrics(runId as string),
    enabled: !!runId,
  });
  const transitions = useQuery({
    queryKey: ['transitions', runId],
    queryFn: () => api.transitions(runId as string),
    enabled: !!runId,
  });

  if (!runId) {
    return (
      <>
        <PageHeader title="Analytics" description="Time-series metrics, per-intersection statistics and signal decision history." />
        <EmptyState title="No run selected"><Link to="/dashboard">Choose a run</Link> from the dashboard.</EmptyState>
      </>
    );
  }
  if (metrics.isLoading) return <LoadingState label="Loading analytics…" />;
  if (metrics.isError) return <ErrorState error={metrics.error} onRetry={() => metrics.refetch()} />;
  const data = metrics.data;
  if (!data) return <EmptyState title="Analytics unavailable" />;
  const current = data.current;

  return (
    <>
      <PageHeader
        eyebrow="Analytics"
        title="Run analytics"
        description="Charts and tables are built from persisted metric samples. The congestion index is a bounded 0–100 simulation measure, not a real-world reading."
        actions={
          <div className="row">
            <StatusBadge status={data.status} />
            <StrategyBadge strategy={data.strategy} />
            <Link to={`/simulator/${runId}`} className="btn">Open simulator</Link>
          </div>
        }
      />

      <div className="grid grid-4" style={{ marginBottom: 18 }}>
        <MetricCard label="Total vehicles" value={formatNumber(current.total_vehicles, 0)} hint={`${current.completed_vehicles} completed`} tone="cyan" />
        <MetricCard label="Average wait" value={`${formatNumber(current.average_wait_ms, 0)} ms`} tone="violet" />
        <MetricCard label="Throughput" value={`${formatNumber(current.throughput_per_minute, 1)}/min`} tone="green" />
        <MetricCard label="Congestion score" value={formatNumber(current.congestion_score, 1)} hint="0–100 index" tone="amber" />
      </div>

      <div className="card" style={{ marginBottom: 18 }}>
        <div className="card-header">
          <h2 className="card-title">Time-series metrics</h2>
          <span className="small faint">{data.series.length} one-second sample(s) · {formatMs(data.sim_time_ms)} simulated</span>
        </div>
        <MetricChart series={data.series} />
      </div>

      <div className="grid grid-2" style={{ alignItems: 'start' }}>
        <div className="card">
          <div className="card-header"><h2 className="card-title">Per-intersection metrics</h2></div>
          {data.intersections.length === 0 ? (
            <EmptyState title="No intersection samples yet" />
          ) : (
            <div className="table-wrap">
              <table>
                <thead>
                  <tr>
                    <th scope="col">Junction</th>
                    <th scope="col" className="number">Vehicles</th>
                    <th scope="col" className="number">Queued</th>
                    <th scope="col" className="number">Avg wait</th>
                    <th scope="col" className="number">Max queue</th>
                    <th scope="col" className="number">Throughput</th>
                    <th scope="col" className="number">Congestion</th>
                  </tr>
                </thead>
                <tbody>
                  {data.intersections.map((row) => (
                    <tr key={row.intersection_id}>
                      <td><strong>{row.code}</strong> <span className="faint">{row.name}</span></td>
                      <td className="number">{row.vehicle_count}</td>
                      <td className="number">{row.queued_count}</td>
                      <td className="number">{formatNumber(row.average_wait_ms, 0)} ms</td>
                      <td className="number">{row.max_queue_length}</td>
                      <td className="number">{row.throughput_count}</td>
                      <td className="number">{formatNumber(row.congestion_score, 1)}</td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </div>
          )}
        </div>

        <div className="stack">
          <div className="card">
            <div className="card-header">
              <h2 className="card-title">Signal transitions</h2>
              <span className="small faint">{transitions.data?.items.length ?? 0} recorded</span>
            </div>
            {transitions.isLoading && <LoadingState label="Loading transitions…" />}
            {transitions.isError && <ErrorState error={transitions.error} onRetry={() => transitions.refetch()} />}
            {transitions.data && transitions.data.items.length === 0 && (
              <EmptyState title="No transitions yet">Advance the simulation past the first green interval.</EmptyState>
            )}
            {transitions.data && transitions.data.items.length > 0 && (
              <div className="timeline">
                {[...transitions.data.items].reverse().slice(0, 40).map((item) => (
                  <div className="timeline-item" key={item.event_id}>
                    <span className="timeline-time">{formatMs(item.sim_time_ms)}</span>
                    <span>
                      <strong>{item.intersection_code}</strong> {humanize(item.from_state)} → {humanize(item.to_state)}
                      <span className="faint"> · {humanize(item.reason_code)}</span>
                    </span>
                    <span className={`badge ${item.legal ? 'badge-green' : 'badge-red'}`}>
                      {item.legal ? 'Legal' : 'Invalid'}
                    </span>
                  </div>
                ))}
              </div>
            )}
          </div>

          <div className="card">
            <div className="card-header"><h2 className="card-title">Metric definitions</h2></div>
            <dl className="small" style={{ margin: 0 }}>
              {Object.entries(data.definitions).map(([key, description]) => (
                <div key={key} style={{ marginBottom: 8 }}>
                  <dt className="mono text-cyan">{key}</dt>
                  <dd className="muted" style={{ margin: '2px 0 0' }}>{description}</dd>
                </div>
              ))}
            </dl>
          </div>
        </div>
      </div>
    </>
  );
}
