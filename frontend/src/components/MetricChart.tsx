import { useState } from 'react';
import clsx from 'clsx';
import type { MetricsSample } from '../api/types';
import { formatMs, formatNumber } from '../lib/format';
import { EmptyState } from './States';

type SampleKey = 'queued_vehicles' | 'average_wait_ms' | 'congestion_score';

const SERIES: { key: SampleKey; label: string; color: string; format: (value: number) => string }[] = [
  { key: 'queued_vehicles', label: 'Queued vehicles', color: '#22d3ee', format: (v) => formatNumber(v, 0) },
  { key: 'average_wait_ms', label: 'Average wait', color: '#a78bfa', format: (v) => `${formatNumber(v, 0)} ms` },
  { key: 'congestion_score', label: 'Congestion score', color: '#fbbf24', format: (v) => formatNumber(v, 1) },
];

export default function MetricChart({ series }: { series: MetricsSample[] }) {
  const [active, setActive] = useState<SampleKey[]>(SERIES.map((s) => s.key));

  if (series.length === 0) {
    return <EmptyState title="No metric samples">Samples are recorded once per simulated second.</EmptyState>;
  }

  const width = 640;
  const height = 180;
  const pad = { left: 8, right: 8, top: 12, bottom: 22 };
  const plotW = width - pad.left - pad.right;
  const plotH = height - pad.top - pad.bottom;
  const maxTime = Math.max(1, series[series.length - 1].sim_time_ms);

  const visible = SERIES.filter((s) => active.includes(s.key));
  const maxima = new Map<SampleKey, number>();
  for (const item of visible) {
    maxima.set(item.key, Math.max(1, ...series.map((sample) => sample[item.key])));
  }
  const pointX = (time: number) => pad.left + (time / maxTime) * plotW;
  const pointY = (value: number, max: number) => pad.top + (1 - value / max) * plotH;

  function toggle(key: SampleKey) {
    setActive((current) =>
      current.includes(key)
        ? current.length > 1 ? current.filter((item) => item !== key) : current
        : [...current, key],
    );
  }

  return (
    <figure style={{ margin: 0 }} aria-label="Simulation metrics over simulated time">
      <svg className="chart" viewBox={`0 0 ${width} ${height}`} role="img" aria-label="Metric time series chart">
        {[0, 0.25, 0.5, 0.75, 1].map((fraction) => (
          <line
            key={fraction}
            className="chart-grid"
            x1={pad.left}
            x2={width - pad.right}
            y1={pad.top + fraction * plotH}
            y2={pad.top + fraction * plotH}
          />
        ))}
        {visible.map((item) => {
          const max = maxima.get(item.key) ?? 1;
          const path = series
            .map((sample, index) =>
              `${index === 0 ? 'M' : 'L'}${pointX(sample.sim_time_ms).toFixed(1)},${pointY(sample[item.key], max).toFixed(1)}`,
            )
            .join(' ');
          return (
            <g key={item.key}>
              <path className="chart-line" d={path} stroke={item.color}>
                <title>{item.label} over time</title>
              </path>
              {series.map((sample) => (
                <circle
                  key={`${item.key}-${sample.sim_time_ms}`}
                  cx={pointX(sample.sim_time_ms)}
                  cy={pointY(sample[item.key], max)}
                  r={1.6}
                  fill={item.color}
                >
                  <title>{`${formatMs(sample.sim_time_ms)}: ${item.label} = ${item.format(sample[item.key])}`}</title>
                </circle>
              ))}
            </g>
          );
        })}
        <text className="chart-axis" x={pad.left} y={height - 5}>0 s</text>
        <text className="chart-axis" x={width - pad.right} y={height - 5} textAnchor="end">
          {formatMs(maxTime)}
        </text>
      </svg>

      <div className="chart-legend" aria-label="Chart series controls">
        {SERIES.map((item) => {
          const values = series.map((sample) => sample[item.key]);
          const latest = values[values.length - 1] ?? 0;
          return (
            <button
              key={item.key}
              type="button"
              className={clsx('topic-tab', active.includes(item.key) && 'active')}
              aria-pressed={active.includes(item.key)}
              onClick={() => toggle(item.key)}
            >
              <span className="chart-legend-line" style={{ background: item.color }} />
              {item.label}: <strong>{item.format(latest)}</strong>
            </button>
          );
        })}
      </div>
      <p className="small faint" style={{ margin: '8px 0 0' }}>
        Textual summary: {SERIES.map((item) => {
          const values = series.map((sample) => sample[item.key]);
          return `${item.label} peak ${item.format(Math.max(...values))}, latest ${item.format(values[values.length - 1] ?? 0)}`;
        }).join(' · ')}. Each series is scaled to its own maximum.
      </p>
    </figure>
  );
}
