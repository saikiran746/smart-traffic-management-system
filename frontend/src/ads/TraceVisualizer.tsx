import type { ReactNode } from 'react';
import clsx from 'clsx';
import type { AdExecution, AdTraceStep } from '../api/types';

type RecordLike = Record<string, unknown>;

function isRecord(value: unknown): value is RecordLike {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function isPrimitiveArray(value: unknown): value is (number | string | boolean | null)[] {
  return Array.isArray(value) && value.every((item) => item === null || ['number', 'string', 'boolean'].includes(typeof item));
}

function labelOf(key: string): string {
  return key.replace(/_/g, ' ').replace(/\b\w/g, (char) => char.toUpperCase());
}

function formatValue(value: unknown): string {
  if (typeof value === 'string') return value;
  if (value === null || value === undefined) return 'null';
  if (typeof value === 'object') return JSON.stringify(value);
  return String(value);
}

function ArrayStrip({
  label,
  values,
  activeIndices = [],
}: {
  label: string;
  values: unknown[];
  activeIndices?: number[];
}) {
  return (
    <div>
      <div className="small muted" style={{ marginBottom: 5 }}>{label}</div>
      <div className="row" style={{ gap: 2 }}>
        {values.length === 0 && <span className="small faint">[empty]</span>}
        {values.map((value, index) => {
          const isObject = isRecord(value);
          const text = isObject
            ? `${value.code ?? value.key ?? formatValue(value)}${value.priority !== undefined ? ` p${value.priority}` : ''}`
            : formatValue(value);
          return (
            <span
              key={index}
              className={clsx('array-cell', activeIndices.includes(index) && 'active')}
              title={formatValue(value)}
            >
              {text}
            </span>
          );
        })}
      </div>
    </div>
  );
}

function BucketView({ buckets }: { buckets: unknown[] }) {
  return (
    <div>
      <div className="small muted" style={{ marginBottom: 5 }}>Hash buckets (separate chaining)</div>
      <div className="stack" style={{ gap: 4 }}>
        {buckets.slice(0, 24).map((bucket, index) => {
          const item = isRecord(bucket) ? bucket : {};
          const entries = Array.isArray(item.entries) ? item.entries : [];
          return (
            <div className="row small" key={index} style={{ gap: 8 }}>
              <span className="mono faint" style={{ width: 28 }}>[{formatValue(item.index ?? index)}]</span>
              {entries.length === 0 ? (
                <span className="faint">∅</span>
              ) : (
                entries.map((entry, position) => (
                  <span className="array-cell" key={position}>
                    {isRecord(entry) ? `${entry.key}→${entry.value}` : formatValue(entry)}
                  </span>
                ))
              )}
            </div>
          );
        })}
      </div>
    </div>
  );
}

function SlotView({ slots }: { slots: unknown[] }) {
  return (
    <div>
      <div className="small muted" style={{ marginBottom: 5 }}>Open-addressed slots</div>
      <div className="stack" style={{ gap: 4 }}>
        {slots.slice(0, 24).map((slot, index) => {
          const item = isRecord(slot) ? slot : {};
          const state = String(item.state ?? 'EMPTY');
          const cls = state === 'TOMBSTONE' ? 'tombstone' : state === 'EMPTY' ? 'empty' : '';
          return (
            <div className="row small" key={index} style={{ gap: 8 }}>
              <span className="mono faint" style={{ width: 28 }}>[{formatValue(item.index ?? index)}]</span>
              <span className={clsx('array-cell', cls)}>
                {state === 'OCCUPIED' ? `${item.key}→${item.value}` : state}
              </span>
            </div>
          );
        })}
      </div>
    </div>
  );
}

function TreeLevels({ tree }: { tree: unknown }) {
  const levels: RecordLike[][] = [];
  function walk(node: unknown, depth: number) {
    if (!isRecord(node) || node.value === undefined || node.value === null) return;
    if (!levels[depth]) levels[depth] = [];
    levels[depth].push(node);
    walk(node.left, depth + 1);
    walk(node.right, depth + 1);
  }
  walk(tree, 0);
  if (levels.length === 0) return <span className="small faint">[empty tree]</span>;

  return (
    <div>
      <div className="small muted" style={{ marginBottom: 5 }}>Tree state (levels)</div>
      {levels.map((level, depth) => (
        <div className="tree-level" key={depth}>
          {level.map((node, index) => {
            const color = String(node.color ?? '').toUpperCase();
            return (
              <div
                key={index}
                className={clsx('tree-node', color === 'RED' && 'red', color === 'BLACK' && 'black')}
                title={`value=${node.value}${node.height !== undefined ? ` height=${node.height}` : ''}${node.bf !== undefined ? ` bf=${node.bf}` : ''}${color ? ` color=${color}` : ''}`}
              >
                {String(node.value)}
                {(node.bf !== undefined || node.height !== undefined) && (
                  <span className="faint" style={{ fontSize: 8, display: 'block', lineHeight: 1 }}>
                    {node.bf !== undefined ? `bf${node.bf}` : `h${node.height}`}
                  </span>
                )}
              </div>
            );
          })}
        </div>
      ))}
    </div>
  );
}

function HeapArray({ heap }: { heap: unknown[] }) {
  return (
    <div className="stack" style={{ gap: 8 }}>
      <ArrayStrip label="Heap array (parent i, children 2i+1 / 2i+2)" values={heap} />
      <div className="small faint">
        Root: <span className="mono text-cyan">{heap.length ? formatValue(heap[0]) : 'empty'}</span> · size {heap.length}
      </div>
    </div>
  );
}

function SummaryFields({ data, skip }: { data: RecordLike; skip: Set<string> }) {
  const entries = Object.entries(data).filter(
    ([key, value]) =>
      !skip.has(key) &&
      !isRecord(value) &&
      (!Array.isArray(value) || value.length <= 12),
  );
  if (entries.length === 0) return null;
  return (
    <div className="row small" style={{ gap: 8 }}>
      {entries.map(([key, value]) => (
        <div className="badge" key={key}>
          {labelOf(key)}: <span className="mono">{formatValue(value)}</span>
        </div>
      ))}
    </div>
  );
}

export default function TraceVisualizer({
  step,
  output,
}: {
  step?: AdTraceStep;
  output?: AdExecution['output'];
}) {
  const source: RecordLike = step ? { ...output, ...step } : { ...output };
  const skip = new Set<string>([
    'sequence', 'action', 'explanation', 'operation', 'initial_values', 'input', 'requests',
    'initial_heap', 'heap_states', 'states', 'nodes', 'entries', 'tokens', 'avl', 'rb',
  ]);

  const visual: ReactNode[] = [];
  if (Array.isArray(source.buckets)) visual.push(<BucketView key="buckets" buckets={source.buckets} />);
  if (Array.isArray(source.slots)) visual.push(<SlotView key="slots" slots={source.slots} />);
  if (isRecord(source.tree)) visual.push(<TreeLevels key="tree" tree={source.tree} />);
  if (isRecord(source.avl) && isRecord(source.avl.tree)) visual.push(<TreeLevels key="avl-tree" tree={source.avl.tree} />);
  if (isRecord(source.rb) && isRecord(source.rb.tree)) visual.push(<TreeLevels key="rb-tree" tree={source.rb.tree} />);
  if (Array.isArray(source.heap)) visual.push(<HeapArray key="heap" heap={source.heap} />);
  if (Array.isArray(source.queue)) visual.push(<ArrayStrip key="queue" label="Queue (front → back)" values={source.queue} />);

  for (const key of ['array', 'list', 'stack', 'stack_indices', 'stack_values', 'values', 'sorted', 'preorder', 'inorder', 'postorder', 'level_order', 'flattened', 'merged', 'extracted', 'intersection', 'subarray', 'window_values', 'served', 'sorted_codes']) {
    if (Array.isArray(source[key])) {
      const activeIndices: number[] = [];
      if (typeof source.window_start === 'number' && typeof source.window_end === 'number') {
        for (let i = source.window_start; i <= source.window_end; ++i) activeIndices.push(i);
      }
      if (typeof source.active_index === 'number') activeIndices.push(source.active_index);
      visual.push(
        <ArrayStrip
          key={key}
          label={labelOf(key)}
          values={source[key] as unknown[]}
          activeIndices={activeIndices}
        />,
      );
    }
  }

  // Pretty JSON for structured outputs that have no dedicated strip.
  const structured = Object.entries(source).find(
    ([key, value]) =>
      !skip.has(key) &&
      (isRecord(value) || (Array.isArray(value) && !isPrimitiveArray(value) && value.length > 12)),
  );
  if (structured && visual.length < 2) {
    visual.push(
      <pre className="code-block" key="json" style={{ maxHeight: 220 }}>
        {JSON.stringify(structured[1], null, 2)}
      </pre>,
    );
  }

  return (
    <div className="stack" style={{ gap: 12 }}>
      <h3 className="card-title">Visualisation</h3>
      {visual.length > 0 ? visual : <p className="small muted">No visual state for this step; read the explanation above.</p>}
      <SummaryFields data={source} skip={new Set([...skip, ...visual.map((_, index) => String(index))])} />
    </div>
  );
}
