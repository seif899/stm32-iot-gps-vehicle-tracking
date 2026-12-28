#ifndef GPIO_H
#define GPIO_H

#include <stdint.h>

/**
 * @file gpio.h
 * @brief Register-level GPIO configuration for STM32F407 status LEDs.
 *
 * Preserves PD12 (green status LED) from the original implementation and adds
 * PD13 (GPS fix), PD14 (error), and PD15 (UART TX/telemetry activity).
 */

typedef enum {
    LED_STATUS = 12u, /* PD12 - Green: system / modem ready */
    LED_GPS    = 13u, /* PD13 - Orange: valid GPS 2D/3D fix */
    LED_ERROR  = 14u, /* PD14 - Red: communication / AT error */
    LED_TX     = 15u  /* PD15 - Blue: telemetry transmit activity */
} BoardLed_t;

void GPIO_Init(void);
void GPIO_LedOn(BoardLed_t led);
void GPIO_LedOff(BoardLed_t led);
void GPIO_LedToggle(BoardLed_t led);

#endif /* GPIO_H */
