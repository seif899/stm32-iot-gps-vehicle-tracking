#ifndef UART_H
#define UART_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

/**
 * @file uart.h
 * @brief Interrupt-driven register-level USART2 driver for STM32F4.
 *
 * Pins: PA2 (USART2_TX, AF7), PA3 (USART2_RX, AF7), 9600 baud @ 16 MHz HSI.
 * RX uses USART2_IRQn + circular RingBuffer_t to avoid polling byte loss.
 */

#define UART2_RX_BUFFER_SIZE 512u

void UART2_Init(void);
void UART2_SendByte(uint8_t byte);
void UART2_SendBuffer(const uint8_t *data, size_t len);
void UART2_SendString(const char *str);

uint16_t UART2_Available(void);
bool UART2_ReadByte(uint8_t *byte);
void UART2_FlushRx(void);
uint32_t UART2_RxOverflowCount(void);

void USART2_IRQHandler(void);

#ifdef HOST_TEST
typedef void (*UART2_TxHook_t)(uint8_t byte, void *ctx);
typedef void (*UART2_RxPollHook_t)(void *ctx);

void UART2_SetTxHook(UART2_TxHook_t hook, void *ctx);
void UART2_SetRxPollHook(UART2_RxPollHook_t hook, void *ctx);
void UART2_InjectRxByte(uint8_t byte);
void UART2_InjectRxString(const char *str);
void UART2_PollHost(void);
#endif

#endif /* UART_H */
