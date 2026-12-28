#ifndef TELEMETRY_H
#define TELEMETRY_H

#include "gps.h"
#include "sim808.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * @file telemetry.h
 * @brief Telemetry packet serialization and reliable store-and-forward queue.
 */

#define TELEMETRY_VEHICLE_ID_MAX 32u
#define TELEMETRY_JSON_MAX       256u
#define TELEMETRY_QUEUE_CAP      8u

typedef struct {
    char vehicle_id[TELEMETRY_VEHICLE_ID_MAX];
    GPS_Data_t gps;
    uint32_t seq;
    const char *source; /* "hardware" on STM32 target */
} Telemetry_Packet_t;

typedef struct {
    Telemetry_Packet_t items[TELEMETRY_QUEUE_CAP];
    uint8_t head;
    uint8_t tail;
    uint8_t count;
    uint32_t dropped_count;
} Telemetry_Queue_t;

void Telemetry_QueueInit(Telemetry_Queue_t *q);
bool Telemetry_QueuePush(Telemetry_Queue_t *q, const Telemetry_Packet_t *pkt);
bool Telemetry_QueuePop(Telemetry_Queue_t *q, Telemetry_Packet_t *pkt);
uint8_t Telemetry_QueueCount(const Telemetry_Queue_t *q);

int Telemetry_FormatJSON(const Telemetry_Packet_t *pkt, char *out, size_t out_size);
SIM808_Status_t Telemetry_TransmitGPRS(const Telemetry_Packet_t *pkt,
                                       const char *apn,
                                       const char *endpoint_url);

#endif /* TELEMETRY_H */
