#include "gps.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *next_csv_field(const char *cursor, char *field_buf, size_t buf_size) {
    if (cursor == NULL || *cursor == '\0') {
        if (buf_size > 0u) {
            field_buf[0] = '\0';
        }
        return NULL;
    }

    const char *comma = strchr(cursor, ',');
    size_t len = (comma != NULL) ? (size_t)(comma - cursor) : strlen(cursor);
    if (len >= buf_size) {
        len = buf_size - 1u;
    }
    memcpy(field_buf, cursor, len);
    field_buf[len] = '\0';

    return (comma != NULL) ? (comma + 1) : NULL;
}

static bool parse_double_strict(const char *s, double *val) {
    if (s == NULL || *s == '\0') {
        return false;
    }
    char *endptr = NULL;
    double v = strtod(s, &endptr);
    if (endptr == s || *endptr != '\0') {
        return false;
    }
    *val = v;
    return true;
}

static void format_utc_to_iso(const char *utc, char *iso_out, size_t iso_size) {
    /* Expected SIM808 UTC format: yyyyMMddHHmmss(.sss) -> 14+ chars */
    if (utc == NULL || strlen(utc) < 14u) {
        snprintf(iso_out, iso_size, "1970-01-01T00:00:00Z");
        return;
    }
    snprintf(iso_out, iso_size,
             "%.4s-%.2s-%.2sT%.2s:%.2s:%.2sZ",
             utc, utc + 4, utc + 6, utc + 8, utc + 10, utc + 12);
}

static bool validate_coordinates(double lat, double lon) {
    if (lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) {
        return false;
    }
    /* Reject Null Island (0.0, 0.0) which SIM808 outputs before acquiring a fix */
    if (fabs(lat) < 1e-6 && fabs(lon) < 1e-6) {
        return false;
    }
    return true;
}

double GPS_NmeaToDecimal(double nmea_val, char hemisphere) {
    double abs_val = fabs(nmea_val);
    int degrees = (int)(abs_val / 100.0);
    double minutes = abs_val - ((double)degrees * 100.0);
    double dec = (double)degrees + (minutes / 60.0);
    if (hemisphere == 'S' || hemisphere == 'W' || nmea_val < 0.0) {
        dec = -dec;
    }
    return dec;
}

SIM808_Status_t GPS_Enable(void) {
    return SIM808_SendAT("AT+CGPSPWR=1", NULL, NULL, 0u, 2000u);
}

SIM808_Status_t GPS_Disable(void) {
    return SIM808_SendAT("AT+CGPSPWR=0", NULL, NULL, 0u, 2000u);
}

bool GPS_ParseCGPSINF(const char *line, GPS_Data_t *out) {
    if (line == NULL || out == NULL) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    out->fix_status = GPS_FIX_NONE;

    const char *p = strstr(line, "+CGPSINF:");
    if (p == NULL) {
        return false;
    }
    p += strlen("+CGPSINF:");
    while (*p == ' ') {
        p++;
    }

    char fields[9][32];
    memset(fields, 0, sizeof(fields));

    const char *cur = p;
    for (int i = 0; i < 9 && cur != NULL; i++) {
        cur = next_csv_field(cur, fields[i], sizeof(fields[i]));
    }

    /* fields[0]=mode, [1]=lat, [2]=lon, [3]=alt, [4]=utc, [5]=ttff, [6]=sats, [7]=speed */
    double lat = 0.0, lon = 0.0, alt = 0.0, speed = 0.0;
    bool has_lat = parse_double_strict(fields[1], &lat);
    bool has_lon = parse_double_strict(fields[2], &lon);

    if (!has_lat || !has_lon) {
        format_utc_to_iso(fields[4], out->timestamp_iso, sizeof(out->timestamp_iso));
        return true; /* Valid syntax, no fix yet */
    }

    /* Handle NMEA ddmm.mmmm if magnitude exceeds decimal degree bounds */
    if (fabs(lat) > 90.0) {
        lat = GPS_NmeaToDecimal(lat, (lat >= 0.0) ? 'N' : 'S');
    }
    if (fabs(lon) > 180.0) {
        lon = GPS_NmeaToDecimal(lon, (lon >= 0.0) ? 'E' : 'W');
    }

    if (!validate_coordinates(lat, lon)) {
        format_utc_to_iso(fields[4], out->timestamp_iso, sizeof(out->timestamp_iso));
        return true; /* Valid syntax, invalid/zero fix */
    }

    (void)parse_double_strict(fields[3], &alt);
    (void)parse_double_strict(fields[7], &speed);
    long sats = strtol(fields[6], NULL, 10);

    out->latitude = lat;
    out->longitude = lon;
    out->altitude_m = (float)alt;
    out->speed_kmh = (speed >= 0.0) ? (float)speed : 0.0f;
    out->satellites = (sats > 0 && sats <= 255) ? (uint8_t)sats : 0u;
    snprintf(out->raw_utc, sizeof(out->raw_utc), "%s", fields[4]);
    format_utc_to_iso(fields[4], out->timestamp_iso, sizeof(out->timestamp_iso));

    out->valid = true;
    out->fix_status = (out->satellites >= 4u) ? GPS_FIX_3D : GPS_FIX_2D;
    return true;
}

