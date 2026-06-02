import { BrowserRouter, NavLink, Route, Routes } from 'react-router-dom';

import { Dashboard } from './pages/Dashboard';
import { Devices } from './pages/Devices';
import { Welcome } from './pages/Welcome';

export default function App() {
  return (
    <BrowserRouter>
      <nav className="topbar">
        <NavLink to="/" className="brand">
          Aqua<span>Sense</span>
        </NavLink>
        <div>
          <NavLink to="/" end>
            Início
          </NavLink>
          <NavLink to="/dashboard">Dashboard</NavLink>
          <NavLink to="/devices">Dispositivos</NavLink>
        </div>
      </nav>
      <Routes>
        <Route path="/" element={<Welcome />} />
        <Route path="/dashboard" element={<Dashboard />} />
        <Route path="/devices" element={<Devices />} />
        <Route
          path="*"
          element={
            <div className="container">
              <h1>404</h1>
              <p className="lead">Página não encontrada.</p>
            </div>
          }
        />
      </Routes>
    </BrowserRouter>
  );
}
