#include "sim808.h"
#include "systick.h"
#include "uart.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char g_last_caller[SIM808_PHONE_MAX] = {0};
static bool g_call_pending = false;

static void trim_crlf(char *s) {
    size_t len = strlen(s);
    while (len > 0u && (s[len - 1u] == '\r' || s[len - 1u] == '\n' || s[len - 1u] == ' ')) {
        s[--len] = '\0';
    }
}

static void handle_urc_line(const char *line) {
    if (strncmp(line, "+CLIP:", 6) == 0) {
        const char *q1 = strchr(line, '"');
        if (q1 != NULL) {
            q1++;
            const char *q2 = strchr(q1, '"');
            if (q2 != NULL && (size_t)(q2 - q1) < SIM808_PHONE_MAX) {
                size_t n = (size_t)(q2 - q1);
                memcpy(g_last_caller, q1, n);
                g_last_caller[n] = '\0';
                g_call_pending = true;
            }
        }
    }
}

static bool read_line_timeout(char *buf, size_t buf_size, const Timeout_t *t, bool *overflowed) {
    size_t idx = 0u;
    if (overflowed != NULL) {
        *overflowed = false;
    }

    while (!Timeout_Expired(t)) {
        uint8_t ch = 0u;
        if (UART2_ReadByte(&ch)) {
            if (ch == '\n') {
                buf[idx] = '\0';
                trim_crlf(buf);
                if (idx > 0u) {
                    return true;
                }
                idx = 0u; /* Ignore blank lines */
            } else if (ch != '\r') {
                if (idx + 1u < buf_size) {
                    buf[idx++] = (char)ch;
                } else {
                    if (overflowed != NULL) {
                        *overflowed = true;
                    }
                    buf[buf_size - 1u] = '\0';
                }
            }
        }
    }
    return false;
}

static bool wait_for_prompt(uint32_t timeout_ms) {
    Timeout_t t;
    Timeout_Start(&t, timeout_ms);
    while (!Timeout_Expired(&t)) {
        uint8_t ch = 0u;
        if (UART2_ReadByte(&ch)) {
            if (ch == '>') {
                return true;
            }
        }
    }
    return false;
}

SIM808_Status_t SIM808_SendAT(const char *cmd,
                              const char *expected_prefix,
                              char *out_line,
                              size_t out_size,
                              uint32_t timeout_ms) {
    if (cmd == NULL) {
        return SIM808_ERR_INVALID_ARG;
    }

    if (out_line != NULL && out_size > 0u) {
        out_line[0] = '\0';
    }

    /* Process any pending URC bytes before clearing RX for this command */
    SIM808_PollURC();

    UART2_SendString(cmd);
    UART2_SendString("\r\n");

    Timeout_t t;
    Timeout_Start(&t, timeout_ms);

    char line[SIM808_LINE_MAX];
    bool found_expected = (expected_prefix == NULL);
    bool overflowed = false;

    while (!Timeout_Expired(&t)) {
        if (!read_line_timeout(line, sizeof(line), &t, &overflowed)) {
            break;
        }
        if (overflowed) {
            return SIM808_ERR_BUFFER_OVERFLOW;
        }

        handle_urc_line(line);

        if (strcmp(line, "ERROR") == 0 ||
            strncmp(line, "+CME ERROR:", 11) == 0 ||
            strncmp(line, "+CMS ERROR:", 11) == 0) {
            return SIM808_ERR_ERROR;
        }

        if (expected_prefix != NULL && strncmp(line, expected_prefix, strlen(expected_prefix)) == 0) {
            if (out_line != NULL && out_size > 0u) {
                snprintf(out_line, out_size, "%s", line);
            }
            found_expected = true;
            /* Continue waiting for trailing OK unless caller expects immediate return */
        } else if (strcmp(line, "OK") == 0) {
            return found_expected ? SIM808_OK : SIM808_ERR_ERROR;
        }
    }

    return SIM808_ERR_TIMEOUT;
}

