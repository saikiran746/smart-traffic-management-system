import { Link } from 'react-router-dom';
import type { CatalogModule } from '../api/types';

export default function ModuleCard({ module }: { module: CatalogModule }) {
  const topicCount = module.topics.length;
  const operationCount = module.topics.reduce((total, topic) => total + topic.operations.length, 0);
  const firstTopic = module.topics[0]?.slug;

  return (
    <Link to={`/ads-lab/${firstTopic}`} className="card module-card stack" style={{ gap: 10 }}>
      <div className="spread">
        <div className="module-num" aria-hidden>M{module.module_number}</div>
        <span className="badge badge-violet">{operationCount} algorithms</span>
      </div>
      <h3>{module.title}</h3>
      <p className="small muted" style={{ margin: 0, flex: 1 }}>{module.summary}</p>
      <span className="small faint">{topicCount} topic{topicCount === 1 ? '' : 's'} · view module →</span>
    </Link>
  );
}
