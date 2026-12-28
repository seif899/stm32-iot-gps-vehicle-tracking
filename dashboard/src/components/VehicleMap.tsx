import { useEffect, useRef } from "react";
import L from "leaflet";
import "leaflet/dist/leaflet.css";
import { TelemetryPoint, VehicleSummary } from "../types";

interface VehicleMapProps {
  vehicles: VehicleSummary[];
  selectedVehicleId: string | null;
  historyPoints: TelemetryPoint[];
  onSelectVehicle: (vehicleId: string) => void;
}

export function VehicleMap({
  vehicles,
  selectedVehicleId,
  historyPoints,
  onSelectVehicle,
}: VehicleMapProps) {
  const containerRef = useRef<HTMLDivElement | null>(null);
  const mapRef = useRef<L.Map | null>(null);
  const layerGroupRef = useRef<L.LayerGroup | null>(null);
  const hasAutoFittedRef = useRef(false);

  useEffect(() => {
    if (!containerRef.current || mapRef.current) return;

    const map = L.map(containerRef.current, {
      center: [36.825, 10.22], // Greater Tunis default center
      zoom: 12,
      zoomControl: true,
    });

    L.tileLayer("https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png", {
      attribution: "&copy; OpenStreetMap contributors",
      maxZoom: 19,
    }).addTo(map);

    const group = L.layerGroup().addTo(map);
    mapRef.current = map;
    layerGroupRef.current = group;

    return () => {
      map.remove();
      mapRef.current = null;
      layerGroupRef.current = null;
    };
  }, []);

  useEffect(() => {
    const map = mapRef.current;
    const group = layerGroupRef.current;
    if (!map || !group) return;

    group.clearLayers();

    const validRoute = historyPoints.filter((p) => p.fix_status !== "NO_FIX");
    if (validRoute.length >= 2) {
      const latlngs: L.LatLngExpression[] = validRoute.map((p) => [
        p.latitude,
        p.longitude,
      ]);
      L.polyline(latlngs, {
        color: "#38bdf8",
        weight: 4,
        opacity: 0.85,
      }).addTo(group);

      // Start marker
      const first = validRoute[0];
      L.circleMarker([first.latitude, first.longitude], {
        radius: 5,
        color: "#22c55e",
        fillColor: "#22c55e",
        fillOpacity: 1,
      })
        .bindTooltip(`Start (${first.timestamp})`)
        .addTo(group);
    }

    const boundsCoords: L.LatLngTuple[] = [];

    vehicles.forEach((v) => {
      const pt = v.latest_telemetry;
      if (pt.fix_status === "NO_FIX") return;

      const isSelected = v.vehicle_id === selectedVehicleId;
      const color =
        v.source === "simulated"
          ? isSelected
            ? "#f59e0b"
            : "#d97706"
          : isSelected
          ? "#10b981"
          : "#059669";

      const icon = L.divIcon({
        className: "vehicle-marker-icon",
        html: `<div class="marker-pin ${isSelected ? "selected" : ""}" style="border-color:${color};background:${color}">
                 <span>${v.vehicle_id.slice(-2)}</span>
               </div>`,
        iconSize: [32, 32],
        iconAnchor: [16, 16],
      });

      const marker = L.marker([pt.latitude, pt.longitude], { icon }).addTo(group);
      marker.bindPopup(
        `<div style="font-family:monospace;font-size:12px;">
           <strong>${v.vehicle_id}</strong> (${v.source.toUpperCase()})<br/>
           Status: ${v.status} | Fix: ${pt.fix_status}<br/>
           Pos: ${pt.latitude.toFixed(5)}, ${pt.longitude.toFixed(5)}<br/>
           Speed: ${pt.speed !== null ? pt.speed.toFixed(1) + " km/h" : "N/A"}<br/>
           Alt: ${pt.altitude.toFixed(1)} m
         </div>`
      );
      marker.on("click", () => onSelectVehicle(v.vehicle_id));
      boundsCoords.push([pt.latitude, pt.longitude]);
    });

    if (!hasAutoFittedRef.current && boundsCoords.length > 0) {
      if (validRoute.length >= 2) {
        map.fitBounds(
          validRoute.map((p) => [p.latitude, p.longitude] as L.LatLngTuple),
          { padding: [40, 40] }
        );
      } else {
        map.setView(boundsCoords[0], 13);
      }
      hasAutoFittedRef.current = true;
    }
  }, [vehicles, selectedVehicleId, historyPoints, onSelectVehicle]);

  const handleFitRoute = () => {
    const map = mapRef.current;
    if (!map) return;
    const validRoute = historyPoints.filter((p) => p.fix_status !== "NO_FIX");
    if (validRoute.length >= 2) {
      map.fitBounds(
        validRoute.map((p) => [p.latitude, p.longitude] as L.LatLngTuple),
        { padding: [40, 40] }
      );
    } else if (validRoute.length === 1) {
      map.setView([validRoute[0].latitude, validRoute[0].longitude], 14);
    }
  };

  return (
    <div className="map-wrapper">
      <div className="map-toolbar">
        <span className="map-title">Live Fleet Map (OpenStreetMap)</span>
        <button className="btn-secondary" onClick={handleFitRoute} type="button">
          Fit Route
        </button>
      </div>
      <div ref={containerRef} className="leaflet-container-box" />
    </div>
  );
}
