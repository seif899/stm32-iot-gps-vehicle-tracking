#include "systick.h"
#include "stm32f4_regs.h"
#include <stddef.h>

static volatile uint32_t g_ms_ticks = 0u;

#ifdef HOST_TEST
SysTick_Type sim_systick = {0};
#endif

void SysTick_Init(void) {
    /* Configure SysTick to fire every 1 ms at SYSCLK_HZ (16 MHz HSI default). */
    SysTick->LOAD = (SYSCLK_HZ / 1000u) - 1u;
    SysTick->VAL  = 0u;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk |
                    SysTick_CTRL_TICKINT_Msk   |
                    SysTick_CTRL_ENABLE_Msk;
}

uint32_t SysTick_Millis(void) {
    return g_ms_ticks;
}

void SysTick_DelayMs(uint32_t ms) {
    uint32_t start = SysTick_Millis();
    while ((uint32_t)(SysTick_Millis() - start) < ms) {
#ifdef HOST_TEST
        /* In host tests, advance deterministic tick to avoid infinite loop. */
        g_ms_ticks++;
#endif
    }
}

void Timeout_Start(Timeout_t *t, uint32_t duration_ms) {
    if (t == NULL) {
        return;
    }
    t->start_ms = SysTick_Millis();
    t->duration_ms = duration_ms;
}

bool Timeout_Expired(const Timeout_t *t) {
    if (t == NULL) {
        return true;
    }
    /* Unsigned subtraction handles 32-bit SysTick wraparound (~49.7 days) safely. */
    return ((uint32_t)(SysTick_Millis() - t->start_ms) >= t->duration_ms);
}

void SysTick_Handler(void) {
    g_ms_ticks++;
}

#ifdef HOST_TEST
void SysTick_SetMillis(uint32_t ms) {
    g_ms_ticks = ms;
}

void SysTick_AdvanceMs(uint32_t ms) {
    g_ms_ticks += ms;
}
#endif
