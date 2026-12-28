#include "ring_buffer.h"
#include <stddef.h>

void RingBuffer_Init(RingBuffer_t *rb, uint8_t *storage, uint16_t capacity) {
    if (rb == NULL || storage == NULL || capacity < 2u) {
        return;
    }
    rb->buffer = storage;
    rb->capacity = capacity;
    rb->head = 0u;
    rb->tail = 0u;
    rb->overflow_count = 0u;
}

bool RingBuffer_Push(RingBuffer_t *rb, uint8_t byte) {
    if (rb == NULL || rb->buffer == NULL || rb->capacity < 2u) {
        return false;
    }
    uint16_t next_head = (uint16_t)((rb->head + 1u) % rb->capacity);
    if (next_head == rb->tail) {
        /* Buffer full: drop incoming byte and record overflow rather than corrupting unread data. */
        rb->overflow_count++;
        return false;
    }
    rb->buffer[rb->head] = byte;
    rb->head = next_head;
    return true;
}

bool RingBuffer_Pop(RingBuffer_t *rb, uint8_t *byte) {
    if (rb == NULL || byte == NULL || rb->buffer == NULL) {
        return false;
    }
    if (rb->head == rb->tail) {
        return false;
    }
    *byte = rb->buffer[rb->tail];
    rb->tail = (uint16_t)((rb->tail + 1u) % rb->capacity);
    return true;
}

bool RingBuffer_Peek(const RingBuffer_t *rb, uint8_t *byte) {
    if (rb == NULL || byte == NULL || rb->buffer == NULL) {
        return false;
    }
    if (rb->head == rb->tail) {
        return false;
    }
    *byte = rb->buffer[rb->tail];
    return true;
}

uint16_t RingBuffer_Available(const RingBuffer_t *rb) {
    if (rb == NULL || rb->capacity == 0u) {
        return 0u;
    }
    uint16_t h = rb->head;
    uint16_t t = rb->tail;
    if (h >= t) {
        return (uint16_t)(h - t);
    }
    return (uint16_t)(rb->capacity - t + h);
}

bool RingBuffer_IsEmpty(const RingBuffer_t *rb) {
    if (rb == NULL) {
        return true;
    }
    return (rb->head == rb->tail);
}

bool RingBuffer_IsFull(const RingBuffer_t *rb) {
    if (rb == NULL || rb->capacity < 2u) {
        return true;
    }
    return ((uint16_t)((rb->head + 1u) % rb->capacity) == rb->tail);
}

void RingBuffer_Clear(RingBuffer_t *rb) {
    if (rb == NULL) {
        return;
    }
    rb->tail = rb->head;
}

uint32_t RingBuffer_OverflowCount(const RingBuffer_t *rb) {
    if (rb == NULL) {
        return 0u;
    }
    return rb->overflow_count;
}
