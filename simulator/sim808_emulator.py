import json
import math
import time
from dataclasses import dataclass
from datetime import datetime, timezone
from typing import Callable, List, Optional, Tuple


@dataclass
class Waypoint:
    lat: float
    lon: float
    alt_m: float
    speed_kmh: float


# Realistic urban & coastal route in Greater Tunis, Tunisia
DEFAULT_TUNIS_ROUTE: List[Waypoint] = [
    Waypoint(36.8002, 10.1865, 12.0, 28.0),  # Avenue Habib Bourguiba
    Waypoint(36.8085, 10.1842, 14.0, 35.0),  # Place Pasteur
    Waypoint(36.8189, 10.1975, 8.0, 48.0),   # Avenue Mohamed V -> Lac 1
    Waypoint(36.8325, 10.2280, 5.0, 62.0),   # Les Berges du Lac 1
    Waypoint(36.8428, 10.2560, 4.0, 68.0),   # Les Berges du Lac 2
    Waypoint(36.8542, 10.2915, 7.0, 55.0),   # Route de la Marsa
    Waypoint(36.8780, 10.3240, 18.0, 42.0),  # La Marsa Corniche
    Waypoint(36.8520, 10.3230, 24.0, 36.0),  # Carthage
    Waypoint(36.8290, 10.2650, 9.0, 58.0),   # Return via Lac 2
    Waypoint(36.8065, 10.2050, 11.0, 40.0),  # Return toward Tunis Centre
]


class RouteSimulator:
    """Interpolates a vehicle moving continuously along a GPS waypoint loop."""

    def __init__(
        self,
        route: Optional[List[Waypoint]] = None,
        steps_per_segment: int = 4,
        simulate_tunnel_no_fix: bool = True,
    ) -> None:
        self.route = route or DEFAULT_TUNIS_ROUTE
        self.steps_per_segment = max(1, steps_per_segment)
        self.simulate_tunnel_no_fix = simulate_tunnel_no_fix
        self.step_index = 0

    def next_fix(self) -> Tuple[bool, float, float, float, float, int, str]:
        """Returns (has_fix, lat, lon, alt_m, speed_kmh, satellites, utc_str)."""
        now_utc = datetime.now(timezone.utc).strftime("%Y%m%d%H%M%S.000")
        idx = self.step_index
        self.step_index += 1

        # Periodically simulate a brief GPS tunnel / urban canyon loss of fix
        if self.simulate_tunnel_no_fix and idx > 0 and (idx % 18 == 0):
            return (False, 0.0, 0.0, 0.0, 0.0, 0, now_utc)

        total_segments = len(self.route)
        seg = (idx // self.steps_per_segment) % total_segments
        frac = (idx % self.steps_per_segment) / float(self.steps_per_segment)

        wp_a = self.route[seg]
        wp_b = self.route[(seg + 1) % total_segments]

        lat = wp_a.lat + (wp_b.lat - wp_a.lat) * frac
        lon = wp_a.lon + (wp_b.lon - wp_a.lon) * frac
        alt = wp_a.alt_m + (wp_b.alt_m - wp_a.alt_m) * frac
        speed = wp_a.speed_kmh + (wp_b.speed_kmh - wp_a.speed_kmh) * frac
        sats = 7 + (idx % 4)  # 7..10 satellites

        return (True, lat, lon, alt, speed, sats, now_utc)


class SIM808Emulator:
    """
    Stateful AT-command emulator for the SIM808 GSM/GPRS/GPS module.
    Processes AT commands line-by-line and invokes `http_post_handler`
    when the firmware executes AT+HTTPACTION=1.
    """

    def __init__(
        self,
        route_sim: Optional[RouteSimulator] = None,
        http_post_handler: Optional[Callable[[str, dict], int]] = None,
    ) -> None:
        self.route_sim = route_sim or RouteSimulator()
        self.http_post_handler = http_post_handler
        self.gps_powered = False
        self.echo = True
        self.http_url = ""
        self.pending_http_bytes = 0
        self.http_buffer = bytearray()

    def process_bytes(self, data: bytes) -> bytes:
        """Feed raw UART TX bytes from firmware and return SIM808 RX response bytes."""
        responses = bytearray()

        # If currently receiving AT+HTTPDATA payload bytes
        idx = 0
        while idx < len(data):
            if self.pending_http_bytes > 0:
                take = min(self.pending_http_bytes, len(data) - idx)
                self.http_buffer.extend(data[idx : idx + take])
                self.pending_http_bytes -= take
                idx += take
                if self.pending_http_bytes == 0:
                    responses.extend(b"OK\r\n")
                continue

            # Accumulate line up to \n or \r
            nl = -1
            for j in range(idx, len(data)):
                if data[j : j + 1] in (b"\n", b"\r"):
                    nl = j
                    break
            if nl == -1:
                # Partial line not terminated yet; caller should pass complete lines or buffer
                line_bytes = data[idx:]
                idx = len(data)
            else:
                line_bytes = data[idx:nl]
                idx = nl + 1
                if data[nl : nl + 1] == b"\r" and idx < len(data) and data[idx : idx + 1] == b"\n":
                    idx += 1

            line = line_bytes.decode("ascii", errors="ignore").strip()
            if not line:
                continue
            responses.extend(self._handle_at_line(line).encode("ascii"))

        return bytes(responses)

    def _handle_at_line(self, cmd: str) -> str:
        upper = cmd.upper()

        if upper == "AT":
            return "OK\r\n"
        if upper == "ATE0":
            self.echo = False
            return "OK\r\n"
        if upper == "ATE1":
            self.echo = True
            return "OK\r\n"
        if upper.startswith(("AT+CLIP=", "AT+CNMI=", "AT+CMGF=", "AT&W", "AT+SAPBR=", "AT+HTTPINIT")):
            return "OK\r\n"
        if upper == "AT+HTTPTERM":
            return "OK\r\n"
        if upper == "AT+CGPSPWR=1":
            self.gps_powered = True
            return "OK\r\n"
        if upper == "AT+CGPSPWR=0":
            self.gps_powered = False
            return "OK\r\n"
        if upper == "AT+CGPSINF=0":
            if not self.gps_powered:
                return "ERROR\r\n"
            has_fix, lat, lon, alt, speed, sats, utc = self.route_sim.next_fix()
            if not has_fix:
                return f"+CGPSINF: 0,,,,{utc},0,0,0.0,0.0\r\nOK\r\n"
            return (
                f"+CGPSINF: 0,{lat:.6f},{lon:.6f},{alt:.2f},"
                f"{utc},1,{sats},{speed:.2f},90.0\r\nOK\r\n"
            )
        if upper.startswith("AT+HTTPPARA=\"URL\",\""):
            self.http_url = cmd.split('"')[3]
            return "OK\r\n"
        if upper.startswith("AT+HTTPPARA="):
            return "OK\r\n"
        if upper.startswith("AT+HTTPDATA="):
            params = cmd.split("=")[1].split(",")
            self.pending_http_bytes = int(params[0])
            self.http_buffer = bytearray()
            return "DOWNLOAD\r\n"
        if upper == "AT+HTTPACTION=1":
            status = 200
            if self.http_post_handler is not None:
                try:
                    payload = json.loads(self.http_buffer.decode("utf-8"))
                    # Enforce simulated source tag so simulated data never masquerades as hardware
                    payload["source"] = "simulated"
                    status = self.http_post_handler(self.http_url, payload)
                except Exception:
                    status = 500
            return f"+HTTPACTION: 1,{status},64\r\nOK\r\n"

        return "OK\r\n"