bool GPS_ParseCGNSINF(const char *line, GPS_Data_t *out) {
    if (line == NULL || out == NULL) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    out->fix_status = GPS_FIX_NONE;

    const char *p = strstr(line, "+CGNSINF:");
    if (p == NULL) {
        return false;
    }
    p += strlen("+CGNSINF:");
    while (*p == ' ') {
        p++;
    }

    char fields[16][32];
    memset(fields, 0, sizeof(fields));

    const char *cur = p;
    for (int i = 0; i < 16 && cur != NULL; i++) {
        cur = next_csv_field(cur, fields[i], sizeof(fields[i]));
    }

    /* fields[0]=run, [1]=fix, [2]=utc, [3]=lat, [4]=lon, [5]=alt, [6]=speed, [14]=sats_used */
    int fix_flag = atoi(fields[1]);
    format_utc_to_iso(fields[2], out->timestamp_iso, sizeof(out->timestamp_iso));
    snprintf(out->raw_utc, sizeof(out->raw_utc), "%s", fields[2]);

    if (fix_flag != 1) {
        return true; /* Valid syntax, no fix */
    }

    double lat = 0.0, lon = 0.0, alt = 0.0, speed = 0.0;
    if (!parse_double_strict(fields[3], &lat) || !parse_double_strict(fields[4], &lon)) {
        return true;
    }
    if (!validate_coordinates(lat, lon)) {
        return true;
    }

    (void)parse_double_strict(fields[5], &alt);
    (void)parse_double_strict(fields[6], &speed);
    long sats = strtol(fields[14], NULL, 10);

    out->latitude = lat;
    out->longitude = lon;
    out->altitude_m = (float)alt;
    out->speed_kmh = (speed >= 0.0) ? (float)speed : 0.0f;
    out->satellites = (sats > 0 && sats <= 255) ? (uint8_t)sats : 0u;
    out->valid = true;
    out->fix_status = (out->satellites >= 4u) ? GPS_FIX_3D : GPS_FIX_2D;
    return true;
}

SIM808_Status_t GPS_QueryInfo(GPS_Data_t *out) {
    if (out == NULL) {
        return SIM808_ERR_INVALID_ARG;
    }

    char line[SIM808_LINE_MAX];
    SIM808_Status_t st = SIM808_SendAT("AT+CGPSINF=0", "+CGPSINF:", line, sizeof(line), 2500u);
    if (st != SIM808_OK) {
        return st;
    }

    if (!GPS_ParseCGPSINF(line, out)) {
        return SIM808_ERR_ERROR;
    }
    return SIM808_OK;
}

const char *GPS_FixStatusStr(GPS_FixStatus_t fix) {
    switch (fix) {
        case GPS_FIX_3D:   return "3D_FIX";
        case GPS_FIX_2D:   return "2D_FIX";
        case GPS_FIX_NONE:
        default:           return "NO_FIX";
    }
}
