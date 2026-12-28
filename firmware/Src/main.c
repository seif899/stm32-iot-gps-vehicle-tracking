#include "app.h"
#include "gpio.h"
#include "systick.h"
#include "uart.h"

/**
 * @file main.c
 * @brief STM32F407 + SIM808 IoT GPS Vehicle Tracking Firmware entry point.
 */

int main(void) {
    SysTick_Init();
    GPIO_Init();
    UART2_Init();

    const AppConfig_t config = {
        .vehicle_id = "VH-STM32-01",
        .apn = "internet",
        .backend_url = "http://your-server:8000/api/telemetry",
        .alert_phone = "98377000",
        .sample_interval_ms = 5000u
    };

    App_Init(&config);

    while (1) {
        App_Step();
    }

    return 0;
}
