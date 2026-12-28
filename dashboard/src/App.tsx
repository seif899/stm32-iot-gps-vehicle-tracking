import { useCallback, useEffect, useState } from "react";
import {
  Activity,
  Cpu,
  Navigation,
  Radio,
  RefreshCw,
  Satellite,
  ServerCrash,
} from "lucide-react";
import { fetchVehicleHistory, fetchVehicles } from "./api";
import { VehicleMap } from "./components/VehicleMap";
import { VehicleHistory, VehicleSummary } from "./types";

function formatTimestamp(iso: string): string {
  try {
    return new Date(iso).toLocaleString();
  } catch {
    return iso;
  }
}

export function App() {
  const [vehicles, setVehicles] = useState<VehicleSummary[]>([]);
  const [selectedId, setSelectedId] = useState<string | null>(null);
  const [history, setHistory] = useState<VehicleHistory | null>(null);
  const [pollMs, setPollMs] = useState<number>(3000);
  const [error, setError] = useState<string | null>(null);
  const [lastSync, setLastSync] = useState<string>("--");

  const loadData = useCallback(async () => {
    try {
      const list = await fetchVehicles();
      setVehicles(list);
      setError(null);
      setLastSync(new Date().toLocaleTimeString());

      const targetId =
        selectedId && list.some((v) => v.vehicle_id === selectedId)
          ? selectedId
          : list.length > 0
          ? list[0].vehicle_id
          : null;

      if (targetId) {
        if (targetId !== selectedId) {
          setSelectedId(targetId);
        }
        const hist = await fetchVehicleHistory(targetId, 200);
        setHistory(hist);
      } else {
        setHistory(null);
      }
    } catch (err) {
      setError(err instanceof Error ? err.message : "Backend unreachable");
    }
  }, [selectedId]);

  useEffect(() => {
    void loadData();
  }, [loadData]);

  useEffect(() => {
    if (pollMs <= 0) return;
    const timer = window.setInterval(() => {
      void loadData();
    }, pollMs);
    return () => window.clearInterval(timer);
  }, [pollMs, loadData]);

  const selectedVehicle =
    vehicles.find((v) => v.vehicle_id === selectedId) ?? null;
  const latest = selectedVehicle?.latest_telemetry ?? null;
  const hasSimulated = vehicles.some((v) => v.source === "simulated");

  return (
    <div className="app-shell">
      <header className="topbar">
        <div className="brand">
          <Cpu size={22} className="brand-icon" />
          <div>
            <h1>STM32F4 + SIM808 Fleet Telemetry Monitor</h1>
            <p className="subtitle">
              Embedded IoT Geolocation &amp; Vehicle Tracking System
            </p>
          </div>
        </div>

        <div className="topbar-controls">
          {hasSimulated && (
            <span className="badge badge-sim" title="Includes simulated telemetry">
              SIMULATION DATA ACTIVE
            </span>
          )}
          <span className="sync-label">Last sync: {lastSync}</span>
          <select
            className="poll-select"
            value={pollMs}
            onChange={(e) => setPollMs(Number(e.target.value))}
            aria-label="Polling interval"
          >
            <option value={2000}>Poll: 2s</option>
            <option value={3000}>Poll: 3s</option>
            <option value={5000}>Poll: 5s</option>
            <option value={0}>Paused</option>
          </select>
          <button className="btn-primary" onClick={() => void loadData()} type="button">
            <RefreshCw size={14} />
            Refresh
          </button>
        </div>
      </header>

      {error && (
        <div className="error-banner">
          <ServerCrash size={16} />
          <span>Backend connection error: {error}. Start FastAPI on port 8000.</span>
        </div>
      )}

      <main className="main-grid">
        {/* Left Sidebar: Registered Vehicles */}
        <aside className="panel sidebar">
          <div className="panel-header">
            <h2>Fleet Vehicles ({vehicles.length})</h2>
          </div>
          {vehicles.length === 0 ? (
            <div className="empty-state">
              <Radio size={28} />
              <p>No telemetry received yet.</p>
              <small>
                Run the simulator or connect STM32F4 + SIM808 to{" "}
                <code>POST /api/telemetry</code>.
              </small>
            </div>
          ) : (
            <div className="vehicle-list">
              {vehicles.map((v) => {
                const isActive = v.vehicle_id === selectedId;
                return (
                  <button
                    key={v.vehicle_id}
                    type="button"
                    className={`vehicle-card ${isActive ? "active" : ""}`}
                    onClick={() => setSelectedId(v.vehicle_id)}
                  >
                    <div className="vehicle-card-top">
                      <span className="vehicle-id">{v.vehicle_id}</span>
                      <span className={`status-pill status-${v.status.toLowerCase()}`}>
                        {v.status}
                      </span>
                    </div>
                    <div className="vehicle-card-meta">
                      <span className={`source-tag source-${v.source}`}>
                        {v.source.toUpperCase()}
                      </span>
                      <span className={`fix-tag fix-${v.latest_telemetry.fix_status}`}>
                        {v.latest_telemetry.fix_status}
                      </span>
                    </div>
                    <div className="vehicle-card-coords">
                      {v.latest_telemetry.fix_status === "NO_FIX"
                        ? "Position unavailable (NO_FIX)"
                        : `${v.latest_telemetry.latitude.toFixed(5)}, ${v.latest_telemetry.longitude.toFixed(5)}`}
                    </div>
                    <div className="vehicle-card-footer">
                      <span>{v.total_points} pts</span>
                      <span>{formatTimestamp(v.last_seen)}</span>
                    </div>
                  </button>
                );
              })}
            </div>
          )}
        </aside>

        {/* Center: Map + Telemetry Details */}
        <section className="content-area">
          <div className="panel map-panel">
            <VehicleMap
              vehicles={vehicles}
              selectedVehicleId={selectedId}
              historyPoints={history?.points ?? []}
              onSelectVehicle={setSelectedId}
            />
          </div>

          {selectedVehicle && latest && (
            <div className="details-grid">
              <div className="panel kpi-panel">
                <div className="panel-header">
                  <h2>
                    <Navigation size={16} /> Vehicle Telemetry — {selectedVehicle.vehicle_id}
                  </h2>
                  <span className={`source-tag source-${selectedVehicle.source}`}>
                    SOURCE: {selectedVehicle.source.toUpperCase()}
                  </span>
                </div>
                <div className="kpi-cards">
                  <div className="kpi-card">
                    <span className="kpi-label">Latitude</span>
                    <span className="kpi-value mono">
                      {latest.latitude.toFixed(6)}°
                    </span>
                  </div>
                  <div className="kpi-card">
                    <span className="kpi-label">Longitude</span>
                    <span className="kpi-value mono">
                      {latest.longitude.toFixed(6)}°
                    </span>
                  </div>
                  <div className="kpi-card">
                    <span className="kpi-label">Altitude</span>
                    <span className="kpi-value mono">
                      {latest.altitude.toFixed(1)} m
                    </span>
                  </div>
                  <div className="kpi-card">
                    <span className="kpi-label">Speed</span>
                    <span className="kpi-value mono">
                      {latest.speed !== null ? `${latest.speed.toFixed(1)} km/h` : "N/A"}
                    </span>
                  </div>
                  <div className="kpi-card">
                    <span className="kpi-label">GPS Fix / Sats</span>
                    <span className="kpi-value mono">
                      <Satellite size={14} style={{ marginRight: 6 }} />
                      {latest.fix_status} ({latest.satellites ?? 0})
                    </span>
                  </div>
                  <div className="kpi-card">
                    <span className="kpi-label">Last Communication</span>
                    <span className="kpi-value small">
                      {formatTimestamp(latest.received_at)}
                    </span>
                  </div>
                </div>
              </div>

              {history && (
                <div className="panel stats-panel">
                  <div className="panel-header">
                    <h2>
                      <Activity size={16} /> Route Statistics
                    </h2>
                  </div>
                  <div className="stats-list">
                    <div className="stat-row">
                      <span>Total Telemetry Frames</span>
                      <strong className="mono">{history.stats.total_points}</strong>
                    </div>
                    <div className="stat-row">
                      <span>GPS Fix Availability</span>
                      <strong className="mono">{history.stats.fix_rate_pct}%</strong>
                    </div>
                    <div className="stat-row">
                      <span>Distance Traveled</span>
                      <strong className="mono">{history.stats.total_distance_km} km</strong>
                    </div>
                    <div className="stat-row">
                      <span>Average Speed</span>
                      <strong className="mono">{history.stats.avg_speed_kmh} km/h</strong>
                    </div>
                    <div className="stat-row">
                      <span>Max Speed</span>
                      <strong className="mono">{history.stats.max_speed_kmh} km/h</strong>
                    </div>
                  </div>
                </div>
              )}
            </div>
          )}

          {history && history.points.length > 0 && (
            <div className="panel history-panel">
              <div className="panel-header">
                <h2>Telemetry History (Latest {Math.min(history.points.length, 50)} frames)</h2>
              </div>
              <div className="table-scroll">
                <table className="history-table">
                  <thead>
                    <tr>
                      <th>Seq</th>
                      <th>GPS Timestamp (UTC)</th>
                      <th>Latitude</th>
                      <th>Longitude</th>
                      <th>Alt (m)</th>
                      <th>Speed (km/h)</th>
                      <th>Sats</th>
                      <th>Fix</th>
                      <th>Source</th>
                    </tr>
                  </thead>
                  <tbody>
                    {[...history.points]
                      .reverse()
                      .slice(0, 50)
                      .map((pt) => (
                        <tr key={pt.id}>
                          <td className="mono">{pt.seq ?? pt.id}</td>
                          <td className="mono">{pt.timestamp}</td>
                          <td className="mono">{pt.latitude.toFixed(6)}</td>
                          <td className="mono">{pt.longitude.toFixed(6)}</td>
                          <td className="mono">{pt.altitude.toFixed(1)}</td>
                          <td className="mono">
                            {pt.speed !== null ? pt.speed.toFixed(1) : "--"}
                          </td>
                          <td className="mono">{pt.satellites ?? "--"}</td>
                          <td>
                            <span className={`fix-tag fix-${pt.fix_status}`}>
                              {pt.fix_status}
                            </span>
                          </td>
                          <td>
                            <span className={`source-tag source-${pt.source}`}>
                              {pt.source}
                            </span>
                          </td>
                        </tr>
                      ))}
                  </tbody>
                </table>
              </div>
            </div>
          )}
        </section>
      </main>
    </div>
  );
}

export default App;
