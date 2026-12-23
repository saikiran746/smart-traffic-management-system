import clsx from 'clsx';
import type { ReactNode } from 'react';
import type { RunStatus, SignalState, SignalStrategy } from '../api/types';
import { runStatusLabel, signalLabel, strategyLabel } from '../lib/labels';

export function StatusBadge({ status }: { status: RunStatus }) {
  const tone = {
    RUNNING: 'badge-green',
    CREATED: 'badge-blue',
    PAUSED: 'badge-amber',
    COMPLETED: 'badge-violet',
    STOPPED: 'badge-cyan',
    INTERRUPTED: 'badge-red',
  }[status];
  return (
    <span className={clsx('badge', tone)} aria-label={`Run status ${runStatusLabel(status)}`}>
      <span className="badge-dot" aria-hidden />
      {runStatusLabel(status)}
    </span>
  );
}

export function SignalBadge({ state }: { state: SignalState }) {
  const tone: Record<SignalState, string> = {
    GREEN: 'badge-green',
    YELLOW: 'badge-yellow',
    ALL_RED: 'badge-red',
    RED: 'badge-red',
  };
  return (
    <span className={clsx('badge', tone[state])}>
      <span className="badge-dot" aria-hidden />
      {signalLabel(state)}
    </span>
  );
}

export function StrategyBadge({ strategy }: { strategy: SignalStrategy }) {
  const tone: Record<SignalStrategy, string> = {
    FIXED_TIME: 'badge-blue',
    ADAPTIVE: 'badge-cyan',
    EMERGENCY_PRIORITY: 'badge-red',
  };
  return <span className={clsx('badge', tone[strategy])}>{strategyLabel(strategy)}</span>;
}

interface MetricProps {
  label: string;
  value: ReactNode;
  hint?: string;
  tone?: 'cyan' | 'green' | 'amber' | 'red' | 'violet';
}

export function MetricCard({ label, value, hint, tone }: MetricProps) {
  return (
    <div className="card metric-card">
      <div className="metric-label">{label}</div>
      <div className={clsx('metric-value', tone && `text-${tone}`)}>{value}</div>
      {hint && <div className="metric-hint">{hint}</div>}
    </div>
  );
}