SIM808_Status_t SIM808_Init(void) {
    SIM808_Status_t st = SIM808_ERR_TIMEOUT;

    /* Probe modem responsiveness with up to 3 attempts */
    for (int attempt = 0; attempt < 3; attempt++) {
        st = SIM808_SendAT("AT", NULL, NULL, 0u, 1000u);
        if (st == SIM808_OK) {
            break;
        }
    }
    if (st != SIM808_OK) {
        return st;
    }

    /* Disable command echo for deterministic response parsing */
    st = SIM808_SendAT("ATE0", NULL, NULL, 0u, 1000u);
    if (st != SIM808_OK) {
        return st;
    }

    /* Preserve original GSM configuration sequence */
    st = SIM808_SendAT("AT+CLIP=1", NULL, NULL, 0u, 1000u);
    if (st != SIM808_OK) {
        return st;
    }

    st = SIM808_SendAT("AT+CNMI=2,1,0,0,0", NULL, NULL, 0u, 1000u);
    if (st != SIM808_OK) {
        return st;
    }

    st = SIM808_SendAT("AT+CMGF=1", NULL, NULL, 0u, 1000u);
    return st;
}

SIM808_Status_t SIM808_MakeCall(const char *phone_number) {
    if (phone_number == NULL || phone_number[0] == '\0') {
        return SIM808_ERR_INVALID_ARG;
    }
    if (strlen(phone_number) >= SIM808_PHONE_MAX) {
        return SIM808_ERR_INVALID_ARG;
    }

    char cmd[40];
    snprintf(cmd, sizeof(cmd), "ATD%s;", phone_number);
    return SIM808_SendAT(cmd, NULL, NULL, 0u, 3000u);
}

SIM808_Status_t SIM808_SendSMS(const char *phone_number, const char *text) {
    if (phone_number == NULL || text == NULL || phone_number[0] == '\0') {
        return SIM808_ERR_INVALID_ARG;
    }
    if (strlen(phone_number) >= SIM808_PHONE_MAX) {
        return SIM808_ERR_INVALID_ARG;
    }

    SIM808_Status_t st = SIM808_SendAT("AT+CMGF=1", NULL, NULL, 0u, 1000u);
    if (st != SIM808_OK) {
        return st;
    }

    char cmd[48];
    snprintf(cmd, sizeof(cmd), "AT+CMGS=\"%s\"", phone_number);
    UART2_SendString(cmd);
    UART2_SendString("\r");

    if (!wait_for_prompt(3000u)) {
        return SIM808_ERR_NO_PROMPT;
    }

    UART2_SendString(text);
    UART2_SendByte(0x1Au); /* Ctrl+Z */

    Timeout_t t;
    Timeout_Start(&t, 10000u);
    char line[SIM808_LINE_MAX];
    bool overflowed = false;
    while (!Timeout_Expired(&t)) {
        if (!read_line_timeout(line, sizeof(line), &t, &overflowed)) {
            break;
        }
        if (strcmp(line, "OK") == 0) {
            return SIM808_OK;
        }
        if (strcmp(line, "ERROR") == 0 || strncmp(line, "+CMS ERROR:", 11) == 0) {
            return SIM808_ERR_ERROR;
        }
    }
    return SIM808_ERR_TIMEOUT;
}

void SIM808_PollURC(void) {
    static char urc_buf[SIM808_LINE_MAX];
    static size_t urc_idx = 0u;
    uint8_t ch = 0u;

    while (UART2_ReadByte(&ch)) {
        if (ch == '\n') {
            urc_buf[urc_idx] = '\0';
            trim_crlf(urc_buf);
            if (urc_idx > 0u) {
                handle_urc_line(urc_buf);
            }
            urc_idx = 0u;
        } else if (ch != '\r') {
            if (urc_idx + 1u < sizeof(urc_buf)) {
                urc_buf[urc_idx++] = (char)ch;
            } else {
                urc_idx = 0u;
            }
        }
    }
}

bool SIM808_CheckIncomingCall(const char *expected_number) {
    SIM808_PollURC();
    if (!g_call_pending) {
        return false;
    }
    g_call_pending = false;
    if (expected_number == NULL) {
        return true;
    }
    return (strcmp(g_last_caller, expected_number) == 0);
}

const char *SIM808_GetLastCaller(void) {
    return g_last_caller;
}

