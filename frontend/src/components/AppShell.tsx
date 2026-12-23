import {
  Activity,
  BarChart3,
  Code2,
  FlaskConical,
  GitCompare,
  LayoutDashboard,
  MapPin,
  Play,
} from 'lucide-react';
import { NavLink, Outlet } from 'react-router-dom';
import { useQuery } from '@tanstack/react-query';
import { api } from '../api/client';
import { formatMs } from '../lib/format';

const NAV = [
  { to: '/', label: 'Overview', icon: Activity, end: true },
  { to: '/dashboard', label: 'Dashboard', icon: LayoutDashboard },
  { to: '/simulator', label: 'Traffic Simulator', icon: Play },
  { to: '/scenarios', label: 'Scenarios', icon: MapPin },
  { to: '/analytics', label: 'Analytics', icon: BarChart3 },
  { to: '/compare', label: 'Compare Runs', icon: GitCompare },
  { to: '/ads-lab', label: 'ADS Lab', icon: FlaskConical },
  { to: '/code-explorer', label: 'Code Explorer', icon: Code2 },
];

function Sidebar() {
  return (
    <aside className="sidebar">
      <div className="brand">
        <div className="brand-mark" aria-hidden>ST</div>
        <div>
          <div className="brand-name">STMS</div>
          <div className="brand-sub">Traffic Lab</div>
        </div>
      </div>
      <nav className="nav" aria-label="Main navigation">
        <div className="nav-group">Workspace</div>
        {NAV.map(({ to, label, icon: Icon, end }) => (
          <NavLink
            key={to}
            to={to}
            end={end}
            className={({ isActive }) => `nav-link${isActive ? ' active' : ''}`}
          >
            <Icon size={16} aria-hidden />
            {label}
          </NavLink>
        ))}
      </nav>
      <div className="nav-group">Safety</div>
      <p className="small faint" style={{ padding: '0 10px' }}>
        Simulation only. Never connected to real traffic signals or vehicles.
      </p>
    </aside>
  );
}

function Topbar() {
  const { data: health } = useQuery({
    queryKey: ['health'],
    queryFn: api.health,
    refetchInterval: 15000,
  });
  return (
    <header className="topbar">
      <div className="topbar-title">
        <strong>Smart Traffic Management System</strong> · Deterministic simulation workbench
      </div>
      <div className="row small">
        <span className={`badge ${health?.status === 'ok' ? 'badge-green' : 'badge-red'}`}>
          <span className="badge-dot" aria-hidden />
          {health?.status === 'ok' ? 'Backend online' : 'Connecting'}
        </span>
        {health?.runs_in_memory !== undefined && (
          <span className="faint">{health.runs_in_memory} run(s) in memory</span>
        )}
        {health?.database === 'ok' && <span className="faint">SQLite · v{health.api_version}</span>}
      </div>
    </header>
  );
}

export default function AppShell() {
  return (
    <div className="app-shell">
      <Sidebar />
      <div className="main">
        <Topbar />
        <main className="page">
          <Outlet />
        </main>
      </div>
    </div>
  );
}

export { formatMs };
