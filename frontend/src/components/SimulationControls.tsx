import { Pause, Play, RotateCcw, SkipForward, Square } from 'lucide-react';
import clsx from 'clsx';
import type { RunStatus } from '../api/types';
import { isActiveRun, runStatusLabel } from '../lib/labels';
import { formatMs } from '../lib/format';

export type LifecycleAction = 'start' | 'pause' | 'resume' | 'step' | 'stop';

interface Props {
  status: RunStatus;
  simTimeMs: number;
  speed: number;
  busy: boolean;
  actionError?: string;
  onAction: (action: LifecycleAction) => void;
  onSpeedChange: (speed: number) => void;
}

export default function SimulationControls({
  status,
  simTimeMs,
  speed,
  busy,
  actionError,
  onAction,
  onSpeedChange,
}: Props) {
  const canStart = status === 'CREATED';
  const canPause = status === 'RUNNING';
  const canResume = status === 'PAUSED';
  const canStep = isActiveRun(status);
  const canStop = isActiveRun(status);

  return (
    <div className="card stack" style={{ gap: 12 }}>
      <div className="card-header" style={{ marginBottom: 0 }}>
        <h2 className="card-title">Controls</h2>
        <span className={clsx('badge', status === 'RUNNING' ? 'badge-green' : 'badge-blue')}>
          {runStatusLabel(status)}
        </span>
      </div>
      <div className="metric-value text-cyan" aria-label="Simulated clock">
        {formatMs(simTimeMs)}
      </div>
      <div className="small faint">Simulated clock · server-authoritative</div>

      <div className="sim-controls">
        <button
          type="button"
          className="btn btn-primary"
          disabled={busy || !canStart}
          onClick={() => onAction('start')}
          aria-label="Start simulation"
        >
          <Play size={14} aria-hidden /> Start
        </button>
        <button
          type="button"
          className="btn"
          disabled={busy || !canPause}
          onClick={() => onAction('pause')}
          aria-label="Pause simulation"
        >
          <Pause size={14} aria-hidden /> Pause
        </button>
        <button
          type="button"
          className="btn"
          disabled={busy || !canResume}
          onClick={() => onAction('resume')}
          aria-label="Resume simulation"
        >
          <RotateCcw size={14} aria-hidden /> Resume
        </button>
        <button
          type="button"
          className="btn"
          disabled={busy || !canStep}
          onClick={() => onAction('step')}
          aria-label="Step one tick"
        >
          <SkipForward size={14} aria-hidden /> Step one tick
        </button>
        <button
          type="button"
          className="btn btn-danger"
          disabled={busy || !canStop}
          onClick={() => onAction('stop')}
          aria-label="Stop simulation"
        >
          <Square size={14} aria-hidden /> Stop
        </button>
      </div>

      <div className="field" style={{ marginBottom: 0 }}>
        <label htmlFor="sim-speed">Auto-run speed</label>
        <select
          id="sim-speed"
          className="select"
          value={speed}
          onChange={(event) => onSpeedChange(Number(event.target.value))}
        >
          <option value={1000}>1 tick / s</option>
          <option value={500}>2 ticks / s</option>
          <option value={200}>5 ticks / s</option>
          <option value={100}>10 ticks / s</option>
        </select>
        <span className="field-help">Changes client step pacing only, never simulation results.</span>
      </div>

      {actionError && <div className="notice notice-error" role="alert">{actionError}</div>}
    </div>
  );
}
