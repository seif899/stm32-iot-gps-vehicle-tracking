#ifndef SIM808_H
#define SIM808_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * @file sim808.h
 * @brief AT command engine and GSM/GPRS control for the SIM808 module.
 *
 * Replaces blocking delay()-based commands and dynamic malloc/free with
 * deterministic stack buffers, SysTick timeouts, and structured error codes.
 */

typedef enum {
    SIM808_OK = 0,
    SIM808_ERR_TIMEOUT,
    SIM808_ERR_ERROR,
    SIM808_ERR_INVALID_ARG,
    SIM808_ERR_BUFFER_OVERFLOW,
    SIM808_ERR_NO_PROMPT,
    SIM808_ERR_NOT_READY
} SIM808_Status_t;

#define SIM808_LINE_MAX      192u
#define SIM808_PHONE_MAX      24u

SIM808_Status_t SIM808_SendAT(const char *cmd,
                              const char *expected_prefix,
                              char *out_line,
                              size_t out_size,
                              uint32_t timeout_ms);

SIM808_Status_t SIM808_Init(void);
SIM808_Status_t SIM808_MakeCall(const char *phone_number);
SIM808_Status_t SIM808_SendSMS(const char *phone_number, const char *text);

/**
 * @brief Non-blocking poll for incoming UART URCs (e.g. +CLIP: "<number>").
 */
void SIM808_PollURC(void);
bool SIM808_CheckIncomingCall(const char *expected_number);
const char *SIM808_GetLastCaller(void);

/**
 * @brief Execute SIM808 GPRS + HTTP POST AT sequence to send JSON telemetry.
 *
 * Note: Requires active SIM card, cellular registration, and valid APN on
 * physical hardware; verified against the SIM808 AT emulator in simulation mode.
 */
SIM808_Status_t SIM808_GPRS_HttpPost(const char *apn,
                                     const char *url,
                                     const char *json_payload,
                                     int *http_status_out);

const char *SIM808_StatusStr(SIM808_Status_t status);

#endif /* SIM808_H */
