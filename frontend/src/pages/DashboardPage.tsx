import { Link } from 'react-router-dom';
import { useQuery } from '@tanstack/react-query';
import { ArrowRight, FlaskConical, Play, Plus } from 'lucide-react';
import { api } from '../api/client';
import PageHeader from '../components/PageHeader';
import { MetricCard, StatusBadge, StrategyBadge } from '../components/Badges';
import { EmptyState, ErrorState, LoadingState } from '../components/States';
import { formatMs, formatNumber, utcTime } from '../lib/format';

export default function DashboardPage() {
  const runs = useQuery({ queryKey: ['runs', 20], queryFn: () => api.runs(20), refetchInterval: 5000 });
  const items = runs.data?.items ?? [];
  const latest = items[0];

  return (
    <>
      <PageHeader
        eyebrow="Operations dashboard"
        title="Simulation overview"
        description="Current and recent simulation runs persisted in SQLite. Live runs poll the backend; stopped runs retain their final confirmed metrics."
        actions={
          <div className="row">
            <Link to="/scenarios" className="btn btn-primary"><Plus size={14} aria-hidden /> New simulation</Link>
            {latest && <Link to={`/simulator/${latest.id}`} className="btn"><Play size={14} aria-hidden /> Inspect latest</Link>}
            <Link to="/ads-lab" className="btn"><FlaskConical size={14} aria-hidden /> Open ADS Lab</Link>
          </div>
        }
      />

      {runs.isLoading && <LoadingState label="Loading runs…" />}
      {runs.isError && <ErrorState error={runs.error} onRetry={() => runs.refetch()} />}
      {runs.isSuccess && !latest && (
        <EmptyState title="No simulation runs yet">
          <Link to="/scenarios">Create your first simulation</Link> from a seeded scenario.
        </EmptyState>
      )}

      {latest && (
        <div className="stack" style={{ marginBottom: 20 }}>
          <div className="card spread" style={{ flexWrap: 'wrap' }}>
            <div>
              <div className="small faint">Latest run · {utcTime(latest.created_at_utc)} UTC</div>
              <h2>{latest.name}</h2>
              <div className="row" style={{ marginTop: 6 }}>
                <StatusBadge status={latest.status} />
                <StrategyBadge strategy={latest.strategy} />
                <span className="small muted">{latest.scenario_name} · seed {latest.random_seed} · {formatMs(latest.sim_time_ms)}</span>
              </div>
            </div>
            <Link to={`/simulator/${latest.id}`} className="btn btn-primary">
              {latest.status === 'RUNNING' || latest.status === 'PAUSED' ? 'Continue run' : 'Inspect run'}
              <ArrowRight size={14} aria-hidden />
            </Link>
          </div>
          <div className="grid grid-4">
            <MetricCard label="Total vehicles" value={formatNumber(latest.metrics.total_vehicles, 0)} hint={`${latest.metrics.completed_vehicles} completed`} tone="cyan" />
            <MetricCard label="Average wait" value={`${formatNumber(latest.metrics.average_wait_ms, 0)} ms`} hint="Mean queue waiting time" tone="violet" />
            <MetricCard label="Max queue" value={formatNumber(latest.metrics.max_queue_length, 0)} hint="Largest observed approach" tone="amber" />
            <MetricCard label="Throughput" value={`${formatNumber(latest.metrics.throughput_per_minute, 1)}/min`} hint="Completed vehicles / sim minute" tone="green" />
          </div>
        </div>
      )}

      <div className="card">
        <div className="card-header">
          <h2 className="card-title">Recent runs</h2>
          <span className="small faint">{items.length} run(s)</span>
        </div>
        {items.length === 0 ? (
          <EmptyState title="No runs recorded" />
        ) : (
          <div className="table-wrap">
            <table>
              <thead>
                <tr>
                  <th scope="col">Run</th>
                  <th scope="col">Status</th>
                  <th scope="col">Strategy</th>
                  <th scope="col">Scenario / seed</th>
                  <th scope="col" className="number">Sim time</th>
                  <th scope="col" className="number">Vehicles</th>
                  <th scope="col" className="number">Avg wait</th>
                  <th scope="col" className="number">Congestion</th>
                  <th scope="col">Actions</th>
                </tr>
              </thead>
              <tbody>
                {items.map((run) => (
                  <tr key={run.id}>
                    <td><strong>{run.name}</strong><div className="mono faint" style={{ fontSize: 10 }}>{run.id}</div></td>
                    <td><StatusBadge status={run.status} /></td>
                    <td><StrategyBadge strategy={run.strategy} /></td>
                    <td className="small">{run.scenario_name} · <span className="mono">{run.random_seed}</span></td>
                    <td className="number">{formatMs(run.sim_time_ms)}</td>
                    <td className="number">{run.metrics.total_vehicles}</td>
                    <td className="number">{formatNumber(run.metrics.average_wait_ms, 0)} ms</td>
                    <td className="number">{formatNumber(run.metrics.congestion_score, 1)}</td>
                    <td>
                      <div className="row small">
                        <Link to={`/simulator/${run.id}`}>Simulator</Link>
                        <Link to={`/analytics/${run.id}`}>Analytics</Link>
                      </div>
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        )}
      </div>
    </>
  );
}
