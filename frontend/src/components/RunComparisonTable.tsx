import type { Comparison, Metrics } from '../api/types';
import { formatMs, formatNumber } from '../lib/format';
import { StrategyBadge } from './Badges';
import { EmptyState } from './States';

const ROWS: { label: string; render: (run: Comparison['runs'][number]) => string }[] = [
  { label: 'Strategy', render: (run) => run.strategy },
  { label: 'Scenario / seed', render: (run) => `${run.scenario_name} · ${run.random_seed}` },
  { label: 'Simulated time', render: (run) => formatMs(run.sim_time_ms) },
  { label: 'Tick size', render: (run) => `${run.tick_ms} ms` },
  { label: 'Arrival rate', render: (run) => `${formatNumber(run.arrival_rate_per_minute, 0)}/min` },
  { label: 'Total vehicles', render: (run) => formatNumber(run.metrics.total_vehicles, 0) },
  { label: 'Completed', render: (run) => formatNumber(run.metrics.completed_vehicles, 0) },
  { label: 'Average wait', render: (run) => `${formatNumber(run.metrics.average_wait_ms, 0)} ms` },
  { label: 'Throughput', render: (run) => `${formatNumber(run.metrics.throughput_per_minute, 1)}/min` },
  { label: 'Max queue', render: (run) => formatNumber(run.metrics.max_queue_length, 0) },
  { label: 'Congestion score', render: (run) => formatNumber(run.metrics.congestion_score, 1) },
  { label: 'Avg travel time', render: (run) => `${formatNumber(run.metrics.average_travel_time_ms, 0)} ms` },
];

export default function RunComparisonTable({ comparison }: { comparison: Comparison }) {
  if (!comparison.runs.length) {
    return <EmptyState title="Nothing to compare">Select 2-4 runs to see their metrics side by side.</EmptyState>;
  }
  return (
    <div className="stack">
      <div className={clsx('notice', comparison.comparable ? 'notice-info' : 'notice-warning')}>
        <strong>{comparison.comparable ? 'Controlled comparison' : 'Not directly comparable'}</strong>
        <ul style={{ marginBottom: 0 }}>
          {comparison.notes.map((note, index) => <li key={index}>{note}</li>)}
        </ul>
      </div>
      <div className="card table-wrap">
        <table>
          <thead>
            <tr>
              <th scope="col">Metric</th>
              {comparison.runs.map((run) => (
                <th scope="col" key={run.id}>
                  <div className="stack" style={{ gap: 4 }}>
                    <span className="truncate" title={run.name}>{run.name}</span>
                    <StrategyBadge strategy={run.strategy} />
                    <span className="mono faint" style={{ fontSize: 10 }}>{run.id}</span>
                  </div>
                </th>
              ))}
            </tr>
          </thead>
          <tbody>
            {ROWS.map((row) => (
              <tr key={row.label}>
                <th scope="row" style={{ color: 'var(--muted)', textTransform: 'none', letterSpacing: 0 }}>
                  {row.label}
                </th>
                {comparison.runs.map((run) => (
                  <td key={run.id}>{row.render(run)}</td>
                ))}
              </tr>
            ))}
          </tbody>
        </table>
      </div>
    </div>
  );
}

export function metricKeys(): (keyof Metrics)[] {
  return [
    'total_vehicles', 'completed_vehicles', 'average_wait_ms',
    'max_queue_length', 'throughput_per_minute', 'congestion_score',
  ];
}

function clsx(...values: unknown[]): string {
  return values.filter((value) => typeof value === 'string' && value).join(' ');
}
