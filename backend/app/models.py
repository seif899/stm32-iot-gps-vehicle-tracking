from datetime import datetime
from enum import Enum
from typing import List, Optional
from pydantic import BaseModel, Field, model_validator


class FixStatus(str, Enum):
    NO_FIX = "NO_FIX"
    FIX_2D = "2D_FIX"
    FIX_3D = "3D_FIX"


class TelemetrySource(str, Enum):
    HARDWARE = "hardware"
    SIMULATED = "simulated"


class TelemetryIn(BaseModel):
    vehicle_id: str = Field(..., min_length=1, max_length=64)
    latitude: float = Field(..., ge=-90.0, le=90.0)
    longitude: float = Field(..., ge=-180.0, le=180.0)
    altitude: float = Field(default=0.0, ge=-500.0, le=20000.0)
    speed: Optional[float] = Field(default=None, ge=0.0, le=500.0)
    satellites: Optional[int] = Field(default=None, ge=0, le=64)
    fix_status: FixStatus
    timestamp: datetime
    seq: Optional[int] = Field(default=None, ge=0)
    source: TelemetrySource = Field(default=TelemetrySource.HARDWARE)

    @model_validator(mode="after")
    def validate_fix_coordinates(self) -> "TelemetryIn":
        if self.fix_status != FixStatus.NO_FIX:
            if abs(self.latitude) < 1e-6 and abs(self.longitude) < 1e-6:
                raise ValueError("Coordinates (0.0, 0.0) are invalid when fix_status is not NO_FIX")
        return self


class TelemetryOut(BaseModel):
    id: int
    vehicle_id: str
    latitude: float
    longitude: float
    altitude: float
    speed: Optional[float]
    satellites: Optional[int]
    fix_status: FixStatus
    timestamp: str
    received_at: str
    seq: Optional[int]
    source: TelemetrySource


class ConnectionStatus(str, Enum):
    ONLINE = "ONLINE"
    STALE = "STALE"
    OFFLINE = "OFFLINE"


class VehicleSummary(BaseModel):
    vehicle_id: str
    source: TelemetrySource
    status: ConnectionStatus
    last_seen: str
    total_points: int
    latest_telemetry: TelemetryOut


class HistoryStats(BaseModel):
    total_points: int
    valid_fix_points: int
    fix_rate_pct: float
    total_distance_km: float
    avg_speed_kmh: float
    max_speed_kmh: float


class VehicleHistoryOut(BaseModel):
    vehicle_id: str
    stats: HistoryStats
    points: List[TelemetryOut]
