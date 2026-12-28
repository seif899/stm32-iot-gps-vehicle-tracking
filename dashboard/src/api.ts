import { VehicleHistory, VehicleSummary } from "./types";

const API_BASE = import.meta.env.VITE_API_BASE ?? "";

export async function fetchVehicles(): Promise<VehicleSummary[]> {
  const res = await fetch(`${API_BASE}/api/vehicles`);
  if (!res.ok) {
    throw new Error(`Failed to fetch vehicles (${res.status})`);
  }
  return res.json();
}

export async function fetchVehicleHistory(
  vehicleId: string,
  limit = 200
): Promise<VehicleHistory> {
  const res = await fetch(
    `${API_BASE}/api/vehicles/${encodeURIComponent(vehicleId)}/history?limit=${limit}`
  );
  if (!res.ok) {
    throw new Error(`Failed to fetch history for ${vehicleId} (${res.status})`);
  }
  return res.json();
}
