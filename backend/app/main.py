from contextlib import asynccontextmanager
from typing import List

from fastapi import FastAPI, HTTPException, Query
from fastapi.middleware.cors import CORSMiddleware

from .database import (
    get_latest_telemetry,
    get_vehicle_history,
    init_db,
    insert_telemetry,
    list_vehicles,
)
from .models import TelemetryIn, TelemetryOut, VehicleHistoryOut, VehicleSummary


@asynccontextmanager
async def lifespan(app: FastAPI):
    init_db()
    yield


app = FastAPI(
    title="STM32 IoT GPS Vehicle Tracking API",
    description=(
        "Lightweight telemetry ingestion and fleet monitoring backend for the "
        "STM32F4 + SIM808 vehicle tracking system. Distinguishes hardware and simulated sources."
    ),
    version="1.0.0",
    lifespan=lifespan,
)

app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_credentials=True,
    allow_methods=["*"],
    allow_headers=["*"],
)


@app.get("/api/health")
def health_check():
    return {"status": "ok", "service": "stm32-iot-gps-tracker"}


@app.post("/api/telemetry", response_model=TelemetryOut, status_code=201)
def ingest_telemetry(payload: TelemetryIn):
    return insert_telemetry(payload)


@app.get("/api/vehicles", response_model=List[VehicleSummary])
def get_vehicles():
    return list_vehicles()


@app.get("/api/vehicles/{vehicle_id}", response_model=VehicleSummary)
def get_vehicle_detail(vehicle_id: str):
    vehicles = list_vehicles()
    for v in vehicles:
        if v.vehicle_id == vehicle_id:
            return v
    raise HTTPException(status_code=404, detail=f"Vehicle '{vehicle_id}' not found")


@app.get("/api/vehicles/{vehicle_id}/latest", response_model=TelemetryOut)
def get_vehicle_latest(vehicle_id: str):
    latest = get_latest_telemetry(vehicle_id)
    if latest is None:
        raise HTTPException(status_code=404, detail=f"Vehicle '{vehicle_id}' not found")
    return latest


@app.get("/api/vehicles/{vehicle_id}/history", response_model=VehicleHistoryOut)
def get_vehicle_history_endpoint(
    vehicle_id: str,
    limit: int = Query(default=200, ge=1, le=2000),
):
    history = get_vehicle_history(vehicle_id, limit=limit)
    if history is None:
        raise HTTPException(status_code=404, detail=f"Vehicle '{vehicle_id}' not found")
    return history
