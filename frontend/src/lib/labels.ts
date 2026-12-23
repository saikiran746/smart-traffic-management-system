import type { RunStatus, SignalState, SignalStrategy, VehicleType } from '../api/types';

export const SIGNAL_STATES: SignalState[] = ['GREEN', 'YELLOW', 'ALL_RED', 'RED'];
export const STRATEGIES: { value: SignalStrategy; label: string; description: string }[] = [
  {
    value: 'FIXED_TIME',
    label: 'Fixed Time',
    description: 'Cycles phases in order using each phase’s configured default green time.',
  },
  {
    value: 'ADAPTIVE',
    label: 'Adaptive',
    description: 'Scores phases by queued demand and accumulated waiting time at every decision point.',
  },
  {
    value: 'EMERGENCY_PRIORITY',
    label: 'Emergency Priority',
    description: 'Serves the phase with the highest-priority waiting emergency vehicle first.',
  },
];

export function runStatusLabel(status: RunStatus): string {
  return status.charAt(0) + status.slice(1).toLowerCase();
}

export function isActiveRun(status: RunStatus): boolean {
  return status === 'RUNNING' || status === 'CREATED' || status === 'PAUSED';
}

export function signalLabel(state: SignalState): string {
  return state === 'ALL_RED' ? 'ALL RED' : state;
}

export function strategyLabel(strategy: SignalStrategy): string {
  return STRATEGIES.find((item) => item.value === strategy)?.label ?? strategy;
}

export function vehicleShortType(type: VehicleType): string {
  switch (type) {
    case 'FIRE_ENGINE':
      return 'FIRE';
    case 'MOTORCYCLE':
      return 'MOTO';
    case 'AMBULANCE':
      return 'AMB';
    default:
      return type;
  }
}

export function eventTone(eventType: string): 'signal' | 'emergency' | 'vehicle' | 'metrics' | 'other' {
  if (eventType.includes('SIGNAL')) return 'signal';
  if (eventType.includes('EMERGENCY')) return 'emergency';
  if (eventType.includes('VEHICLE')) return 'vehicle';
  if (eventType.includes('METRICS')) return 'metrics';
  return 'other';
}
