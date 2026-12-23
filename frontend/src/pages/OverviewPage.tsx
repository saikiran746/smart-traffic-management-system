import { Link } from 'react-router-dom';
import { useQuery } from '@tanstack/react-query';
import { ArrowRight, ShieldCheck, TrafficCone } from 'lucide-react';
import { api } from '../api/client';
import PageHeader from '../components/PageHeader';
import { MetricCard } from '../components/Badges';
import NetworkCanvas from '../components/NetworkCanvas';
import { StrategyCard } from '../components/ScenarioCard';
import { ErrorState, LoadingState } from '../components/States';
import { STRATEGIES } from '../lib/labels';
import { formatMs, formatNumber } from '../lib/format';

export default function OverviewPage() {
  const scenarios = useQuery({ queryKey: ['scenarios'], queryFn: api.scenarios });
  const network = useQuery({
    queryKey: ['network', 1],
    queryFn: () => api.network(1),
    enabled: !!scenarios.data?.items.some((item) => item.id === 1),
  });
  const runs = useQuery({ queryKey: ['runs', 5], queryFn: () => api.runs(5) });
  const latest = runs.data?.items[0];

  return (
    <>
      <PageHeader
        eyebrow="Simulation-only workbench"
        title="Smart Traffic Management System"
        description="A deterministic traffic simulation lab for comparing signal strategies, exploring the underlying algorithms and visualising real backend state."
        actions={
          <Link to="/simulator" className="btn btn-primary btn-lg">
            Open Simulator <ArrowRight size={15} aria-hidden />
          </Link>
        }
      />

      <div className="notice notice-info safety-note" style={{ marginBottom: 20 }}>
        <ShieldCheck size={18} aria-hidden style={{ flexShrink: 0 }} />
        <span>
          <strong>Simulation only.</strong> STMS never controls real traffic signals, never reads live
          sensors and never compiles user-supplied C++ code. All results are reproducible from a seed.
        </span>
      </div>

      <div className="grid grid-3" style={{ marginBottom: 20 }}>
        {STRATEGIES.map((strategy, index) => (
          <StrategyCard
            key={strategy.value}
            title={strategy.label}
            description={strategy.description}
            tone={['badge-blue', 'badge-cyan', 'badge-red'][index]}
          />
        ))}
      </div>

      <div className="grid grid-2">
        <div className="card">
          <div className="card-header">
            <h2 className="card-title">Seed network preview</h2>
            <span className="small faint">{scenarios.data?.items[0]?.name ?? 'Loading…'}</span>
          </div>
          {network.isLoading ? (
            <LoadingState label="Loading network…" />
          ) : network.isError ? (
            <ErrorState error={network.error} onRetry={() => network.refetch()} />
          ) : (
            <NetworkCanvas network={network.data ?? null} state={null} />
          )}
          <div className="row" style={{ marginTop: 12 }}>
            <Link to="/scenarios" className="btn">Configure a run</Link>
            <Link to="/code-explorer" className="btn btn-ghost">Explore engine integration</Link>
          </div>
        </div>

        <div className="stack">
          <div className="grid grid-2">
            <MetricCard
              label="Latest run"
              value={latest ? formatMs(latest.sim_time_ms) : '—'}
              hint={latest ? `${latest.name} · ${latest.status}` : 'No simulation runs yet'}
              tone="cyan"
            />
            <MetricCard
              label="Total vehicles"
              value={latest ? formatNumber(latest.metrics.total_vehicles, 0) : '—'}
              hint={latest ? `${latest.metrics.completed_vehicles} completed` : 'Create a run to begin'}
              tone="green"
            />
            <MetricCard
              label="Average wait"
              value={latest ? `${formatNumber(latest.metrics.average_wait_ms, 0)} ms` : '—'}
              hint="Across vehicles that waited"
              tone="violet"
            />
            <MetricCard
              label="Congestion index"
              value={latest ? formatNumber(latest.metrics.congestion_score, 1) : '—'}
              hint="0–100 simulation index"
              tone="amber"
            />
          </div>
          <div className="card stack" style={{ gap: 8 }}>
            <h2 className="card-title">Where to next</h2>
            <p className="small muted" style={{ margin: 0 }}>
              Pick a scenario and strategy, step the deterministic engine tick by tick, then compare strategies
              on the same seed. The ADS Lab runs allow-listed C++ algorithms with step-by-step traces.
            </p>
            <div className="row">
              <Link to="/dashboard" className="btn">Dashboard</Link>
              <Link to="/ads-lab" className="btn">ADS Lab</Link>
              <Link to="/compare" className="btn">Compare runs</Link>
            </div>
          </div>
        </div>
      </div>
      <div className="small faint row" style={{ marginTop: 22 }}>
        <TrafficCone size={14} aria-hidden /> Educational simulation · fixed tick engine · SQLite persistence
      </div>
    </>
  );
}
