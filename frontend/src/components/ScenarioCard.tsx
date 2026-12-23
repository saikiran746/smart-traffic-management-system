import clsx from 'clsx';
import { ArrowRight, Network } from 'lucide-react';
import { Link } from 'react-router-dom';
import type { Scenario } from '../api/types';

export default function ScenarioCard({ scenario }: { scenario: Scenario }) {
  return (
    <div className="card stack" style={{ gap: 10 }}>
      <div className="spread">
        <div className="row">
          <div className="module-num" aria-hidden><Network size={15} /></div>
          <h3>{scenario.name}</h3>
        </div>
        {scenario.is_default && <span className="badge badge-cyan">Default</span>}
      </div>
      <p className="small muted" style={{ margin: 0 }}>{scenario.description}</p>
      <div className="row small faint">
        <span>{scenario.intersection_count} intersections</span>
        <span>·</span>
        <span>{scenario.road_count} roads</span>
        <span>·</span>
        <span>{scenario.phase_count} phases</span>
      </div>
      <Link
        to={`/scenarios?scenario=${scenario.id}`}
        className="btn btn-primary"
        style={{ alignSelf: 'flex-start' }}
      >
        Configure &amp; run <ArrowRight size={14} aria-hidden />
      </Link>
    </div>
  );
}

export function StrategyCard({
  title,
  description,
  tone,
}: {
  title: string;
  description: string;
  tone: string;
}) {
  return (
    <div className={clsx('card stack', 'strategy-card')} style={{ gap: 8 }}>
      <div className={clsx('badge', tone)}>{title}</div>
      <p className="small muted" style={{ margin: 0 }}>{description}</p>
    </div>
  );
}
