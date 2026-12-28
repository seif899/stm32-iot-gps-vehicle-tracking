export type FixStatus = "NO_FIX" | "2D_FIX" | "3D_FIX";
export type TelemetrySource = "hardware" | "simulated";
export type ConnectionStatus = "ONLINE" | "STALE" | "OFFLINE";

export interface TelemetryPoint {
  id: number;
  vehicle_id: string;
  latitude: number;
  longitude: number;
  altitude: number;
  speed: number | null;
  satellites: number | null;
  fix_status: FixStatus;
  timestamp: string;
  received_at: string;
  seq: number | null;
  source: TelemetrySource;
}

export interface VehicleSummary {
  vehicle_id: string;
  source: TelemetrySource;
  status: ConnectionStatus;
  last_seen: string;
  total_points: number;
  latest_telemetry: TelemetryPoint;
}

export interface HistoryStats {
  total_points: number;
  valid_fix_points: number;
  fix_rate_pct: number;
  total_distance_km: number;
  avg_speed_kmh: number;
  max_speed_kmh: number;
}

export interface VehicleHistory {
  vehicle_id: string;
  stats: HistoryStats;
  points: TelemetryPoint[];
}
