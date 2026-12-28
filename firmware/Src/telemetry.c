#include "telemetry.h"
#include <stdio.h>
#include <string.h>

void Telemetry_QueueInit(Telemetry_Queue_t *q) {
    if (q == NULL) {
        return;
    }
    memset(q, 0, sizeof(*q));
}

bool Telemetry_QueuePush(Telemetry_Queue_t *q, const Telemetry_Packet_t *pkt) {
    if (q == NULL || pkt == NULL) {
        return false;
    }
    if (q->count >= TELEMETRY_QUEUE_CAP) {
        /* Overwrite oldest packet when queue is full to preserve freshest telemetry */
        q->tail = (uint8_t)((q->tail + 1u) % TELEMETRY_QUEUE_CAP);
        q->count--;
        q->dropped_count++;
    }
    q->items[q->head] = *pkt;
    q->head = (uint8_t)((q->head + 1u) % TELEMETRY_QUEUE_CAP);
    q->count++;
    return true;
}

bool Telemetry_QueuePop(Telemetry_Queue_t *q, Telemetry_Packet_t *pkt) {
    if (q == NULL || pkt == NULL || q->count == 0u) {
        return false;
    }
    *pkt = q->items[q->tail];
    q->tail = (uint8_t)((q->tail + 1u) % TELEMETRY_QUEUE_CAP);
    q->count--;
    return true;
}

uint8_t Telemetry_QueueCount(const Telemetry_Queue_t *q) {
    if (q == NULL) {
        return 0u;
    }
    return q->count;
}

int Telemetry_FormatJSON(const Telemetry_Packet_t *pkt, char *out, size_t out_size) {
    if (pkt == NULL || out == NULL || out_size == 0u) {
        return -1;
    }

    const char *src = (pkt->source != NULL) ? pkt->source : "hardware";
    const char *ts  = (pkt->gps.timestamp_iso[0] != '\0') ? pkt->gps.timestamp_iso : "1970-01-01T00:00:00Z";

    int written = snprintf(
        out, out_size,
        "{\"vehicle_id\":\"%s\",\"latitude\":%.6f,\"longitude\":%.6f,"
        "\"altitude\":%.2f,\"speed\":%.2f,\"satellites\":%u,"
        "\"fix_status\":\"%s\",\"timestamp\":\"%s\",\"seq\":%lu,\"source\":\"%s\"}",
        pkt->vehicle_id,
        pkt->gps.latitude,
        pkt->gps.longitude,
        (double)pkt->gps.altitude_m,
        (double)pkt->gps.speed_kmh,
        (unsigned)pkt->gps.satellites,
        GPS_FixStatusStr(pkt->gps.fix_status),
        ts,
        (unsigned long)pkt->seq,
        src);

    if (written < 0 || (size_t)written >= out_size) {
        return -1;
    }
    return written;
}

SIM808_Status_t Telemetry_TransmitGPRS(const Telemetry_Packet_t *pkt,
                                       const char *apn,
                                       const char *endpoint_url) {
    if (pkt == NULL || apn == NULL || endpoint_url == NULL) {
        return SIM808_ERR_INVALID_ARG;
    }

    char json[TELEMETRY_JSON_MAX];
    if (Telemetry_FormatJSON(pkt, json, sizeof(json)) < 0) {
        return SIM808_ERR_BUFFER_OVERFLOW;
    }

    int http_status = 0;
    SIM808_Status_t st = SIM808_GPRS_HttpPost(apn, endpoint_url, json, &http_status);
    if (st != SIM808_OK) {
        return st;
    }
    if (http_status < 200 || http_status >= 300) {
        return SIM808_ERR_ERROR;
    }
    return SIM808_OK;
}
