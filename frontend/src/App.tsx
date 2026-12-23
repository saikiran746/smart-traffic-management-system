import { Navigate, Route, Routes } from 'react-router-dom';
import AppShell from './components/AppShell';
import OverviewPage from './pages/OverviewPage';
import DashboardPage from './pages/DashboardPage';
import ScenariosPage from './pages/ScenariosPage';
import SimulatorPage from './pages/SimulatorPage';
import AnalyticsPage from './pages/AnalyticsPage';
import ComparePage from './pages/ComparePage';
import AdslabPage from './pages/AdslabPage';
import CodeExplorerPage from './pages/CodeExplorerPage';

export default function App() {
  return (
    <Routes>
      <Route element={<AppShell />}>
        <Route path="/" element={<OverviewPage />} />
        <Route path="/dashboard" element={<DashboardPage />} />
        <Route path="/scenarios" element={<ScenariosPage />} />
        <Route path="/simulator" element={<SimulatorPage />} />
        <Route path="/simulator/:runId" element={<SimulatorPage />} />
        <Route path="/analytics" element={<AnalyticsPage />} />
        <Route path="/analytics/:runId" element={<AnalyticsPage />} />
        <Route path="/compare" element={<ComparePage />} />
        <Route path="/ads-lab" element={<AdslabPage />} />
        <Route path="/ads-lab/:topic" element={<AdslabPage />} />
        <Route path="/code-explorer" element={<CodeExplorerPage />} />
        <Route path="*" element={<Navigate to="/" replace />} />
      </Route>
    </Routes>
  );
}
