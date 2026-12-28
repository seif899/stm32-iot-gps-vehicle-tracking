#ifndef GPS_H
#define GPS_H

#include "sim808.h"
#include <stdbool.h>
#include <stdint.h>

/**
 * @file gps.h
 * @brief SIM808 GPS acquisition, NMEA/CGPSINF parsing, and fix validation.
 */

typedef enum {
    GPS_FIX_NONE = 0,
    GPS_FIX_2D   = 2,
    GPS_FIX_3D   = 3
} GPS_FixStatus_t;

typedef struct {
    bool valid;
    GPS_FixStatus_t fix_status;
    double latitude;
    double longitude;
    float altitude_m;
    float speed_kmh;
    uint8_t satellites;
    char timestamp_iso[25]; /* YYYY-MM-DDTHH:MM:SSZ */
    char raw_utc[32];
} GPS_Data_t;

SIM808_Status_t GPS_Enable(void);
SIM808_Status_t GPS_Disable(void);
SIM808_Status_t GPS_QueryInfo(GPS_Data_t *out);

/**
 * @brief Parse a "+CGPSINF: 0,lat,lon,alt,utc,ttff,sats,speed,course" line.
 * Returns true if the line syntax is valid (check out->valid for fix status).
 */
bool GPS_ParseCGPSINF(const char *line, GPS_Data_t *out);

/**
 * @brief Parse a "+CGNSINF: run,fix,utc,lat,lon,alt,speed,..." line.
 */
bool GPS_ParseCGNSINF(const char *line, GPS_Data_t *out);

/**
 * @brief Convert NMEA ddmm.mmmm / dddmm.mmmm format to decimal degrees.
 */
double GPS_NmeaToDecimal(double nmea_val, char hemisphere);

const char *GPS_FixStatusStr(GPS_FixStatus_t fix);

#endif /* GPS_H */
