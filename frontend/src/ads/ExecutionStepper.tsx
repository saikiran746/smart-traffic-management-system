import { ChevronLeft, ChevronRight, ChevronsLeft, ChevronsRight } from 'lucide-react';
import type { AdTraceStep } from '../api/types';

export default function ExecutionStepper({
  trace,
  index,
  onIndexChange,
}: {
  trace: AdTraceStep[];
  index: number;
  onIndexChange: (index: number) => void;
}) {
  if (trace.length === 0) return null;
  const current = Math.min(index, trace.length - 1);
  const step = trace[current];

  return (
    <div className="stack" style={{ gap: 10 }}>
      <div className="spread">
        <div className="row">
          <button type="button" className="btn" aria-label="First step" disabled={current === 0} onClick={() => onIndexChange(0)}>
            <ChevronsLeft size={14} aria-hidden />
          </button>
          <button type="button" className="btn" aria-label="Previous step" disabled={current === 0} onClick={() => onIndexChange(current - 1)}>
            <ChevronLeft size={14} aria-hidden />
          </button>
          <button type="button" className="btn" aria-label="Next step" disabled={current === trace.length - 1} onClick={() => onIndexChange(current + 1)}>
            <ChevronRight size={14} aria-hidden />
          </button>
          <button type="button" className="btn" aria-label="Last step" disabled={current === trace.length - 1} onClick={() => onIndexChange(trace.length - 1)}>
            <ChevronsRight size={14} aria-hidden />
          </button>
          <span className="small faint">Step {current + 1} of {trace.length}</span>
        </div>
        <span className="badge badge-cyan">{step.action}</span>
      </div>

      <div className="stepper" role="tablist" aria-label="Trace steps">
        {trace.map((item, position) => (
          <button
            type="button"
            role="tab"
            aria-selected={position === current}
            aria-label={`Step ${position + 1}: ${item.action}`}
            key={item.sequence}
            className={`step-dot${position === current ? ' active' : position < current ? ' past' : ''}`}
            onClick={() => onIndexChange(position)}
          >
            {position + 1}
          </button>
        ))}
      </div>

      <div className="step-card">
        <div className="step-action">{step.action}</div>
        <p className="small" style={{ margin: '4px 0 0' }}>{step.explanation}</p>
      </div>
    </div>
  );
}
