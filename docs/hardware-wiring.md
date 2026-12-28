# Hardware Wiring & Target Notes

## STM32F407 Discovery <-> SIM808 Connections

| STM32F407 Pin | Peripheral / Function | SIM808 Pin | Notes |
|---|---|---|---|
| `PA2` | `USART2_TX` (AF7) | `RXD` | 3.3V UART TX from MCU to SIM808 RX |
| `PA3` | `USART2_RX` (AF7) | `TXD` | 3.3V UART RX from SIM808 TX (internal pull-up enabled) |
| `GND` | Common Ground | `GND` | Must share common reference |
| `PD12` | GPIO Output | — | Onboard Green LED: System / Modem Ready |
| `PD13` | GPIO Output | — | Onboard Orange LED: Valid GPS Fix (`2D_FIX` / `3D_FIX`) |
| `PD14` | GPIO Output | — | Onboard Red LED: AT / Communication Error |
| `PD15` | GPIO Output | — | Onboard Blue LED: Telemetry Transmit Activity |

### Power Supply Considerations
- The SIM808 GSM transmitter draws **up to 2 A peak current bursts** during cellular registration and GPRS transmission.
- Do **not** power the SIM808 module from the STM32F407 Discovery 3.3V/5V USB rail directly; use a dedicated 5V/2A (or Li-Ion 3.7V–4.2V) supply with bulk decoupling capacitors and a common ground.

### Implemented vs. Simulated Hardware Scope
- **Verified locally (host C compilation + unit tests + emulator integration):**
  - Register-level `RCC`, `GPIOA`, `GPIOD`, `USART2`, and `SysTick` initialization logic (`stm32f4_regs.h` layout).
  - Interrupt-driven RX ring buffer, overrun error (`ORE`) clearing, wrap-safe timeouts, AT command parser, `+CLIP:` URC call detection, `+CGPSINF` / `+CGNSINF` GPS parsing, coordinate validation, JSON serialization, and retry queue.
- **Not verified on physical bench (no physical STM32F4 / SIM808 hardware available during development):**
  - Physical RF GPS cold-start Time-To-First-Fix (TTFF), real cellular tower registration (`AT+CREG?`), and live carrier GPRS APN connectivity.
  - Cross-compilation with `arm-none-eabi-gcc` (no ARM toolchain installed in the current Linux environment; `Makefile` includes an `arm-check` target for STM32CubeIDE / ARM GCC).