SIM808_Status_t SIM808_GPRS_HttpPost(const char *apn,
                                     const char *url,
                                     const char *json_payload,
                                     int *http_status_out) {
    if (apn == NULL || url == NULL || json_payload == NULL) {
        return SIM808_ERR_INVALID_ARG;
    }

    char cmd[256];
    SIM808_Status_t st;

    st = SIM808_SendAT("AT+SAPBR=3,1,\"Contype\",\"GPRS\"", NULL, NULL, 0u, 2000u);
    if (st != SIM808_OK) return st;

    snprintf(cmd, sizeof(cmd), "AT+SAPBR=3,1,\"APN\",\"%s\"", apn);
    st = SIM808_SendAT(cmd, NULL, NULL, 0u, 2000u);
    if (st != SIM808_OK) return st;

    /* Open GPRS bearer (may return ERROR if already open; ignore only if already active) */
    st = SIM808_SendAT("AT+SAPBR=1,1", NULL, NULL, 0u, 5000u);
    if (st != SIM808_OK) return st;

    st = SIM808_SendAT("AT+HTTPINIT", NULL, NULL, 0u, 2000u);
    if (st != SIM808_OK) return st;

    st = SIM808_SendAT("AT+HTTPPARA=\"CID\",1", NULL, NULL, 0u, 2000u);
    if (st != SIM808_OK) goto cleanup;

    snprintf(cmd, sizeof(cmd), "AT+HTTPPARA=\"URL\",\"%s\"", url);
    st = SIM808_SendAT(cmd, NULL, NULL, 0u, 2000u);
    if (st != SIM808_OK) goto cleanup;

    st = SIM808_SendAT("AT+HTTPPARA=\"CONTENT\",\"application/json\"", NULL, NULL, 0u, 2000u);
    if (st != SIM808_OK) goto cleanup;

    size_t payload_len = strlen(json_payload);
    snprintf(cmd, sizeof(cmd), "AT+HTTPDATA=%u,5000", (unsigned)payload_len);
    UART2_SendString(cmd);
    UART2_SendString("\r\n");

    /* Wait for DOWNLOAD prompt (no trailing OK until payload is uploaded) */
    Timeout_t dl_t;
    Timeout_Start(&dl_t, 2000u);
    char dl_line[SIM808_LINE_MAX];
    bool dl_ok = false;
    bool dl_ovf = false;
    while (!Timeout_Expired(&dl_t)) {
        if (!read_line_timeout(dl_line, sizeof(dl_line), &dl_t, &dl_ovf)) {
            break;
        }
        if (strcmp(dl_line, "DOWNLOAD") == 0) {
            dl_ok = true;
            break;
        }
        if (strcmp(dl_line, "ERROR") == 0) {
            goto cleanup;
        }
    }
    if (!dl_ok) {
        st = SIM808_ERR_TIMEOUT;
        goto cleanup;
    }

    UART2_SendString(json_payload);

    /* Wait for OK after payload upload */
    Timeout_Start(&dl_t, 3000u);
    st = SIM808_ERR_TIMEOUT;
    while (!Timeout_Expired(&dl_t)) {
        if (!read_line_timeout(dl_line, sizeof(dl_line), &dl_t, &dl_ovf)) {
            break;
        }
        if (strcmp(dl_line, "OK") == 0) {
            st = SIM808_OK;
            break;
        }
        if (strcmp(dl_line, "ERROR") == 0) {
            st = SIM808_ERR_ERROR;
            break;
        }
    }
    if (st != SIM808_OK) goto cleanup;

    char action_line[SIM808_LINE_MAX];
    st = SIM808_SendAT("AT+HTTPACTION=1", "+HTTPACTION:", action_line, sizeof(action_line), 10000u);
    if (st == SIM808_OK && http_status_out != NULL) {
        /* Format: +HTTPACTION: 1,200,<len> */
        const char *comma = strchr(action_line, ',');
        if (comma != NULL) {
            *http_status_out = atoi(comma + 1);
        }
    }

cleanup:
    (void)SIM808_SendAT("AT+HTTPTERM", NULL, NULL, 0u, 2000u);
    return st;
}

const char *SIM808_StatusStr(SIM808_Status_t status) {
    switch (status) {
        case SIM808_OK:                  return "OK";
        case SIM808_ERR_TIMEOUT:         return "TIMEOUT";
        case SIM808_ERR_ERROR:           return "ERROR";
        case SIM808_ERR_INVALID_ARG:     return "INVALID_ARG";
        case SIM808_ERR_BUFFER_OVERFLOW: return "BUFFER_OVERFLOW";
        case SIM808_ERR_NO_PROMPT:       return "NO_PROMPT";
        case SIM808_ERR_NOT_READY:       return "NOT_READY";
        default:                         return "UNKNOWN";
    }
}
