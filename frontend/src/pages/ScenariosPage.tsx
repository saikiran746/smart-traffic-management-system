import { useEffect, useState } from 'react';
import { useNavigate, useSearchParams } from 'react-router-dom';
import { useMutation, useQuery } from '@tanstack/react-query';
import { api, errorMessage } from '../api/client';
import type { RunConfig } from '../api/types';
import PageHeader from '../components/PageHeader';
import ScenarioCard from '../components/ScenarioCard';
import SimulationConfigForm, { defaultConfig } from '../components/SimulationConfigForm';
import { ErrorState, LoadingState } from '../components/States';

export default function ScenariosPage() {
  const navigate = useNavigate();
  const [params] = useSearchParams();
  const scenarios = useQuery({ queryKey: ['scenarios'], queryFn: api.scenarios });
  const selectedId = Number(params.get('scenario')) || 1;
  const [initial, setInitial] = useState<RunConfig | undefined>(undefined);

  useEffect(() => {
    if (!scenarios.data) return;
    const found = scenarios.data.items.some((item) => item.id === selectedId)
      ? selectedId
      : scenarios.data.items[0]?.id ?? 1;
    setInitial(defaultConfig(found));
  }, [scenarios.data, selectedId]);

  const create = useMutation({
    mutationFn: (config: RunConfig) => api.createRun(config),
    onSuccess: (run) => navigate(`/simulator/${run.id}`),
  });

  return (
    <>
      <PageHeader
        eyebrow="Scenarios"
        title="Networks & configuration"
        description="Select a seeded network and configure a deterministic run. Probabilities must sum to 1 and the seed guarantees repeatability."
      />

      {scenarios.isLoading && <LoadingState label="Loading scenarios…" />}
      {scenarios.isError && <ErrorState error={scenarios.error} onRetry={() => scenarios.refetch()} />}
      {scenarios.data && (
        <div className="grid grid-2" style={{ alignItems: 'start' }}>
          <div className="stack">
            {scenarios.data.items.map((scenario) => (
              <ScenarioCard key={scenario.id} scenario={scenario} />
            ))}
          </div>
          <div className="card">
            <div className="card-header">
              <h2 className="card-title">New simulation</h2>
              <span className="small faint">POST /api/v1/simulations</span>
            </div>
            {initial ? (
              <SimulationConfigForm
                key={initial.scenario_id}
                scenarios={scenarios.data.items}
                initial={initial}
                busy={create.isPending}
                serverError={create.isError ? errorMessage(create.error) : undefined}
                onSubmit={(config) => create.mutate(config)}
              />
            ) : (
              <LoadingState label="Preparing form…" />
            )}
          </div>
        </div>
      )}
    </>
  );
}
