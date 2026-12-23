import { useState } from 'react';
import type { FormEvent } from 'react';
import { STRATEGIES } from '../lib/labels';
import type { RunConfig, Scenario, SignalStrategy, VehicleMix } from '../api/types';

const DEFAULT_MIX: VehicleMix = {
  CAR: 0.78,
  BUS: 0.1,
  AMBULANCE: 0.02,
  FIRE_ENGINE: 0.01,
  POLICE: 0.01,
  MOTORCYCLE: 0.08,
};

export function defaultConfig(scenarioId: number): RunConfig {
  return {
    scenario_id: scenarioId,
    name: 'Adaptive morning run',
    strategy: 'ADAPTIVE',
    random_seed: 42,
    tick_ms: 500,
    duration_limit_ms: 180000,
    arrival_rate_per_minute: 24,
    vehicle_mix: { ...DEFAULT_MIX },
  };
}

interface Props {
  scenarios: Scenario[];
  initial?: RunConfig;
  busy?: boolean;
  serverError?: string;
  onSubmit: (config: RunConfig) => void;
}

export default function SimulationConfigForm({ scenarios, initial, busy, serverError, onSubmit }: Props) {
  const [config, setConfig] = useState<RunConfig>(
    initial ?? defaultConfig(scenarios[0]?.id ?? 1),
  );
  const [errors, setErrors] = useState<Record<string, string>>({});

  function update<K extends keyof RunConfig>(key: K, value: RunConfig[K]) {
    setConfig((current) => ({ ...current, [key]: value }));
    setErrors((current) => ({ ...current, [key]: '' }));
  }

  function updateMix(type: keyof VehicleMix, value: string) {
    const parsed = Number(value);
    setConfig((current) => ({
      ...current,
      vehicle_mix: { ...current.vehicle_mix, [type]: Number.isFinite(parsed) ? parsed : 0 },
    }));
    setErrors((current) => ({ ...current, vehicle_mix: '' }));
  }

  function validate(): boolean {
    const found: Record<string, string> = {};
    if (!config.scenario_id) found.scenario_id = 'Choose a scenario';
    if (config.name.trim().length === 0 || config.name.length > 120) {
      found.name = 'Name must be 1-120 characters';
    }
    if (!Number.isInteger(config.random_seed) || config.random_seed < 0 || config.random_seed > 4294967295) {
      found.random_seed = 'Seed must be an integer from 0 to 4294967295';
    }
    if (!Number.isInteger(config.tick_ms) || config.tick_ms < 100 || config.tick_ms > 2000 || config.tick_ms % 50 !== 0) {
      found.tick_ms = 'Tick must be a multiple of 50 between 100 and 2000 ms';
    }
    if (config.duration_limit_ms < 1000 || config.duration_limit_ms > 1800000) {
      found.duration_limit_ms = 'Duration must be between 1 s and 30 min';
    }
    if (config.arrival_rate_per_minute < 0 || config.arrival_rate_per_minute > 600) {
      found.arrival_rate_per_minute = 'Arrival rate must be 0-600 vehicles per minute';
    }
    const sum = Object.values(config.vehicle_mix).reduce((total, value) => total + value, 0);
    if (Math.abs(sum - 1) > 0.01) found.vehicle_mix = `Vehicle mix must sum to 1.00 (currently ${sum.toFixed(2)})`;
    setErrors(found);
    return Object.keys(found).length === 0;
  }

  function submit(event: FormEvent<HTMLFormElement>) {
    event.preventDefault();
    if (validate()) onSubmit(config);
  }

  return (
    <form className="stack" onSubmit={submit} noValidate>
      <div className="form-grid">
        <div className="field">
          <label htmlFor="cfg-scenario">Scenario</label>
          <select
            id="cfg-scenario"
            className="select"
            value={config.scenario_id}
            onChange={(event) => update('scenario_id', Number(event.target.value))}
          >
            {scenarios.map((scenario) => (
              <option key={scenario.id} value={scenario.id}>{scenario.name}</option>
            ))}
          </select>
        </div>
        <div className="field">
          <label htmlFor="cfg-name">Run name</label>
          <input
            id="cfg-name"
            className={`input${errors.name ? ' input-error' : ''}`}
            value={config.name}
            onChange={(event) => update('name', event.target.value)}
          />
          {errors.name && <span className="error-text">{errors.name}</span>}
        </div>
        <div className="field">
          <label htmlFor="cfg-strategy">Signal strategy</label>
          <select
            id="cfg-strategy"
            className="select"
            value={config.strategy}
            onChange={(event) => update('strategy', event.target.value as SignalStrategy)}
          >
            {STRATEGIES.map((item) => (
              <option key={item.value} value={item.value}>{item.label}</option>
            ))}
          </select>
          <span className="field-help">{STRATEGIES.find((item) => item.value === config.strategy)?.description}</span>
        </div>
        <div className="field">
          <label htmlFor="cfg-seed">Random seed</label>
          <input
            id="cfg-seed"
            className={`input${errors.random_seed ? ' input-error' : ''}`}
            type="number"
            min={0}
            max={4294967295}
            value={config.random_seed}
            onChange={(event) => update('random_seed', Number(event.target.value))}
          />
          {errors.random_seed && <span className="error-text">{errors.random_seed}</span>}
          <span className="field-help">Same seed + config produces identical results.</span>
        </div>
        <div className="field">
          <label htmlFor="cfg-tick">Tick size (ms)</label>
          <input
            id="cfg-tick"
            className={`input${errors.tick_ms ? ' input-error' : ''}`}
            type="number"
            min={100}
            max={2000}
            step={50}
            value={config.tick_ms}
            onChange={(event) => update('tick_ms', Number(event.target.value))}
          />
          {errors.tick_ms && <span className="error-text">{errors.tick_ms}</span>}
        </div>
        <div className="field">
          <label htmlFor="cfg-duration">Duration limit (ms)</label>
          <input
            id="cfg-duration"
            className={`input${errors.duration_limit_ms ? ' input-error' : ''}`}
            type="number"
            min={1000}
            max={1800000}
            step={1000}
            value={config.duration_limit_ms}
            onChange={(event) => update('duration_limit_ms', Number(event.target.value))}
          />
          {errors.duration_limit_ms && <span className="error-text">{errors.duration_limit_ms}</span>}
        </div>
        <div className="field">
          <label htmlFor="cfg-arrival">Arrivals per minute</label>
          <input
            id="cfg-arrival"
            className={`input${errors.arrival_rate_per_minute ? ' input-error' : ''}`}
            type="number"
            min={0}
            max={600}
            value={config.arrival_rate_per_minute}
            onChange={(event) => update('arrival_rate_per_minute', Number(event.target.value))}
          />
          {errors.arrival_rate_per_minute && <span className="error-text">{errors.arrival_rate_per_minute}</span>}
        </div>
      </div>

      <fieldset style={{ border: '1px solid var(--border)', borderRadius: 8, padding: 12 }}>
        <legend className="small muted">Vehicle mix (probabilities must total 1.00)</legend>
        <div className="form-grid">
          {(Object.keys(DEFAULT_MIX) as (keyof VehicleMix)[]).map((type) => (
            <div className="field" key={type} style={{ marginBottom: 6 }}>
              <label htmlFor={`mix-${type}`}>{type.replace('_', ' ')}</label>
              <input
                id={`mix-${type}`}
                className="input"
                type="number"
                min={0}
                max={1}
                step={0.01}
                value={config.vehicle_mix[type]}
                onChange={(event) => updateMix(type, event.target.value)}
              />
            </div>
          ))}
        </div>
        {errors.vehicle_mix && <span className="error-text">{errors.vehicle_mix}</span>}
      </fieldset>

      {serverError && <div className="notice notice-error" role="alert">{serverError}</div>}
      <div className="form-actions">
        <button type="submit" className="btn btn-primary btn-lg" disabled={busy}>
          {busy ? 'Creating…' : 'Create simulation'}
        </button>
      </div>
    </form>
  );
}
