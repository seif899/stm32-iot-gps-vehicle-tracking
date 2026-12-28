#define _POSIX_C_SOURCE 200809L
#include "app.h"
#include "gpio.h"
#include "stm32f4_regs.h"
#include "systick.h"
#include "uart.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

/**
 * @file firmware_sim_bridge.c
 * @brief Host simulation bridge connecting the real STM32F4 C firmware
 *        (App_Step, SIM808 AT engine, GPS parser, Telemetry serializer)
 *        to an external SIM808 AT emulator via stdin/stdout pipes.
 */

static void host_tx_to_stdout(uint8_t byte, void *ctx) {
    (void)ctx;
    ssize_t n = write(STDOUT_FILENO, &byte, 1);
    (void)n;
}

static void host_rx_poll_stdin(void *ctx) {
    (void)ctx;
    uint8_t buf[128];
    ssize_t n = read(STDIN_FILENO, buf, sizeof(buf));
    if (n > 0) {
        for (ssize_t i = 0; i < n; i++) {
            UART2_InjectRxByte(buf[i]);
        }
    }

    /* Advance SysTick from real monotonic clock */
    static struct timespec last_ts = {0, 0};
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    if (last_ts.tv_sec == 0 && last_ts.tv_nsec == 0) {
        last_ts = now;
    }
    long diff_ms = (now.tv_sec - last_ts.tv_sec) * 1000L +
                   (now.tv_nsec - last_ts.tv_nsec) / 1000000L;
    if (diff_ms > 0) {
        SysTick_AdvanceMs((uint32_t)diff_ms);
        last_ts = now;
    } else {
        struct timespec slp = {0, 1000000L}; /* 1 ms sleep to avoid 100% CPU spin */
        nanosleep(&slp, NULL);
    }
}

int main(int argc, char **argv) {
    const char *vehicle_id = (argc > 1) ? argv[1] : "VH-STM32-SIM-01";
    const char *backend_url = (argc > 2) ? argv[2] : "http://127.0.0.1:8000/api/telemetry";
    uint32_t interval_ms = (argc > 3) ? (uint32_t)atoi(argv[3]) : 2000u;

    /* Set stdin non-blocking so UART2_ReadByte remains non-blocking */
    int flags = fcntl(STDIN_FILENO, F_GETFL, 0);
    if (flags >= 0) {
        (void)fcntl(STDIN_FILENO, F_SETFL, flags | O_NONBLOCK);
    }

    SysTick_Init();
    GPIO_Init();
    UART2_Init();
    UART2_SetTxHook(host_tx_to_stdout, NULL);
    UART2_SetRxPollHook(host_rx_poll_stdin, NULL);

    const AppConfig_t cfg = {
        .vehicle_id = vehicle_id,
        .apn = "internet",
        .backend_url = backend_url,
        .alert_phone = "98377000",
        .sample_interval_ms = interval_ms
    };

    App_Init(&cfg);
    fprintf(stderr, "[firmware_sim] Started C firmware for %s -> %s (interval %u ms)\n",
            vehicle_id, backend_url, (unsigned)interval_ms);

    while (1) {
        App_Step();
        host_rx_poll_stdin(NULL);
    }
    return 0;
}
