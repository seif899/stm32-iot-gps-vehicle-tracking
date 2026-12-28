#ifndef STM32F4_REGS_H
#define STM32F4_REGS_H

#include <stdint.h>

/**
 * @file stm32f4_regs.h
 * @brief CMSIS-compatible STM32F4xx register definitions.
 *
 * When compiled for target hardware (STM32F407xx / STM32F4xx), this header
 * includes the vendor CMSIS device header <stm32f4xx.h>.
 * When compiled with -DHOST_TEST for off-target unit testing and simulation,
 * it provides memory-backed register structures matching the STM32F4xx layout
 * so the exact same register-level driver code compiles and executes on host.
 */

#ifndef HOST_TEST
#include "stm32f4xx.h"
#else

typedef struct {
    volatile uint32_t CR;
    volatile uint32_t PLLCFGR;
    volatile uint32_t CFGR;
    volatile uint32_t CIR;
    volatile uint32_t AHB1RSTR;
    volatile uint32_t AHB2RSTR;
    volatile uint32_t AHB3RSTR;
    uint32_t RESERVED0;
    volatile uint32_t APB1RSTR;
    volatile uint32_t APB2RSTR;
    uint32_t RESERVED1[2];
    volatile uint32_t AHB1ENR;
    volatile uint32_t AHB2ENR;
    volatile uint32_t AHB3ENR;
    uint32_t RESERVED2;
    volatile uint32_t APB1ENR;
    volatile uint32_t APB2ENR;
} RCC_TypeDef;

typedef struct {
    volatile uint32_t MODER;
    volatile uint32_t OTYPER;
    volatile uint32_t OSPEEDR;
    volatile uint32_t PUPDR;
    volatile uint32_t IDR;
    volatile uint32_t ODR;
    volatile uint32_t BSRR;
    volatile uint32_t LCKR;
    volatile uint32_t AFR[2];
} GPIO_TypeDef;

typedef struct {
    volatile uint32_t SR;
    volatile uint32_t DR;
    volatile uint32_t BRR;
    volatile uint32_t CR1;
    volatile uint32_t CR2;
    volatile uint32_t CR3;
    volatile uint32_t GTPR;
} USART_TypeDef;

typedef struct {
    volatile uint32_t CTRL;
    volatile uint32_t LOAD;
    volatile uint32_t VAL;
    volatile uint32_t CALIB;
} SysTick_Type;

typedef enum {
    USART2_IRQn = 38
} IRQn_Type;

/* Simulated peripheral register instances (defined in uart.c / gpio.c / systick.c) */
extern RCC_TypeDef   sim_rcc;
extern GPIO_TypeDef  sim_gpioa;
extern GPIO_TypeDef  sim_gpiod;
extern USART_TypeDef sim_usart2;
extern SysTick_Type  sim_systick;

#define RCC     (&sim_rcc)
#define GPIOA   (&sim_gpioa)
#define GPIOD   (&sim_gpiod)
#define USART2  (&sim_usart2)
#define SysTick (&sim_systick)

/* RCC bit definitions */
#define RCC_AHB1ENR_GPIOAEN  (1u << 0)
#define RCC_AHB1ENR_GPIODEN  (1u << 3)
#define RCC_APB1ENR_USART2EN (1u << 17)

/* USART SR bit definitions */
#define USART_SR_PE          (1u << 0)
#define USART_SR_FE          (1u << 1)
#define USART_SR_NF          (1u << 2)
#define USART_SR_ORE         (1u << 3)
#define USART_SR_IDLE        (1u << 4)
#define USART_SR_RXNE        (1u << 5)
#define USART_SR_TC          (1u << 6)
#define USART_SR_TXE         (1u << 7)

/* USART CR1 bit definitions */
#define USART_CR1_RE         (1u << 2)
#define USART_CR1_TE         (1u << 3)
#define USART_CR1_RXNEIE     (1u << 5)
#define USART_CR1_UE         (1u << 13)

/* SysTick CTRL bit definitions */
#define SysTick_CTRL_ENABLE_Msk    (1u << 0)
#define SysTick_CTRL_TICKINT_Msk   (1u << 1)
#define SysTick_CTRL_CLKSOURCE_Msk (1u << 2)

static inline void NVIC_EnableIRQ(IRQn_Type IRQn) { (void)IRQn; }
static inline void NVIC_DisableIRQ(IRQn_Type IRQn) { (void)IRQn; }
static inline void __disable_irq(void) {}
static inline void __enable_irq(void) {}

#endif /* HOST_TEST */
#endif /* STM32F4_REGS_H */
