import type { IntersectionView } from '../api/types';
import { formatMs } from '../lib/format';
import { SignalBadge } from './Badges';
import { EmptyState } from './States';

export default function IntersectionInspector({ intersection }: { intersection: IntersectionView | null }) {
  if (!intersection) {
    return <EmptyState title="Select an intersection">Click a junction on the network to inspect its signals and queues.</EmptyState>;
  }
  const approaches = ['N', 'S', 'E', 'W'];
  const maxQueue = Math.max(1, ...approaches.map((approach) => intersection.approach_queues[approach] ?? 0));

  return (
    <div className="stack" style={{ gap: 14 }}>
      <div className="spread">
        <div>
          <h3>{intersection.code} · {intersection.name}</h3>
          <div className="small faint">{intersection.zone_name}</div>
        </div>
        <SignalBadge state={intersection.signal_state} />
      </div>

      <div className="small">
        <div className="spread"><span className="muted">Active phase</span><strong>{intersection.active_phase_name || '-'}</strong></div>
        <div className="spread"><span className="muted">Phase elapsed</span><span className="mono">{formatMs(intersection.phase_elapsed_ms)}</span></div>
        <div className="spread"><span className="muted">Queued vehicles</span><strong>{intersection.queued_vehicle_count}</strong></div>
        <div className="spread"><span className="muted">Emergency requests</span><strong className={intersection.emergency_request_count ? 'text-red' : ''}>{intersection.emergency_request_count}</strong></div>
      </div>

      <div>
        <h4 className="small muted" style={{ marginBottom: 8 }}>Approach queues</h4>
        <div className="stack" style={{ gap: 6 }}>
          {approaches.map((approach) => {
            const count = intersection.approach_queues[approach] ?? 0;
            return (
              <div key={approach}>
                <div className="spread small">
                  <span>{approach}</span>
                  <span className="mono">{count}</span>
                </div>
                <div className="queue-bar" aria-label={`Approach ${approach}: ${count} queued`}>
                  <span style={{ width: `${(count / maxQueue) * 100}%` }} />
                </div>
              </div>
            );
          })}
        </div>
      </div>

      <div>
        <h4 className="small muted" style={{ marginBottom: 8 }}>Signal phases</h4>
        <table>
          <thead>
            <tr><th>Phase</th><th>State</th><th className="number">Queued</th></tr>
          </thead>
          <tbody>
            {intersection.phases.map((phase) => (
              <tr key={phase.id}>
                <td>{phase.name}</td>
                <td><SignalBadge state={phase.state} /></td>
                <td className="number">{phase.queued_vehicle_count}</td>
              </tr>
            ))}
          </tbody>
        </table>
      </div>
    </div>
  );
}
