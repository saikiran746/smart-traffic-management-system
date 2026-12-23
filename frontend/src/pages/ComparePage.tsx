import { useState } from 'react';
import { Link } from 'react-router-dom';
import { useQuery } from '@tanstack/react-query';
import { api } from '../api/client';
import PageHeader from '../components/PageHeader';
import RunComparisonTable from '../components/RunComparisonTable';
import { EmptyState, ErrorState, LoadingState } from '../components/States';
import { StatusBadge, StrategyBadge } from '../components/Badges';
import { formatMs, utcTime } from '../lib/format';

export default function ComparePage() {
  const runs = useQuery({ queryKey: ['runs', 20], queryFn: () => api.runs(20) });
  const [selected, setSelected] = useState<string[]>([]);

  const items = runs.data?.items ?? [];
  const ids = selected.length >= 2 && selected.length <= 4 ? selected : [];
  const comparison = useQuery({
    queryKey: ['compare', ids.join(',')],
    queryFn: () => api.compare(ids),
    enabled: ids.length >= 2,
  });

  function toggle(id: string) {
    setSelected((current) =>
      current.includes(id)
        ? current.filter((item) => item !== id)
        : current.length < 4 ? [...current, id] : current,
    );
  }

  return (
    <>
      <PageHeader
        eyebrow="Compare runs"
        title="Strategy comparison"
        description="Select 2–4 runs to compare on the common metric set. The backend flags differing scenarios, seeds, durations or arrival profiles."
      />

      {runs.isLoading && <LoadingState label="Loading runs…" />}
      {runs.isError && <ErrorState error={runs.error} onRetry={() => runs.refetch()} />}
      {runs.isSuccess && items.length < 2 && (
        <EmptyState title="At least two runs are needed">
          <Link to="/scenarios">Create a second simulation</Link> and step both runs to compare them.
        </EmptyState>
      )}

      {items.length >= 2 && (
        <div className="grid grid-2" style={{ alignItems: 'start' }}>
          <div className="card">
            <div className="card-header">
              <h2 className="card-title">Select runs</h2>
              <span className="small faint">{selected.length}/4</span>
            </div>
            <div className="stack" style={{ gap: 8 }}>
              {items.map((run) => (
                <label
                  key={run.id}
                  className="checkbox-row"
                  style={{
                    padding: '9px 10px', border: '1px solid var(--border)',
                    borderRadius: 8, background: '#0b1627', cursor: 'pointer',
                  }}
                >
                  <input
                    type="checkbox"
                    checked={selected.includes(run.id)}
                    onChange={() => toggle(run.id)}
                    aria-label={`Compare run ${run.name}`}
                  />
                  <div style={{ flex: 1, minWidth: 0 }}>
                    <div className="truncate"><strong>{run.name}</strong></div>
                    <div className="row small faint" style={{ gap: 5 }}>
                      <StatusBadge status={run.status} />
                      <StrategyBadge strategy={run.strategy} />
                      <span>{formatMs(run.sim_time_ms)}</span>
                      <span>· {utcTime(run.created_at_utc)}</span>
                    </div>
                  </div>
                </label>
              ))}
            </div>
          </div>

          <div>
            {selected.length < 2 ? (
              <EmptyState title="Pick two or more runs">Use the checkboxes to choose runs for comparison.</EmptyState>
            ) : comparison.isLoading ? (
              <LoadingState label="Comparing runs…" />
            ) : comparison.isError ? (
              <ErrorState error={comparison.error} onRetry={() => comparison.refetch()} />
            ) : comparison.data ? (
              <RunComparisonTable comparison={comparison.data} />
            ) : null}
          </div>
        </div>
      )}
    </>
  );
}
