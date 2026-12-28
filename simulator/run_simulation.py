#!/usr/bin/env python3
"""
End-to-end simulation runner for the STM32F4 + SIM808 Vehicle Tracking System.

Spawns the compiled C firmware (`firmware/build/firmware_sim`) and connects its
UART2 AT-command stream to the Python SIM808Emulator, forwarding simulated
telemetry to the FastAPI backend with `"source": "simulated"`.
"""

import argparse
import os
import subprocess
import sys
import threading
import time
import urllib.error
import urllib.request
import json

from sim808_emulator import RouteSimulator, SIM808Emulator


def post_to_backend(url: str, payload: dict) -> int:
    body = json.dumps(payload).encode("utf-8")
    req = urllib.request.Request(
        url,
        data=body,
        headers={"Content-Type": "application/json"},
        method="POST",
    )
    try:
        with urllib.request.urlopen(req, timeout=5) as resp:
            return resp.status
    except urllib.error.HTTPError as e:
        print(f"[sim] Backend HTTP error {e.code}: {e.read().decode()}", file=sys.stderr)
        return e.code
    except Exception as exc:
        print(f"[sim] Backend unreachable ({url}): {exc}", file=sys.stderr)
        return 503


def run_firmware_backed_sim(
    firmware_bin: str,
    vehicle_id: str,
    backend_url: str,
    interval_ms: int,
    duration_sec: float,
) -> None:
    emu = SIM808Emulator(
        route_sim=RouteSimulator(steps_per_segment=3, simulate_tunnel_no_fix=True),
        http_post_handler=lambda url, payload: post_to_backend(backend_url, payload),
    )

    proc = subprocess.Popen(
        [firmware_bin, vehicle_id, backend_url, str(interval_ms)],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=sys.stderr,
        bufsize=0,
    )

    stop_event = threading.Event()

    def pump() -> None:
        buf = bytearray()
        assert proc.stdout is not None
        assert proc.stdin is not None
        while not stop_event.is_set():
            ch = proc.stdout.read(1)
            if not ch:
                break
            if emu.pending_http_bytes > 0:
                resp = emu.process_bytes(ch)
                if resp:
                    proc.stdin.write(resp)
                    proc.stdin.flush()
                continue

            buf.extend(ch)
            if ch == b"\n":
                line = bytes(buf)
                buf.clear()
                resp = emu.process_bytes(line)
                if resp:
                    proc.stdin.write(resp)
                    proc.stdin.flush()

    t = threading.Thread(target=pump, daemon=True)
    t.start()

    try:
        if duration_sec > 0:
            time.sleep(duration_sec)
        else:
            while proc.poll() is None:
                time.sleep(0.5)
    except KeyboardInterrupt:
        print("\n[sim] Stopping simulation...")
    finally:
        stop_event.set()
        proc.terminate()
        try:
            proc.wait(timeout=2)
        except subprocess.TimeoutExpired:
            proc.kill()


def main() -> None:
    default_fw = os.path.abspath(
        os.path.join(os.path.dirname(__file__), "..", "firmware", "build", "firmware_sim")
    )
    parser = argparse.ArgumentParser(description="STM32 + SIM808 Vehicle Tracking Simulator")
    parser.add_argument("--vehicle-id", default="VH-STM32-SIM-01")
    parser.add_argument("--backend-url", default="http://127.0.0.1:8000/api/telemetry")
    parser.add_argument("--interval-ms", type=int, default=2000)
    parser.add_argument("--duration", type=float, default=0.0, help="0 = run until Ctrl+C")
    parser.add_argument("--firmware-bin", default=default_fw)
    args = parser.parse_args()

    if not os.path.exists(args.firmware_bin):
        print(
            f"[sim] Firmware binary not found at {args.firmware_bin}. "
            "Build it with: make -C firmware sim",
            file=sys.stderr,
        )
        sys.exit(1)

    print(f"[sim] Running C firmware ({args.firmware_bin}) <-> SIM808Emulator -> {args.backend_url}")
    run_firmware_backed_sim(
        args.firmware_bin,
        args.vehicle_id,
        args.backend_url,
        args.interval_ms,
        args.duration,
    )


if __name__ == "__main__":
    main()
