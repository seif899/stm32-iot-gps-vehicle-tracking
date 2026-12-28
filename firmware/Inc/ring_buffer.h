#ifndef RING_BUFFER_H
#define RING_BUFFER_H

#include <stdbool.h>
#include <stdint.h>

/**
 * @file ring_buffer.h
 * @brief Lock-free single-producer / single-consumer circular byte buffer.
 *
 * Designed for interrupt-driven UART RX on bare-metal STM32F4 without
 * dynamic memory allocation (no malloc/free).
 */

typedef struct {
    uint8_t *buffer;
    uint16_t capacity;
    volatile uint16_t head;
    volatile uint16_t tail;
    volatile uint32_t overflow_count;
} RingBuffer_t;

void RingBuffer_Init(RingBuffer_t *rb, uint8_t *storage, uint16_t capacity);
bool RingBuffer_Push(RingBuffer_t *rb, uint8_t byte);
bool RingBuffer_Pop(RingBuffer_t *rb, uint8_t *byte);
bool RingBuffer_Peek(const RingBuffer_t *rb, uint8_t *byte);
uint16_t RingBuffer_Available(const RingBuffer_t *rb);
bool RingBuffer_IsEmpty(const RingBuffer_t *rb);
bool RingBuffer_IsFull(const RingBuffer_t *rb);
void RingBuffer_Clear(RingBuffer_t *rb);
uint32_t RingBuffer_OverflowCount(const RingBuffer_t *rb);

#endif /* RING_BUFFER_H */
