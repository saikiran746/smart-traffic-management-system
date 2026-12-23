import { useMemo, useState } from 'react';
import type { FormEvent } from 'react';
import { useQuery } from '@tanstack/react-query';
import { Play, RotateCcw } from 'lucide-react';
import { api, errorMessage } from '../api/client';
import type { AdExecution, CatalogField, CatalogOperation } from '../api/types';
import ExecutionStepper from './ExecutionStepper';
import TraceVisualizer from './TraceVisualizer';
import ComplexityPanel from './ComplexityPanel';
import CodeViewer from './CodeViewer';

function initialText(field: CatalogField, sample: Record<string, unknown>): string {
  const value = sample[field.name] ?? field.default;
  if (value === undefined || value === null) return '';
  if (field.type === 'int[]') return Array.isArray(value) ? value.join(', ') : String(value);
  if (field.type === 'json') return JSON.stringify(value, null, 2);
  return String(value);
}

function parseFields(
  fields: CatalogField[],
  values: Record<string, string>,
): { input?: Record<string, unknown>; error?: string } {
  const input: Record<string, unknown> = {};
  for (const field of fields) {
    const raw = (values[field.name] ?? '').trim();
    if (raw === '') {
      if (field.required) return { error: `${field.name} is required` };
      if (field.type === 'int[]') input[field.name] = [];
      continue;
    }
    if (field.type === 'int') {
      if (!/^-?\d+$/.test(raw)) return { error: `${field.name} must be an integer` };
      const number = Number(raw);
      if (!Number.isSafeInteger(number)) return { error: `${field.name} is out of range` };
      input[field.name] = number;
    } else if (field.type === 'number') {
      const number = Number(raw);
      if (!Number.isFinite(number)) return { error: `${field.name} must be a number` };
      input[field.name] = number;
    } else if (field.type === 'int[]') {
      const parts = raw.split(',').map((part) => part.trim()).filter(Boolean);
      const numbers: number[] = [];
      for (const part of parts) {
        if (!/^-?\d+$/.test(part)) return { error: `${field.name} must be a comma-separated list of integers` };
        numbers.push(Number(part));
      }
      input[field.name] = numbers;
    } else if (field.type === 'json') {
      try {
        const parsed: unknown = JSON.parse(raw);
        if (typeof parsed !== 'object' || parsed === null) {
          return { error: `${field.name} must be a JSON array or object` };
        }
        input[field.name] = parsed;
      } catch {
        return { error: `${field.name} is not valid JSON` };
      }
    } else {
      input[field.name] = raw;
    }
  }
  return { input };
}

export default function OperationPanel({
  operation,
  onExecute,
  busy,
  error,
  execution,
}: {
  operation: CatalogOperation;
  onExecute: (input: Record<string, unknown>) => void;
  busy: boolean;
  error?: unknown;
  execution?: AdExecution;
}) {
  const fields = operation.input_schema.fields;
  const sample = operation.sample_input ?? {};
  const [values, setValues] = useState<Record<string, string>>(() =>
    Object.fromEntries(fields.map((field) => [field.name, initialText(field, sample)])),
  );
  const [formError, setFormError] = useState<string | undefined>();
  const [stepIndex, setStepIndex] = useState(0);

  const sourceQuery = useQuery({
    queryKey: ['ads-source', operation.algorithm, operation.module_number],
    queryFn: () => api.adsSource(operation.algorithm, operation.module_number),
    enabled: !!execution,
  });

  const activeStep = useMemo(
    () => execution?.trace[Math.min(stepIndex, Math.max(0, (execution?.trace.length ?? 1) - 1))],
    [execution, stepIndex],
  );

  function reset() {
    setValues(Object.fromEntries(fields.map((field) => [field.name, initialText(field, sample)])));
    setFormError(undefined);
  }

  function submit(event: FormEvent) {
    event.preventDefault();
    const parsed = parseFields(fields, values);
    if (parsed.error || !parsed.input) {
      setFormError(parsed.error ?? 'Invalid input');
      return;
    }
    setFormError(undefined);
    setStepIndex(0);
    onExecute(parsed.input);
  }

  return (
    <div className="stack">
      <div className="card">
        <div className="card-header">
          <div>
            <div className="small text-violet mono">{operation.algorithm}</div>
            <h2 className="card-title">{operation.label}</h2>
          </div>
          <button type="button" className="btn" onClick={reset} aria-label="Reset to sample input">
            <RotateCcw size={14} aria-hidden /> Sample input
          </button>
        </div>
        <p className="small muted" style={{ marginBottom: 14 }}>{operation.description}</p>

        <form onSubmit={submit} noValidate>
          <div className="form-grid">
            {fields.map((field) => (
              <div
                className="field"
                key={field.name}
                style={field.type === 'json' ? { gridColumn: '1 / -1' } : undefined}
              >
                <label htmlFor={`ad-${operation.algorithm}-${field.name}`}>
                  {field.name} <span className="mono faint">({field.type}{field.required ? ', required' : ''})</span>
                </label>
                {field.type === 'json' ? (
                  <textarea
                    id={`ad-${operation.algorithm}-${field.name}`}
                    className="textarea"
                    value={values[field.name] ?? ''}
                    onChange={(event) => setValues((current) => ({ ...current, [field.name]: event.target.value }))}
                    rows={4}
                  />
                ) : (
                  <input
                    id={`ad-${operation.algorithm}-${field.name}`}
                    className="input"
                    type={field.type === 'int' || field.type === 'number' ? 'number' : 'text'}
                    value={values[field.name] ?? ''}
                    onChange={(event) => setValues((current) => ({ ...current, [field.name]: event.target.value }))}
                    aria-describedby={`help-${operation.algorithm}-${field.name}`}
                  />
                )}
                <span className="field-help" id={`help-${operation.algorithm}-${field.name}`}>
                  {field.description}
                </span>
              </div>
            ))}
          </div>

          {Boolean(formError || error) && (
            <div className="notice notice-error" role="alert">
              {formError ?? errorMessage(error)}
            </div>
          )}
          <div className="form-actions">
            <button type="submit" className="btn btn-primary btn-lg" disabled={busy}>
              <Play size={14} aria-hidden /> {busy ? 'Running…' : 'Run algorithm'}
            </button>
          </div>
        </form>
      </div>

      {execution && (
        <div className="grid grid-2" style={{ alignItems: 'start' }}>
          <div className="card stack" style={{ gap: 12 }}>
            <div className="spread">
              <h3 className="card-title">Execution trace</h3>
              <span className="small faint mono">{execution.execution_id} · {execution.elapsed_us} µs</span>
            </div>
            <ExecutionStepper
              trace={execution.trace}
              index={Math.min(stepIndex, execution.trace.length - 1)}
              onIndexChange={setStepIndex}
            />
            <TraceVisualizer step={activeStep} output={execution.output} />
            <details>
              <summary className="small muted" style={{ cursor: 'pointer' }}>Raw output JSON</summary>
              <pre className="code-block" style={{ maxHeight: 240, marginTop: 8 }}>
                {JSON.stringify(execution.output, null, 2)}
              </pre>
            </details>
          </div>
          <div className="stack">
            <ComplexityPanel complexity={execution.complexity} />
            <div className="card">
              <CodeViewer
                source={sourceQuery.data}
                loading={sourceQuery.isLoading}
                error={sourceQuery.isError}
                onRetry={() => sourceQuery.refetch()}
              />
            </div>
          </div>
        </div>
      )}
    </div>
  );
}
