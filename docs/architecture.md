# System Architecture & Diagrams

## 1. End-to-End System Architecture

```mermaid
flowchart LR
    subgraph Embedded["Embedded Node (STM32F407 + SIM808)"]
        MCU["STM32F407 MCU\n(Register-Level C Firmware)"]
        SIM["SIM808 Module\n(GSM/GPRS + GPS)"]
        MCU -- "USART2 (PA2/PA3, 9600 bps)\nAT Commands + RXNE IRQ" --> SIM
    end

    subgraph Simulation["Hardware-Independent Simulation Mode"]
        FW_SIM["Compiled C Firmware\n(firmware_sim host bridge)"]
        EMU["SIM808 AT Emulator\n(RouteSimulator + CGPSINF)"]
        FW_SIM <-- "UART Pipe\n(AT Commands)" --> EMU
    end

    subgraph Cloud["Backend & Storage"]
        API["FastAPI REST API\n(/api/telemetry, /api/vehicles)"]
        DB[("SQLite Database\n(telemetry table)")]
        API --> DB
    end

    subgraph UI["Fleet Monitoring Dashboard"]
        WEB["React + TypeScript + Leaflet\n(OpenStreetMap + Route History)"]
    end

    SIM -- "GPRS HTTP POST\n(source: hardware)" --> API
    EMU -- "HTTP POST\n(source: simulated)" --> API
    API -- "JSON Polling" --> WEB
```

## 2. STM32F4 Firmware Module Architecture

```mermaid
flowchart TD
    MAIN["main.c\n(Peripheral Init + Superloop)"] --> APP["app.c / app.h\n(Non-Blocking State Machine)"]
    APP --> SIM808["sim808.c / sim808.h\n(AT Engine, URC +CLIP, GPRS HTTP)"]
    APP --> GPS["gps.c / gps.h\n(CGPSINF/CGNSINF Parser & Validation)"]
    APP --> TEL["telemetry.c / telemetry.h\n(JSON Serializer + Offline Retry Queue)"]
    APP --> GPIO["gpio.c / gpio.h\n(PD12-PD15 Status LEDs)"]

    SIM808 --> UART["uart.c / uart.h\n(USART2 IRQ + Register Config)"]
    SIM808 --> SYSTICK["systick.c / systick.h\n(1 ms Tick + Wrap-Safe Timeouts)"]
    UART --> RB["ring_buffer.c / ring_buffer.h\n(Lock-Free Circular RX Buffer)"]
    UART --> REGS["stm32f4_regs.h\n(CMSIS / Host-Test Register Map)"]
    GPIO --> REGS
    SYSTICK --> REGS
```

## 3. Telemetry Acquisition & Transmission Sequence

```mermaid
sequenceDiagram
    participant App as App State Machine
    participant GPS as GPS Driver
    participant SIM as SIM808 AT Engine
    participant Mod as SIM808 (Real or Emulator)
    participant API as FastAPI Backend

    App->>SIM: SIM808_Init() [AT, ATE0, CLIP, CMGF]
    SIM->>Mod: AT commands over USART2
    Mod-->>SIM: OK (via USART2_IRQHandler -> RingBuffer)
    App->>GPS: GPS_Enable() [AT+CGPSPWR=1]
    loop Every sample_interval_ms
        App->>GPS: GPS_QueryInfo()
        GPS->>Mod: AT+CGPSINF=0
        Mod-->>GPS: +CGPSINF: 0,lat,lon,alt,utc,ttff,sats,speed,course
        GPS->>GPS: Validate bounds & fix_status (NO_FIX / 2D / 3D)
        App->>App: Push Telemetry_Packet_t to Retry Queue
        App->>SIM: SIM808_GPRS_HttpPost(apn, url, json)
        SIM->>Mod: AT+SAPBR / AT+HTTPINIT / AT+HTTPDATA / AT+HTTPACTION=1
        Mod->>API: POST /api/telemetry
        API-->>Mod: 201 Created
        Mod-->>SIM: +HTTPACTION: 1,200,len
    end
```
