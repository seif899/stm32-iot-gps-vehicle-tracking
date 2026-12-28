#ifndef APP_H
#define APP_H

#include "gps.h"
#include "telemetry.h"
#include <stdint.h>

/**
 * @file app.h
 * @brief Non-blocking vehicle tracker application state machine.
 */

typedef enum {
    APP_STATE_MODEM_INIT = 0,
    APP_STATE_GPS_ENABLE,
    APP_STATE_ACQUIRE_GPS,
    APP_STATE_TRANSMIT,
    APP_STATE_IDLE_WAIT,
    APP_STATE_ERROR_RECOVERY
} AppState_t;

typedef struct {
    const char *vehicle_id;
    const char *apn;
    const char *backend_url;
    const char *alert_phone;
    uint32_t sample_interval_ms;
} AppConfig_t;

void App_Init(const AppConfig_t *cfg);
void App_Step(void);
AppState_t App_GetState(void);
const GPS_Data_t *App_GetLastGPS(void);
uint8_t App_GetQueuedCount(void);

#endif /* APP_H */
