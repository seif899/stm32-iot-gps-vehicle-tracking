import math
import os
import sqlite3
from datetime import datetime, timezone
from typing import List, Optional

from .models import (
    ConnectionStatus,
    FixStatus,
    HistoryStats,
    TelemetryIn,
    TelemetryOut,
    TelemetrySource,
    VehicleHistoryOut,
    VehicleSummary,
)

DEFAULT_DB_PATH = os.environ.get(
    "TRACKER_DB_PATH",
    os.path.join(os.path.dirname(os.path.dirname(__file__)), "tracker.db"),
)


def _resolve_db_path(db_path: Optional[str] = None) -> str:
    if db_path:
        return db_path
    return os.environ.get("TRACKER_DB_PATH", DEFAULT_DB_PATH)


def get_connection(db_path: Optional[str] = None) -> sqlite3.Connection:
    path = _resolve_db_path(db_path)
    conn = sqlite3.connect(path, check_same_thread=False)
    conn.row_factory = sqlite3.Row
    return conn


def init_db(db_path: Optional[str] = None) -> None:
    conn = get_connection(db_path)
    try:
        conn.execute(
            """
            CREATE TABLE IF NOT EXISTS telemetry (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                vehicle_id TEXT NOT NULL,
                latitude REAL NOT NULL,
                longitude REAL NOT NULL,
                altitude REAL NOT NULL,
                speed REAL,
                satellites INTEGER,
                fix_status TEXT NOT NULL,
                timestamp TEXT NOT NULL,
                received_at TEXT NOT NULL,
                seq INTEGER,
                source TEXT NOT NULL
            )
            """
        )
        conn.execute(
            """
            CREATE INDEX IF NOT EXISTS idx_telemetry_vehicle_time
            ON telemetry (vehicle_id, id DESC)
            """
        )
        conn.commit()
    finally:
        conn.close()


def _row_to_telemetry(row: sqlite3.Row) -> TelemetryOut:
    return TelemetryOut(
        id=row["id"],
        vehicle_id=row["vehicle_id"],
        latitude=row["latitude"],
        longitude=row["longitude"],
        altitude=row["altitude"],
        speed=row["speed"],
        satellites=row["satellites"],
        fix_status=FixStatus(row["fix_status"]),
        timestamp=row["timestamp"],
        received_at=row["received_at"],
        seq=row["seq"],
        source=TelemetrySource(row["source"]),
    )


def _compute_connection_status(received_at_iso: str) -> ConnectionStatus:
    try:
        dt = datetime.fromisoformat(received_at_iso.replace("Z", "+00:00"))
        if dt.tzinfo is None:
            dt = dt.replace(tzinfo=timezone.utc)
        age_sec = (datetime.now(timezone.utc) - dt).total_seconds()
    except ValueError:
        return ConnectionStatus.OFFLINE

    if age_sec <= 30.0:
        return ConnectionStatus.ONLINE
    if age_sec <= 300.0:
        return ConnectionStatus.STALE
    return ConnectionStatus.OFFLINE


def _haversine_km(lat1: float, lon1: float, lat2: float, lon2: float) -> float:
    r = 6371.0
    p1 = math.radians(lat1)
    p2 = math.radians(lat2)
    dp = math.radians(lat2 - lat1)
    dl = math.radians(lon2 - lon1)
    a = math.sin(dp / 2.0) ** 2 + math.cos(p1) * math.cos(p2) * math.sin(dl / 2.0) ** 2
    return 2.0 * r * math.atan2(math.sqrt(a), math.sqrt(1.0 - a))


def insert_telemetry(data: TelemetryIn, db_path: Optional[str] = None) -> TelemetryOut:
    received_at = datetime.now(timezone.utc).isoformat().replace("+00:00", "Z")
    ts_str = data.timestamp.astimezone(timezone.utc).isoformat().replace("+00:00", "Z")

    conn = get_connection(db_path)
    try:
        cur = conn.execute(
            """
            INSERT INTO telemetry (
                vehicle_id, latitude, longitude, altitude, speed,
                satellites, fix_status, timestamp, received_at, seq, source
            ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
            """,
            (
                data.vehicle_id,
                data.latitude,
                data.longitude,
                data.altitude,
                data.speed,
                data.satellites,
                data.fix_status.value,
                ts_str,
                received_at,
                data.seq,
                data.source.value,
            ),
        )
        conn.commit()
        row = conn.execute(
            "SELECT * FROM telemetry WHERE id = ?", (cur.lastrowid,)
        ).fetchone()
        return _row_to_telemetry(row)
    finally:
        conn.close()


def list_vehicles(db_path: Optional[str] = None) -> List[VehicleSummary]:
    conn = get_connection(db_path)
    try:
        rows = conn.execute(
            """
            SELECT t.*, stats.total_points
            FROM telemetry t
            INNER JOIN (
                SELECT vehicle_id, MAX(id) AS max_id, COUNT(*) AS total_points
                FROM telemetry
                GROUP BY vehicle_id
            ) stats ON t.id = stats.max_id
            ORDER BY t.id DESC
            """
        ).fetchall()

        result: List[VehicleSummary] = []
        for row in rows:
            tel = _row_to_telemetry(row)
            result.append(
                VehicleSummary(
                    vehicle_id=tel.vehicle_id,
                    source=tel.source,
                    status=_compute_connection_status(tel.received_at),
                    last_seen=tel.received_at,
                    total_points=row["total_points"],
                    latest_telemetry=tel,
                )
            )
        return result
    finally:
        conn.close()


def get_latest_telemetry(
    vehicle_id: str, db_path: Optional[str] = None
) -> Optional[TelemetryOut]:
    conn = get_connection(db_path)
    try:
        row = conn.execute(
            "SELECT * FROM telemetry WHERE vehicle_id = ? ORDER BY id DESC LIMIT 1",
            (vehicle_id,),
        ).fetchone()
        return _row_to_telemetry(row) if row else None
    finally:
        conn.close()


def get_vehicle_history(
    vehicle_id: str,
    limit: int = 200,
    db_path: Optional[str] = None,
) -> Optional[VehicleHistoryOut]:
    conn = get_connection(db_path)
    try:
        rows = conn.execute(
            """
            SELECT * FROM (
                SELECT * FROM telemetry
                WHERE vehicle_id = ?
                ORDER BY id DESC
                LIMIT ?
            ) sub
            ORDER BY id ASC
            """,
            (vehicle_id, limit),
        ).fetchall()

        if not rows:
            return None

        points = [_row_to_telemetry(r) for r in rows]
        valid_points = [p for p in points if p.fix_status != FixStatus.NO_FIX]

        total_distance_km = 0.0
        for i in range(1, len(valid_points)):
            total_distance_km += _haversine_km(
                valid_points[i - 1].latitude,
                valid_points[i - 1].longitude,
                valid_points[i].latitude,
                valid_points[i].longitude,
            )

        speeds = [p.speed for p in valid_points if p.speed is not None]
        avg_speed = sum(speeds) / len(speeds) if speeds else 0.0
        max_speed = max(speeds) if speeds else 0.0
        fix_rate = (len(valid_points) / len(points)) * 100.0 if points else 0.0

        stats = HistoryStats(
            total_points=len(points),
            valid_fix_points=len(valid_points),
            fix_rate_pct=round(fix_rate, 1),
            total_distance_km=round(total_distance_km, 3),
            avg_speed_kmh=round(avg_speed, 2),
            max_speed_kmh=round(max_speed, 2),
        )
        return VehicleHistoryOut(vehicle_id=vehicle_id, stats=stats, points=points)
    finally:
        conn.close()
