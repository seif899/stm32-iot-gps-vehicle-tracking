import os
import sys
import tempfile
import pytest
from fastapi.testclient import TestClient

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

# Configure isolated temporary SQLite DB before importing app
_tmp_db = tempfile.NamedTemporaryFile(suffix=".db", delete=False)
_tmp_db.close()
os.environ["TRACKER_DB_PATH"] = _tmp_db.name

from app.database import init_db  # noqa: E402
from app.main import app  # noqa: E402


@pytest.fixture(autouse=True)
def reset_db():
    os.environ["TRACKER_DB_PATH"] = _tmp_db.name
    if os.path.exists(_tmp_db.name):
        os.remove(_tmp_db.name)
    init_db(_tmp_db.name)
    yield


client = TestClient(app)


def test_health_endpoint():
    res = client.get("/api/health")
    assert res.status_code == 200
    assert res.json()["status"] == "ok"


def test_ingest_and_retrieve_telemetry():
    payload = {
        "vehicle_id": "VH-STM32-01",
        "latitude": 36.8065,
        "longitude": 10.1815,
        "altitude": 14.2,
        "speed": 42.5,
        "satellites": 8,
        "fix_status": "3D_FIX",
        "timestamp": "2026-12-28T15:00:00Z",
        "seq": 1,
        "source": "hardware",
    }
    res = client.post("/api/telemetry", json=payload)
    assert res.status_code == 201
    body = res.json()
    assert body["vehicle_id"] == "VH-STM32-01"
    assert body["source"] == "hardware"
    assert body["fix_status"] == "3D_FIX"

    # Vehicles list
    v_res = client.get("/api/vehicles")
    assert v_res.status_code == 200
    vehicles = v_res.json()
    assert len(vehicles) == 1
    assert vehicles[0]["vehicle_id"] == "VH-STM32-01"
    assert vehicles[0]["status"] == "ONLINE"

    # Latest endpoint
    latest_res = client.get("/api/vehicles/VH-STM32-01/latest")
    assert latest_res.status_code == 200
    assert latest_res.json()["latitude"] == pytest.approx(36.8065)


def test_reject_invalid_coordinates():
    # Out-of-bounds latitude
    bad_lat = {
        "vehicle_id": "VH-BAD",
        "latitude": 95.0,
        "longitude": 10.0,
        "altitude": 0.0,
        "fix_status": "3D_FIX",
        "timestamp": "2026-12-28T15:00:00Z",
    }
    assert client.post("/api/telemetry", json=bad_lat).status_code == 422

    # Out-of-bounds longitude
    bad_lon = {
        "vehicle_id": "VH-BAD",
        "latitude": 36.8,
        "longitude": -185.0,
        "altitude": 0.0,
        "fix_status": "3D_FIX",
        "timestamp": "2026-12-28T15:00:00Z",
    }
    assert client.post("/api/telemetry", json=bad_lon).status_code == 422

    # Null Island with 3D_FIX rejected
    null_island = {
        "vehicle_id": "VH-BAD",
        "latitude": 0.0,
        "longitude": 0.0,
        "altitude": 0.0,
        "fix_status": "3D_FIX",
        "timestamp": "2026-12-28T15:00:00Z",
    }
    assert client.post("/api/telemetry", json=null_island).status_code == 422

    # Null Island with NO_FIX is allowed (explicitly records loss of fix)
    no_fix = dict(null_island, fix_status="NO_FIX")
    assert client.post("/api/telemetry", json=no_fix).status_code == 201


def test_historical_positions_and_stats():
    points = [
        (36.8065, 10.1815, 30.0, "3D_FIX", "2026-12-28T15:00:00Z", 1),
        (36.8150, 10.1900, 45.0, "3D_FIX", "2026-12-28T15:01:00Z", 2),
        (0.0, 0.0, 0.0, "NO_FIX", "2026-12-28T15:02:00Z", 3),
        (36.8250, 10.2010, 50.0, "3D_FIX", "2026-12-28T15:03:00Z", 4),
    ]
    for lat, lon, spd, fix, ts, seq in points:
        res = client.post(
            "/api/telemetry",
            json={
                "vehicle_id": "VH-SIM-01",
                "latitude": lat,
                "longitude": lon,
                "altitude": 10.0,
                "speed": spd,
                "satellites": 7 if fix != "NO_FIX" else 0,
                "fix_status": fix,
                "timestamp": ts,
                "seq": seq,
                "source": "simulated",
            },
        )
        assert res.status_code == 201

    hist_res = client.get("/api/vehicles/VH-SIM-01/history")
    assert hist_res.status_code == 200
    data = hist_res.json()
    assert data["vehicle_id"] == "VH-SIM-01"
    assert len(data["points"]) == 4
    assert data["stats"]["total_points"] == 4
    assert data["stats"]["valid_fix_points"] == 3
    assert data["stats"]["fix_rate_pct"] == pytest.approx(75.0)
    assert data["stats"]["total_distance_km"] > 2.0
    assert data["stats"]["max_speed_kmh"] == pytest.approx(50.0)


def test_unknown_vehicle_returns_404():
    assert client.get("/api/vehicles/UNKNOWN/latest").status_code == 404
    assert client.get("/api/vehicles/UNKNOWN/history").status_code == 404
