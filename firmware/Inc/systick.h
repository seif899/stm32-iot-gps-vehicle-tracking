#ifndef SYSTICK_H
#define SYSTICK_H

#include <stdbool.h>
#include <stdint.h>

/**
 * @file systick.h
 * @brief 1 ms SysTick timebase and wrap-safe non-blocking timeout helpers.
 *
 * Replaces the uncalibrated busy-wait delay() loop from the original firmware.
 */

#ifndef SYSCLK_HZ
#define SYSCLK_HZ 16000000u /* Default STM32F407 HSI clock: 16 MHz */
#endif

typedef struct {
    uint32_t start_ms;
    uint32_t duration_ms;
} Timeout_t;

void SysTick_Init(void);
uint32_t SysTick_Millis(void);
void SysTick_DelayMs(uint32_t ms);

void Timeout_Start(Timeout_t *t, uint32_t duration_ms);
bool Timeout_Expired(const Timeout_t *t);

void SysTick_Handler(void);

#ifdef HOST_TEST
void SysTick_SetMillis(uint32_t ms);
void SysTick_AdvanceMs(uint32_t ms);
#endif

#endif /* SYSTICK_H */
