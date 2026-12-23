import { useEffect, useState } from 'react';
import { Link, useParams } from 'react-router-dom';
import { useMutation, useQuery, useQueryClient } from '@tanstack/react-query';
import { api, errorMessage } from '../api/client';
import type { AdExecution, CatalogOperation } from '../api/types';
import PageHeader from '../components/PageHeader';
import { EmptyState, ErrorState, LoadingState } from '../components/States';
import ModuleCard from '../ads/ModuleCard';
import OperationPanel from '../ads/OperationPanel';

export default function AdslabPage() {
  const { topic: slug } = useParams();
  const catalog = useQuery({ queryKey: ['ads-catalog'], queryFn: api.catalog });
  const executions = useQuery({ queryKey: ['ads-executions', 8], queryFn: () => api.executions(8) });
  const queryClient = useQueryClient();

  const modules = catalog.data ?? [];
  const selectedModule = modules.find((module) => module.topics.some((topic) => topic.slug === slug));
  const selectedTopic = selectedModule?.topics.find((topic) => topic.slug === slug);

  const [algorithm, setAlgorithm] = useState<string>('');
  const [lastExecution, setLastExecution] = useState<AdExecution | undefined>();

  useEffect(() => {
    if (selectedTopic) setAlgorithm(selectedTopic.operations[0]?.algorithm ?? '');
    setLastExecution(undefined);
  }, [selectedTopic?.slug]);

  const execute = useMutation({
    mutationFn: ({ moduleNumber, name, input }: { moduleNumber: number; name: string; input: Record<string, unknown> }) =>
      api.execute(moduleNumber, name, input),
    onSuccess: (result) => {
      setLastExecution(result);
      void queryClient.invalidateQueries({ queryKey: ['ads-executions'] });
    },
  });

  if (catalog.isLoading) return <LoadingState label="Loading ADS Lab catalogue…" />;
  if (catalog.isError) return <ErrorState error={catalog.error} onRetry={() => catalog.refetch()} />;

  const operation: CatalogOperation | undefined = selectedTopic?.operations.find(
    (item) => item.algorithm === algorithm,
  );

  return (
    <>
      <PageHeader
        eyebrow="ADS Lab"
        title={selectedTopic ? selectedTopic.title : 'Algorithms & Data Structures Lab'}
        description="Ten curriculum modules, 36 statically compiled allow-listed algorithms. Every execution returns a backend-produced trace that drives the visualiser and step controls."
        actions={<Link to="/code-explorer" className="btn">Code Explorer</Link>}
      />

      {!slug && (
        <div className="stack">
          <div className="notice notice-info">
            Select a topic to inspect its concept, run operations with sample or custom input, and step
            through the C++ algorithm’s trace. No user-supplied source code is ever compiled.
          </div>
          <div className="grid grid-3">
            {modules.map((module) => <ModuleCard key={module.module_number} module={module} />)}
          </div>
          <div className="card">
            <div className="card-header"><h2 className="card-title">All topics</h2></div>
            <div className="topic-tabs">
              {modules.flatMap((module) =>
                module.topics.map((topic) => (
                  <Link key={topic.slug} to={`/ads-lab/${topic.slug}`} className="topic-tab">
                    M{module.module_number} · {topic.title}
                  </Link>
                )),
              )}
            </div>
          </div>
        </div>
      )}

      {slug && !selectedTopic && (
        <EmptyState title={`Unknown topic '${slug}'`}>
          <Link to="/ads-lab">Browse all modules</Link>
        </EmptyState>
      )}

      {selectedTopic && selectedModule && (
        <div className="stack">
          <div className="row">
            <Link to="/ads-lab" className="btn">All modules</Link>
            <div className="topic-tabs">
              {selectedModule.topics.map((topic) => (
                <Link
                  key={topic.slug}
                  to={`/ads-lab/${topic.slug}`}
                  className={`topic-tab${topic.slug === slug ? ' active' : ''}`}
                  aria-current={topic.slug === slug ? 'page' : undefined}
                >
                  {topic.title}
                </Link>
              ))}
            </div>
          </div>

          <div className="grid grid-3">
            <div className="card">
              <h3 className="card-title">Concept</h3>
              <p className="small muted" style={{ margin: '8px 0 0' }}>{selectedTopic.concept}</p>
            </div>
            <div className="card">
              <h3 className="card-title">Invariant</h3>
              <p className="small muted" style={{ margin: '8px 0 0' }}>{selectedTopic.invariant}</p>
            </div>
            <div className="card">
              <h3 className="card-title">Traffic use</h3>
              <p className="small muted" style={{ margin: '8px 0 0' }}>{selectedTopic.traffic_use}</p>
            </div>
          </div>

          <div className="grid grid-2">
            <div className="card">
              <h3 className="card-title">Complexity &amp; edge cases</h3>
              <div className="row small" style={{ marginTop: 8 }}>
                <span className="badge badge-cyan">Time {selectedTopic.complexity.time}</span>
                <span className="badge badge-violet">Space {selectedTopic.complexity.space}</span>
              </div>
              <ul className="small muted">
                {selectedTopic.edge_cases.map((edge, index) => <li key={index}>{edge}</li>)}
              </ul>
            </div>
            <div className="card">
              <h3 className="card-title">Operations</h3>
              <div className="op-tabs" style={{ marginTop: 8 }}>
                {selectedTopic.operations.map((item) => (
                  <button
                    type="button"
                    key={item.algorithm}
                    className={`op-tab${item.algorithm === algorithm ? ' active' : ''}`}
                    aria-pressed={item.algorithm === algorithm}
                    onClick={() => {
                      setAlgorithm(item.algorithm);
                      setLastExecution(undefined);
                    }}
                  >
                    {item.label}
                  </button>
                ))}
              </div>
              <p className="small faint" style={{ margin: '10px 0 0' }}>
                Module {selectedModule.module_number} · {selectedModule.title}
              </p>
            </div>
          </div>

          {operation && (
            <OperationPanel
              key={operation.algorithm}
              operation={operation}
              busy={execute.isPending}
              error={execute.isError ? errorMessage(execute.error) : undefined}
              execution={lastExecution}
              onExecute={(input) =>
                execute.mutate({ moduleNumber: operation.module_number, name: operation.algorithm, input })
              }
            />
          )}
        </div>
      )}

      {executions.data && executions.data.items.length > 0 && (
        <div className="card" style={{ marginTop: 20 }}>
          <div className="card-header">
            <h2 className="card-title">Recent lab executions</h2>
            <span className="small faint">Persisted in SQLite · last {executions.data.items.length}</span>
          </div>
          <div className="table-wrap">
            <table>
              <thead>
                <tr>
                  <th scope="col">Algorithm</th>
                  <th scope="col">Module</th>
                  <th scope="col">Execution id</th>
                  <th scope="col" className="number">Trace steps</th>
                  <th scope="col" className="number">Time</th>
                </tr>
              </thead>
              <tbody>
                {executions.data.items.map((item) => (
                  <tr key={item.execution_id}>
                    <td className="mono">{item.algorithm}</td>
                    <td>M{item.module_number}</td>
                    <td className="mono faint">{item.execution_id}</td>
                    <td className="number">{item.trace.length}</td>
                    <td className="number">{item.elapsed_us} µs</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        </div>
      )}
    </>
  );
}
