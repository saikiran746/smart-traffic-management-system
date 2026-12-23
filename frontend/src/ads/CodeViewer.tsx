import type { SourceFile } from '../api/types';
import { ErrorState, LoadingState } from '../components/States';

export default function CodeViewer({
  source,
  loading,
  error,
  onRetry,
}: {
  source?: SourceFile;
  loading?: boolean;
  error?: unknown;
  onRetry?: () => void;
}) {
  if (loading) return <LoadingState label="Loading curated source…" />;
  if (error) return <ErrorState error={error} onRetry={onRetry} />;
  if (!source || !source.code) return <div className="state-box">No curated source available.</div>;

  const lines = source.code.replace(/\r\n/g, '\n').split('\n');
  const highlight = source.highlight_line ?? 0;
  const annotatedLines = new Map(source.annotations.map((item) => [item.line, item.note]));

  return (
    <div className="stack" style={{ gap: 12 }}>
      <div className="spread">
        <div>
          <h3 className="card-title">{source.title ?? source.id}</h3>
          <div className="small faint mono">{source.path ?? source.id} · {lines.length} lines · read-only</div>
        </div>
        {source.module_number > 0 && <span className="badge badge-blue">Module {source.module_number}</span>}
      </div>
      {source.summary && <p className="small muted" style={{ margin: 0 }}>{source.summary}</p>}

      <pre className="code-block" aria-label={`C++ source ${source.id}`}>
        <code>
          {lines.map((line, index) => {
            const number = index + 1;
            return (
              <span
                key={number}
                className={`code-line${number === highlight ? ' highlight' : ''}`}
              >
                <span className="code-line-mark">{number}</span>{line || ' '}
              </span>
            );
          })}
        </code>
      </pre>

      {source.annotations.length > 0 && (
        <div>
          <h4 className="small muted" style={{ marginBottom: 8 }}>Guided annotations</h4>
          <div className="stack" style={{ gap: 6 }}>
            {source.annotations.map((annotation, index) => (
              <div className="notice small" key={`${annotation.line}-${index}`}>
                <span className="mono text-cyan">L{annotation.line}</span>{' · '}
                <span className="mono faint">{annotation.find}</span>
                <div className="muted" style={{ marginTop: 3 }}>{annotation.note}</div>
              </div>
            ))}
            {annotatedLines.size === 0 && <span className="small faint">No annotation notes.</span>}
          </div>
        </div>
      )}
    </div>
  );
}
