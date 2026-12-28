#include "app.h"
#include "gpio.h"
#include "gps.h"
#include "ring_buffer.h"
#include "sim808.h"
#include "stm32f4_regs.h"
#include "systick.h"
#include "telemetry.h"
#include "uart.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_tests_run = 0;
static int g_tests_passed = 0;

#define RUN_TEST(fn)                                  \
    do {                                              \
        g_tests_run++;                                \
        printf("  [RUN ] %s\n", #fn);                 \
        fn();                                         \
        g_tests_passed++;                             \
        printf("  [PASS] %s\n", #fn);                 \
    } while (0)

typedef struct {
    char tx_log[512];
    size_t tx_len;
    bool auto_respond_ok;
    const char *canned_reply;
} MockModem_t;

static void mock_tx_hook(uint8_t byte, void *ctx) {
    MockModem_t *m = (MockModem_t *)ctx;
    if (m->tx_len + 1u < sizeof(m->tx_log)) {
        m->tx_log[m->tx_len++] = (char)byte;
        m->tx_log[m->tx_len] = '\0';
    }
    if (byte == '\n' && m->canned_reply != NULL) {
        UART2_InjectRxString(m->canned_reply);
        m->canned_reply = NULL;
    } else if (byte == '\n' && m->auto_respond_ok) {
        UART2_InjectRxString("OK\r\n");
    }
}

static void mock_rx_poll_advance_time(void *ctx) {
    (void)ctx;
    SysTick_AdvanceMs(10u);
}

static void test_gpio_and_uart_registers(void) {
    memset(&sim_rcc, 0, sizeof(sim_rcc));
    memset(&sim_gpioa, 0, sizeof(sim_gpioa));
    memset(&sim_gpiod, 0, sizeof(sim_gpiod));
    memset(&sim_usart2, 0, sizeof(sim_usart2));

    /* Pre-populate PA0/PA1 AFR to ensure UART2_Init preserves them */
    GPIOA->AFR[0] = 0x00000022u;

    GPIO_Init();
    UART2_Init();

    assert((RCC->AHB1ENR & RCC_AHB1ENR_GPIODEN) != 0u);
    assert((RCC->AHB1ENR & RCC_AHB1ENR_GPIOAEN) != 0u);
    assert((RCC->APB1ENR & RCC_APB1ENR_USART2EN) != 0u);

    /* PD12 configured as output (01) and initially OFF */
    assert(((GPIOD->MODER >> 24) & 0x3u) == 1u);
    assert((GPIOD->ODR & (1u << 12)) == 0u);
    GPIO_LedOn(LED_STATUS);
    assert((GPIOD->ODR & (1u << 12)) != 0u);
    GPIO_LedOff(LED_STATUS);
    assert((GPIOD->ODR & (1u << 12)) == 0u);

    /* PA2/PA3 AF7 and PA0/PA1 preserved */
    assert((GPIOA->AFR[0] & 0x0000FFFFu) == 0x00007722u);
    assert(USART2->BRR == 0x0683u);
    assert((USART2->CR1 & (USART_CR1_UE | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE)) ==
           (USART_CR1_UE | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE));
}

static void test_ring_buffer_boundaries(void) {
    uint8_t storage[8];
    RingBuffer_t rb;
    RingBuffer_Init(&rb, storage, sizeof(storage));

    assert(RingBuffer_IsEmpty(&rb));
    assert(!RingBuffer_IsFull(&rb));

    /* Capacity 8 holds 7 usable bytes */
    for (uint8_t i = 0u; i < 7u; i++) {
        assert(RingBuffer_Push(&rb, (uint8_t)('A' + i)));
    }
    assert(RingBuffer_IsFull(&rb));
    assert(RingBuffer_Available(&rb) == 7u);

    /* 8th push must fail and increment overflow */
    assert(!RingBuffer_Push(&rb, 'Z'));
    assert(RingBuffer_OverflowCount(&rb) == 1u);

    uint8_t ch = 0u;
    for (uint8_t i = 0u; i < 4u; i++) {
        assert(RingBuffer_Pop(&rb, &ch));
        assert(ch == (uint8_t)('A' + i));
    }
    assert(RingBuffer_Available(&rb) == 3u);

    /* Wrap-around pushes */
    for (uint8_t i = 0u; i < 4u; i++) {
        assert(RingBuffer_Push(&rb, (uint8_t)('0' + i)));
    }
    assert(RingBuffer_IsFull(&rb));
    assert(RingBuffer_Available(&rb) == 7u);

    RingBuffer_Clear(&rb);
    assert(RingBuffer_IsEmpty(&rb));
}

static void test_systick_wraparound_timeout(void) {
    SysTick_SetMillis(0xFFFFFFF0u);
    Timeout_t t;
    Timeout_Start(&t, 32u);

    assert(!Timeout_Expired(&t));
    SysTick_AdvanceMs(16u); /* wraps to 0x00000000 */
    assert(!Timeout_Expired(&t));
    SysTick_AdvanceMs(16u); /* 0x00000010 */
    assert(Timeout_Expired(&t));
}

static void test_uart_rx_and_ore_recovery(void) {
    UART2_Init();
    UART2_SetTxHook(NULL, NULL);
    UART2_SetRxPollHook(NULL, NULL);

    /* Simulate Overrun Error + valid byte */
    USART2->SR = USART_SR_ORE | USART_SR_RXNE;
    USART2->DR = 'K';
    USART2_IRQHandler();

    uint8_t b = 0u;
    assert(UART2_ReadByte(&b));
    assert(b == 'K');
}

static void test_sim808_at_ok_error_timeout(void) {
    UART2_Init();
    SysTick_SetMillis(0u);
    UART2_SetRxPollHook(mock_rx_poll_advance_time, NULL);

    MockModem_t modem = {.auto_respond_ok = true};
    UART2_SetTxHook(mock_tx_hook, &modem);

    assert(SIM808_SendAT("AT", NULL, NULL, 0u, 500u) == SIM808_OK);
    assert(strstr(modem.tx_log, "AT\r\n") != NULL);

    /* Error response */
    modem.auto_respond_ok = false;
    modem.canned_reply = "ERROR\r\n";
    assert(SIM808_SendAT("AT+BAD", NULL, NULL, 0u, 500u) == SIM808_ERR_ERROR);

    /* Timeout when modem is silent */
    modem.canned_reply = NULL;
    assert(SIM808_SendAT("AT", NULL, NULL, 0u, 100u) == SIM808_ERR_TIMEOUT);

    /* Non-blocking +CLIP URC detection */
    UART2_InjectRxString("\r\nRING\r\n+CLIP: \"+21698377000\",145,\"\",0,\"\",0\r\n");
    assert(SIM808_CheckIncomingCall("+21698377000"));
    assert(!SIM808_CheckIncomingCall("+21698377000")); /* consumed */
}

static void test_gps_parsing_valid_and_invalid(void) {
    GPS_Data_t gps;

    /* Valid decimal +CGPSINF frame (Tunis, Tunisia) */
    assert(GPS_ParseCGPSINF("+CGPSINF: 0,36.806500,10.181500,12.4,20261228150000.000,1,8,42.5,180.0", &gps));
    assert(gps.valid);
    assert(gps.fix_status == GPS_FIX_3D);
    assert(fabs(gps.latitude - 36.8065) < 1e-5);
    assert(fabs(gps.longitude - 10.1815) < 1e-5);
    assert(fabs(gps.altitude_m - 12.4f) < 0.1f);
    assert(fabs(gps.speed_kmh - 42.5f) < 0.1f);
    assert(gps.satellites == 8u);
    assert(strcmp(gps.timestamp_iso, "2026-12-28T15:00:00Z") == 0);

    /* Valid NMEA ddmm.mmmm format conversion (3648.3900 -> 36.8065) */
    assert(GPS_ParseCGPSINF("+CGPSINF: 0,3648.3900,1010.8900,15.0,20261228150500.000,1,3,0.0,0.0", &gps));
    assert(gps.valid);
    assert(gps.fix_status == GPS_FIX_2D);
    assert(fabs(gps.latitude - 36.8065) < 1e-4);
    assert(fabs(gps.longitude - 10.1815) < 1e-4);

    /* NO_FIX empty fields */
    assert(GPS_ParseCGPSINF("+CGPSINF: 0,,,,0,0,0,0,0", &gps));
    assert(!gps.valid);
    assert(gps.fix_status == GPS_FIX_NONE);

    /* Null Island (0.0, 0.0) rejected */
    assert(GPS_ParseCGPSINF("+CGPSINF: 0,0.000000,0.000000,0.0,20261228150000.000,0,0,0,0", &gps));
    assert(!gps.valid);

    /* Out-of-bounds latitude (> 9000 in NMEA or invalid) */
    assert(GPS_ParseCGPSINF("+CGPSINF: 0,9999.0000,10.0000,0.0,20261228150000.000,1,5,0,0", &gps));
    assert(!gps.valid);

    /* Valid +CGNSINF frame */
    assert(GPS_ParseCGNSINF("+CGNSINF: 1,1,20261228151000.000,36.842100,10.228900,22.0,55.2,90.0,1,,1.2,1.5,0.9,,7,5,,,", &gps));
    assert(gps.valid);
    assert(gps.fix_status == GPS_FIX_3D);
    assert(gps.satellites == 7u);

    /* Malformed line without prefix */
    assert(!GPS_ParseCGPSINF("GARBAGE DATA", &gps));
}

static void test_telemetry_json_and_queue(void) {
    Telemetry_Packet_t pkt;
    memset(&pkt, 0, sizeof(pkt));
    snprintf(pkt.vehicle_id, sizeof(pkt.vehicle_id), "VH-STM32-01");
    pkt.gps.valid = true;
    pkt.gps.fix_status = GPS_FIX_3D;
    pkt.gps.latitude = 36.806500;
    pkt.gps.longitude = 10.181500;
    pkt.gps.altitude_m = 12.50f;
    pkt.gps.speed_kmh = 48.00f;
    pkt.gps.satellites = 8u;
    snprintf(pkt.gps.timestamp_iso, sizeof(pkt.gps.timestamp_iso), "2026-12-28T15:00:00Z");
    pkt.seq = 42u;
    pkt.source = "hardware";

    char json[TELEMETRY_JSON_MAX];
    int len = Telemetry_FormatJSON(&pkt, json, sizeof(json));
    assert(len > 0);
    assert(strstr(json, "\"vehicle_id\":\"VH-STM32-01\"") != NULL);
    assert(strstr(json, "\"fix_status\":\"3D_FIX\"") != NULL);
    assert(strstr(json, "\"source\":\"hardware\"") != NULL);

    /* Queue overflow overwrites oldest */
    Telemetry_Queue_t q;
    Telemetry_QueueInit(&q);
    for (uint32_t i = 1u; i <= TELEMETRY_QUEUE_CAP + 2u; i++) {
        pkt.seq = i;
        assert(Telemetry_QueuePush(&q, &pkt));
    }
    assert(Telemetry_QueueCount(&q) == TELEMETRY_QUEUE_CAP);
    assert(q.dropped_count == 2u);

    Telemetry_Packet_t out;
    assert(Telemetry_QueuePop(&q, &out));
    assert(out.seq == 3u); /* 1 and 2 were overwritten */
}

int main(void) {
    printf("Running STM32F4 Firmware Unit Tests...\n");
    RUN_TEST(test_gpio_and_uart_registers);
    RUN_TEST(test_ring_buffer_boundaries);
    RUN_TEST(test_systick_wraparound_timeout);
    RUN_TEST(test_uart_rx_and_ore_recovery);
    RUN_TEST(test_sim808_at_ok_error_timeout);
    RUN_TEST(test_gps_parsing_valid_and_invalid);
    RUN_TEST(test_telemetry_json_and_queue);
    printf("Result: %d/%d tests passed.\n", g_tests_passed, g_tests_run);
    return (g_tests_passed == g_tests_run) ? 0 : 1;
}
