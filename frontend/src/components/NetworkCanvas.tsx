import clsx from 'clsx';
import type { NetworkDefinition, SimulationState } from '../api/types';
import { signalLabel } from '../lib/labels';

interface Props {
  network: NetworkDefinition | null;
  state: SimulationState | null;
  selectedIntersectionId?: number | null;
  onSelectIntersection?: (id: number) => void;
}

const VEHICLE_COLORS: Record<string, string> = {
  CAR: '#22d3ee',
  BUS: '#a78bfa',
  MOTORCYCLE: '#fbbf24',
  AMBULANCE: '#f87171',
  FIRE_ENGINE: '#fb923c',
  POLICE: '#60a5fa',
};

// Network coordinates are percentages (0..100); inset them so circles and
// labels never clip at the SVG edges.
const mapX = (x: number) => 10 + x * 0.8;
const mapY = (y: number) => 10 + y * 0.8;

export default function NetworkCanvas({ network, state, selectedIntersectionId, onSelectIntersection }: Props) {
  if (!network || network.intersections.length === 0) {
    return <div className="state-box">No network available for this scenario.</div>;
  }

  const intersections = network.intersections;
  const nodeById = new Map(intersections.map((node) => [node.id, node]));
  const stateById = new Map((state?.intersections ?? []).map((node) => [node.id, node]));
  const roadStateById = new Map((state?.roads ?? []).map((road) => [road.id, road]));

  return (
    <div>
      <svg
        className="network-canvas"
        viewBox="0 0 100 100"
        role="img"
        aria-label={`Traffic network with ${intersections.length} intersections and ${network.roads.length} roads`}
      >
        {/* Roads */}
        {network.roads.map((road) => {
          const from = nodeById.get(road.from_intersection_id);
          const to = nodeById.get(road.to_intersection_id);
          if (!from || !to) return null;
          const x1 = mapX(from.x);
          const y1 = mapY(from.y);
          const x2 = mapX(to.x);
          const y2 = mapY(to.y);
          const live = roadStateById.get(road.id);
          const midX = (x1 + x2) / 2;
          const midY = (y1 + y2) / 2;
          return (
            <g key={road.id}>
              <title>{`${road.code}: ${live?.vehicle_count ?? 0}/${live?.capacity ?? road.capacity} vehicles`}</title>
              <line className="road-line" x1={x1} y1={y1} x2={x2} y2={y2} />
              <line className="road-center" x1={x1} y1={y1} x2={x2} y2={y2} />
              <text className="road-label" x={midX} y={midY - 1.5} textAnchor="middle">
                {road.code}
              </text>
              {live && live.vehicle_count > 0 && (
                <text
                  className="road-label text-cyan"
                  x={midX}
                  y={midY + 3.5}
                  textAnchor="middle"
                >
                  {live.vehicle_count}
                </text>
              )}
            </g>
          );
        })}

        {/* Vehicles positioned along their current directed road */}
        {(state?.vehicles ?? []).map((vehicle) => {
          const road = network.roads.find((item) => item.id === vehicle.current_road_id);
          const from = road ? nodeById.get(road.from_intersection_id) : undefined;
          const to = road ? nodeById.get(road.to_intersection_id) : undefined;
          if (!from || !to) return null;
          const fraction = Math.max(0, Math.min(1, vehicle.position_pct / 100));
          const cx = mapX(from.x + (to.x - from.x) * fraction);
          const cy = mapY(from.y + (to.y - from.y) * fraction);
          const fill = vehicle.emergency ? '#f87171' : VEHICLE_COLORS[vehicle.type] ?? '#22d3ee';
          return (
            <circle
              key={vehicle.code}
              className="vehicle-dot"
              cx={cx}
              cy={cy}
              r={vehicle.emergency ? 1.5 : 1.2}
              fill={fill}
            >
              <title>{`${vehicle.code} · ${vehicle.type} · ${vehicle.status} · waited ${vehicle.cumulative_wait_ms} ms`}</title>
            </circle>
          );
        })}

        {/* Intersections / signal heads */}
        {intersections.map((node) => {
          const live = stateById.get(node.id);
          const signal = live?.signal_state ?? 'RED';
          const signalClass = `signal-${signal.toLowerCase()}`;
          const selected = selectedIntersectionId === node.id;
          const cx = mapX(node.x);
          const cy = mapY(node.y);
          return (
            <g
              key={node.id}
              className="intersection-node"
              role="button"
              tabIndex={0}
              aria-label={`${node.code} ${node.name}, signal ${signalLabel(signal)}, queue ${live?.queued_vehicle_count ?? 0}`}
              onClick={() => onSelectIntersection?.(node.id)}
              onKeyDown={(event) => {
                if (event.key === 'Enter' || event.key === ' ') {
                  event.preventDefault();
                  onSelectIntersection?.(node.id);
                }
              }}
            >
              <title>{`${node.code} · ${node.name} · ${signalLabel(signal)} · ${live?.active_phase_name ?? ''}`}</title>
              <circle
                className="node-halo"
                cx={cx}
                cy={cy}
                r={selected ? 8 : 7}
                stroke={selected ? '#22d3ee' : undefined}
                strokeWidth={selected ? 2 : undefined}
              />
              <circle className={clsx('node-core', signalClass)} cx={cx} cy={cy} r={4.3} />
              <text className="node-label" x={cx} y={cy + 11} textAnchor="middle">
                {node.code}
              </text>
              <text className="node-sub" x={cx} y={cy - 7} textAnchor="middle">
                {live ? `Q ${live.queued_vehicle_count}` : node.zone_name}
              </text>
            </g>
          );
        })}
      </svg>

      <div className="legend" style={{ marginTop: 10 }} aria-label="Map legend">
        <span className="legend-item"><span className="legend-dot" style={{ background: 'var(--green)' }} /> Green</span>
        <span className="legend-item"><span className="legend-dot" style={{ background: 'var(--amber)' }} /> Yellow</span>
        <span className="legend-item"><span className="legend-dot" style={{ background: 'var(--red)' }} /> Red / All-red</span>
        <span className="legend-item"><span className="legend-dot" style={{ background: '#22d3ee' }} /> Vehicle</span>
        <span className="legend-item"><span className="legend-dot" style={{ background: '#f87171' }} /> Emergency</span>
        <span className="faint">Select an intersection to inspect its phases and approach queues.</span>
      </div>
      {state && state.vehicles.length > 0 && (
        <p className="small faint" style={{ marginTop: 8, marginBottom: 0 }}>
          Showing {state.vehicles.length} active vehicle marker(s) from backend simulation state.
        </p>
      )}
    </div>
  );
}
