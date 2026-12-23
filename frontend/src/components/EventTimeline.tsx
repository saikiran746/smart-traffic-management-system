import clsx from 'clsx';
import type { SimulationEvent } from '../api/types';
import { eventTone } from '../lib/labels';
import { formatMs } from '../lib/format';
import { EmptyState } from './States';

const TONE_CLASS: Record<string, string> = {
  signal: 'badge-blue',
  emergency: 'badge-red',
  vehicle: 'badge-cyan',
  metrics: 'badge-violet',
  other: '',
};

export default function EventTimeline({
  events,
  selectedEventId,
  onSelect,
}: {
  events: SimulationEvent[];
  selectedEventId?: number | null;
  onSelect?: (event: SimulationEvent) => void;
}) {
  const ordered = [...events].reverse();
  if (ordered.length === 0) return <EmptyState title="No events yet">Advance the simulation to see signal and vehicle events.</EmptyState>;

  return (
    <div className="timeline" aria-label="Simulation event timeline">
      {ordered.map((event) => {
        const tone = eventTone(event.event_type);
        return (
          <button
            type="button"
            key={event.event_id}
            className={clsx('timeline-item', selectedEventId === event.event_id && 'notice-info')}
            style={{ border: 0, width: '100%', textAlign: 'left' }}
            onClick={() => onSelect?.(event)}
            aria-label={`Event ${event.event_id} at ${formatMs(event.sim_time_ms)}: ${event.summary}`}
          >
            <span className="timeline-time">{formatMs(event.sim_time_ms)}</span>
            <span className="truncate">{event.summary}</span>
            <span className={clsx('badge', TONE_CLASS[tone])}>{event.event_type.replace(/_/g, ' ')}</span>
          </button>
        );
      })}
    </div>
  );
}
