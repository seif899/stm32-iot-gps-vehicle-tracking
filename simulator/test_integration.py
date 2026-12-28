import os
import sys
import tempfile
import threading
import time
import socket
import uvicorn

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "backend")))
sys.path.insert(0, os.path.abspath(os.path.dirname(__file__)))

_tmp_db = tempfile.NamedTemporaryFile(suffix=".db", delete=False)
_tmp_db.close()
os.environ["TRACKER_DB_PATH"] = _tmp_db.name

from app.database import init_db, list_vehicles, get_vehicle_history  # noqa: E402
from app.main import app  # noqa: E402
from run_simulation import run_firmware_backed_sim  # noqa: E402


def _find_free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def test_c_firmware_to_sim808_to_backend_integration():
    os.environ["TRACKER_DB_PATH"] = _tmp_db.name
    init_db(_tmp_db.name)
    port = _find_free_port()
    config = uvicorn.Config(app, host="127.0.0.1", port=port, log_level="warning")
    server = uvicorn.Server(config)

    srv_thread = threading.Thread(target=server.run, daemon=True)
    srv_thread.start()

    # Wait for server startup
    for _ in range(30):
        if server.started:
            break
        time.sleep(0.1)
    assert server.started

    fw_bin = os.path.abspath(
        os.path.join(os.path.dirname(__file__), "..", "firmware", "build", "firmware_sim")
    )
    assert os.path.exists(fw_bin), f"Missing {fw_bin}"

    run_firmware_backed_sim(
        firmware_bin=fw_bin,
        vehicle_id="VH-INT-01",
        backend_url=f"http://127.0.0.1:{port}/api/telemetry",
        interval_ms=500,
        duration_sec=3.0,
    )

    server.should_exit = True
    srv_thread.join(timeout=3)

    vehicles = list_vehicles(_tmp_db.name)
    assert len(vehicles) == 1
    assert vehicles[0].vehicle_id == "VH-INT-01"
    assert vehicles[0].source.value == "simulated"
    assert vehicles[0].total_points >= 2

    hist = get_vehicle_history("VH-INT-01", db_path=_tmp_db.name)
    assert hist is not None
    assert hist.stats.valid_fix_points >= 2
    assert all(p.source.value == "simulated" for p in hist.points)
