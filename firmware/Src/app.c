#include "app.h"
#include "gpio.h"
#include "sim808.h"
#include "systick.h"
#include <stdio.h>
#include <string.h>

static AppConfig_t g_cfg;
static AppState_t g_state = APP_STATE_MODEM_INIT;
static Timeout_t g_wait_timer;
static GPS_Data_t g_last_gps;
static Telemetry_Queue_t g_tx_queue;
static uint32_t g_seq = 0u;
static uint8_t g_error_streak = 0u;

static void handle_call_urc(void) {
    if (g_cfg.alert_phone != NULL && SIM808_CheckIncomingCall(g_cfg.alert_phone)) {
        char sms[128];
        if (g_last_gps.valid) {
            snprintf(sms, sizeof(sms),
                     "Vehicle %s: %.5f, %.5f (%s)",
                     g_cfg.vehicle_id,
                     g_last_gps.latitude,
                     g_last_gps.longitude,
                     GPS_FixStatusStr(g_last_gps.fix_status));
        } else {
            snprintf(sms, sizeof(sms), "Vehicle %s: GPS NO_FIX", g_cfg.vehicle_id);
        }
        (void)SIM808_SendSMS(g_cfg.alert_phone, sms);
    }
}

void App_Init(const AppConfig_t *cfg) {
    if (cfg != NULL) {
        g_cfg = *cfg;
    }
    memset(&g_last_gps, 0, sizeof(g_last_gps));
    Telemetry_QueueInit(&g_tx_queue);
    g_state = APP_STATE_MODEM_INIT;
    g_seq = 0u;
    g_error_streak = 0u;
    Timeout_Start(&g_wait_timer, 0u);
}

void App_Step(void) {
    handle_call_urc();

    switch (g_state) {
        case APP_STATE_MODEM_INIT:
            if (SIM808_Init() == SIM808_OK) {
                GPIO_LedOn(LED_STATUS);
                GPIO_LedOff(LED_ERROR);
                g_error_streak = 0u;
                g_state = APP_STATE_GPS_ENABLE;
            } else {
                GPIO_LedOff(LED_STATUS);
                GPIO_LedOn(LED_ERROR);
                g_error_streak++;
                Timeout_Start(&g_wait_timer, 3000u);
                g_state = APP_STATE_ERROR_RECOVERY;
            }
            break;

        case APP_STATE_GPS_ENABLE:
            if (GPS_Enable() == SIM808_OK) {
                g_state = APP_STATE_ACQUIRE_GPS;
            } else {
                GPIO_LedOn(LED_ERROR);
                g_error_streak++;
                Timeout_Start(&g_wait_timer, 3000u);
                g_state = APP_STATE_ERROR_RECOVERY;
            }
            break;

        case APP_STATE_ACQUIRE_GPS: {
            GPS_Data_t sample;
            if (GPS_QueryInfo(&sample) == SIM808_OK) {
                g_last_gps = sample;
                if (sample.valid) {
                    GPIO_LedOn(LED_GPS);
                } else {
                    GPIO_LedOff(LED_GPS);
                }

                Telemetry_Packet_t pkt;
                memset(&pkt, 0, sizeof(pkt));
                snprintf(pkt.vehicle_id, sizeof(pkt.vehicle_id), "%s",
                         (g_cfg.vehicle_id != NULL) ? g_cfg.vehicle_id : "STM32-01");
                pkt.gps = sample;
                pkt.seq = ++g_seq;
                pkt.source = "hardware";
                (void)Telemetry_QueuePush(&g_tx_queue, &pkt);

                g_state = APP_STATE_TRANSMIT;
            } else {
                GPIO_LedOff(LED_GPS);
                GPIO_LedOn(LED_ERROR);
                g_error_streak++;
                Timeout_Start(&g_wait_timer, 2000u);
                g_state = APP_STATE_ERROR_RECOVERY;
            }
            break;
        }

        case APP_STATE_TRANSMIT: {
            Telemetry_Packet_t pkt;
            if (Telemetry_QueuePop(&g_tx_queue, &pkt)) {
                GPIO_LedOn(LED_TX);
                SIM808_Status_t st = Telemetry_TransmitGPRS(&pkt, g_cfg.apn, g_cfg.backend_url);
                GPIO_LedOff(LED_TX);

                if (st != SIM808_OK) {
                    /* Re-queue failed packet and wait before retry */
                    (void)Telemetry_QueuePush(&g_tx_queue, &pkt);
                    GPIO_LedOn(LED_ERROR);
                    g_error_streak++;
                    Timeout_Start(&g_wait_timer, 5000u);
                    g_state = APP_STATE_ERROR_RECOVERY;
                    break;
                }
                GPIO_LedOff(LED_ERROR);
                g_error_streak = 0u;
            }
            Timeout_Start(&g_wait_timer, g_cfg.sample_interval_ms);
            g_state = APP_STATE_IDLE_WAIT;
            break;
        }

        case APP_STATE_IDLE_WAIT:
            if (Timeout_Expired(&g_wait_timer)) {
                g_state = APP_STATE_ACQUIRE_GPS;
            }
            break;

        case APP_STATE_ERROR_RECOVERY:
            if (Timeout_Expired(&g_wait_timer)) {
                if (g_error_streak >= 3u) {
                    g_state = APP_STATE_MODEM_INIT;
                } else {
                    g_state = APP_STATE_ACQUIRE_GPS;
                }
            }
            break;
    }
}

AppState_t App_GetState(void) {
    return g_state;
}

const GPS_Data_t *App_GetLastGPS(void) {
    return &g_last_gps;
}

uint8_t App_GetQueuedCount(void) {
    return Telemetry_QueueCount(&g_tx_queue);
}
