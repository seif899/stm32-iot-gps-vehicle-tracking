#include "gpio.h"
#include "stm32f4_regs.h"

#ifdef HOST_TEST
RCC_TypeDef  sim_rcc   = {0};
GPIO_TypeDef sim_gpioa = {0};
GPIO_TypeDef sim_gpiod = {0};
#endif

static void gpio_config_output_pin(GPIO_TypeDef *port, uint32_t pin) {
    /* MODER: 01 = General purpose output mode */
    port->MODER &= ~(3u << (pin * 2u));
    port->MODER |=  (1u << (pin * 2u));

    /* OSPEEDR: 00 = Low speed (sufficient for status LEDs) */
    port->OSPEEDR &= ~(3u << (pin * 2u));

    /* PUPDR: 00 = No pull-up, no pull-down for push-pull LED output */
    port->PUPDR &= ~(3u << (pin * 2u));

    /* OTYPER: 0 = Output push-pull */
    port->OTYPER &= ~(1u << pin);

    /* Ensure LED starts OFF */
    port->ODR &= ~(1u << pin);
}

void GPIO_Init(void) {
    /* Enable AHB1 peripheral clock for GPIOD (bit 3) */
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIODEN;

    gpio_config_output_pin(GPIOD, (uint32_t)LED_STATUS); /* PD12 (original) */
    gpio_config_output_pin(GPIOD, (uint32_t)LED_GPS);    /* PD13 */
    gpio_config_output_pin(GPIOD, (uint32_t)LED_ERROR);  /* PD14 */
    gpio_config_output_pin(GPIOD, (uint32_t)LED_TX);     /* PD15 */
}

void GPIO_LedOn(BoardLed_t led) {
    GPIOD->BSRR = (1u << (uint32_t)led);
    GPIOD->ODR |= (1u << (uint32_t)led); /* Kept in sync for HOST_TEST inspection */
}

void GPIO_LedOff(BoardLed_t led) {
    GPIOD->BSRR = (1u << ((uint32_t)led + 16u));
    GPIOD->ODR &= ~(1u << (uint32_t)led);
}

void GPIO_LedToggle(BoardLed_t led) {
    if (GPIOD->ODR & (1u << (uint32_t)led)) {
        GPIO_LedOff(led);
    } else {
        GPIO_LedOn(led);
    }
}
