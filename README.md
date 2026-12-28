# STM32-Based IoT GPS Vehicle Tracking System

An end-to-end embedded IoT vehicle tracking platform built around **register-level STM32F4 C firmware** and the **SIM808 GSM/GPRS/GPS module**, paired with a **FastAPI + SQLite telemetry backend**, a **hardware-independent AT-command simulation environment**, and a **React + TypeScript + Leaflet fleet monitoring dashboard**.

> **Engineering Focus:** This project refactors and elevates an initial university System-on-Chip (SoC) STM32F4 + SIM808 project into a modular, non-blocking, testable embedded system while preserving direct CMSIS/register-level peripheral programming (no HAL rewrite, no RTOS).

---

## Key Features

### 1. Embedded Firmware (`firmware/`)
- **Register-Level Peripherals:** Direct `RCC`, `GPIOA`, `GPIOD`, `USART2` (`AF7`, 9600 bps @ 16 MHz HSI), and `SysTick` (1 ms timebase) configuration.
- **Interrupt-Driven UART RX + Ring Buffer:** `USART2_IRQHandler` handles `RXNE` and clears Overrun/Framing/Noise errors (`ORE`/`FE`/`NF`), pushing bytes into a lock-free static `RingBuffer_t` (512 bytes, zero `malloc`/`free`).
- **Deterministic AT Command Engine (`sim808.c`):** Bounded stack buffers, wrap-safe `SysTick` timeouts, `ERROR`/`+CME ERROR` handling, non-blocking `+CLIP:` incoming call URC detection, SMS `>` prompt handling, and SIM808 GPRS HTTP POST (`AT+SAPBR`, `AT+HTTPINIT`, `AT+HTTPDATA`, `AT+HTTPACTION=1`).
- **GPS Acquisition & Validation (`gps.c`):** Parses `+CGPSINF: 0,...` and `+CGNSINF:` frames while preserving empty CSV fields, converts NMEA `ddmm.mmmm` if needed, rejects `(0.0, 0.0)` and out-of-range coordinates, and classifies `NO_FIX` / `2D_FIX` / `3D_FIX`.
- **Non-Blocking State Machine & Retry Queue (`app.c`, `telemetry.c`):** Periodic acquisition, JSON serialization, and an 8-slot RAM store-and-forward retry queue.

### 2. Backend API (`backend/`)
- **FastAPI + SQLite:** Validates incoming telemetry (`-90..90` lat, `-180..180` lon, rejects Null Island when a fix is claimed), persists history, computes Haversine route distance, speed stats, and fix availability rate, and explicitly distinguishes `"source": "hardware"` from `"source": "simulated"`.

### 3. Hardware-Independent Simulation Mode (`simulator/`)
- Runs the **actual compiled C firmware** (`firmware/build/firmware_sim`) connected over UART pipes to a stateful Python `SIM808Emulator` (`simulator/sim808_emulator.py`) that simulates a vehicle moving along a Greater Tunis route (with periodic `NO_FIX` tunnel events) and forwards `AT+HTTPACTION=1` payloads to the FastAPI backend tagged `"source": "simulated"`.

### 4. Fleet Monitoring Dashboard (`dashboard/`)
- **React + TypeScript + Leaflet (OpenStreetMap):** Live vehicle list (`ONLINE` / `STALE` / `OFFLINE`), `HARDWARE` vs `SIMULATED` badges, interactive route polyline and vehicle markers, telemetry KPIs, and historical frame table.

---

## Project Structure

```text
stm32-iot-gps-vehicle-tracking/
├── firmware/
│   ├── Inc/                  # Register defs, ring_buffer, systick, gpio, uart, sim808, gps, telemetry, app
│   ├── Src/                  # Modular C implementation + main.c
│   ├── Tests/                # C unit tests (test_firmware.c) & host sim bridge (firmware_sim_bridge.c)
│   └── Makefile              # Host test/sim targets + arm-none-eabi-gcc check
├── backend/
│   ├── app/                  # FastAPI app, Pydantic models, SQLite persistence
│   ├── tests/                # Pytest API & validation suite
│   └── requirements.txt
├── simulator/
│   ├── sim808_emulator.py    # Stateful SIM808 AT & GPS route emulator
│   ├── run_simulation.py     # C firmware <-> SIM808Emulator <-> Backend runner
│   └── test_integration.py   # End-to-end integration test
├── dashboard/
│   └── src/                  # React + TypeScript + Leaflet fleet dashboard
└── docs/
    ├── architecture.md       # System, firmware module, and sequence diagrams
    └── hardware-wiring.md    # STM32F407 <-> SIM808 pinout & limitations
```

---

## Running Tests

### 1. Embedded C Firmware Unit Tests
```bash
make -C firmware test
```

### 2. Backend API Tests
```bash
backend/.venv/bin/pytest -v backend/tests/test_api.py
```

### 3. End-to-End Integration Test (C Firmware + SIM808 Emulator + Backend)
```bash
make -C firmware sim
backend/.venv/bin/pytest -v simulator/test_integration.py
```

### 4. Dashboard TypeScript & Production Build Check
```bash
npm --prefix dashboard run build
```

---

## Running the Live Simulation Demo

1. **Start the FastAPI backend:**
   ```bash
   backend/.venv/bin/uvicorn app.main:app --app-dir backend --port 8000
   ```
2. **Build & run the C firmware + SIM808 simulator:**
   ```bash
   make -C firmware sim
   python3 simulator/run_simulation.py --vehicle-id VH-STM32-SIM-01 --interval-ms 2000
   ```
3. **Start the React + Leaflet dashboard:**
   ```bash
   npm --prefix dashboard run dev
   ```
   Open `http://localhost:5173` in your browser.

---

## Honest Scope & Hardware Limitations

- **Verified:** All C firmware modules (register setup, ring buffer, SysTick wraparound timeouts, AT parser, GPS parser, JSON telemetry, retry queue), FastAPI validation/persistence, end-to-end C-to-SIM808-to-Backend integration, and TypeScript dashboard build have been executed and verified locally.
- **Not verified on physical bench:** Physical STM32F407 + SIM808 RF GPS acquisition, real SIM card cellular registration, and live carrier GPRS HTTP transmission were not tested due to lack of physical hardware during development. See [docs/hardware-wiring.md](docs/hardware-wiring.md).
