#include "uart.h"
#include "ring_buffer.h"
#include "stm32f4_regs.h"

static uint8_t g_rx_storage[UART2_RX_BUFFER_SIZE];
static RingBuffer_t g_rx_rb;

#ifdef HOST_TEST
USART_TypeDef sim_usart2 = {0};
static UART2_TxHook_t g_tx_hook = NULL;
static void *g_tx_ctx = NULL;
static UART2_RxPollHook_t g_rx_poll_hook = NULL;
static void *g_rx_poll_ctx = NULL;
#endif

void UART2_Init(void) {
    RingBuffer_Init(&g_rx_rb, g_rx_storage, (uint16_t)UART2_RX_BUFFER_SIZE);

    /* Enable clocks for GPIOA (AHB1 bit 0) and USART2 (APB1 bit 17) */
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;

    /* PA2 (TX) and PA3 (RX) -> Alternate Function mode (MODER = 10) */
    GPIOA->MODER &= ~((3u << 4) | (3u << 6));
    GPIOA->MODER |=  ((2u << 4) | (2u << 6));

    /* High speed on PA2/PA3 for clean UART edges */
    GPIOA->OSPEEDR &= ~((3u << 4) | (3u << 6));
    GPIOA->OSPEEDR |=  ((2u << 4) | (2u << 6));

    /* Pull-up on PA3 (RX) to prevent floating-line noise when SIM808 is off */
    GPIOA->PUPDR &= ~((3u << 4) | (3u << 6));
    GPIOA->PUPDR |=  (1u << 6);

    /* Select AF7 (USART2) for PA2 [bits 11:8] and PA3 [bits 15:12] without clobbering PA0/PA1 */
    GPIOA->AFR[0] &= ~0x0000FF00u;
    GPIOA->AFR[0] |=  0x00007700u;

    /* Disable USART2 before configuring */
    USART2->CR1 = 0u;

    /* 9600 baud at 16 MHz APB1: 16,000,000 / (16 * 9600) = 104.1667 -> Mantissa=104 (0x68), Frac=3 -> 0x0683 */
    USART2->BRR = 0x0683u;

    /* Enable USART2, Receiver, Transmitter, and RXNE interrupt */
    USART2->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE;

#ifdef HOST_TEST
    /* In host simulation, TXE and TC are always ready */
    USART2->SR = USART_SR_TXE | USART_SR_TC;
#endif

    NVIC_EnableIRQ(USART2_IRQn);
}

void UART2_SendByte(uint8_t byte) {
#ifdef HOST_TEST
    USART2->DR = (uint32_t)byte;
    if (g_tx_hook != NULL) {
        g_tx_hook(byte, g_tx_ctx);
    }
#else
    /* Bounded wait on TXE prevents permanent hang if peripheral clock is misconfigured */
    uint32_t guard = 100000u;
    while (!(USART2->SR & USART_SR_TXE) && guard-- > 0u) {
    }
    USART2->DR = (uint32_t)byte;
    guard = 100000u;
    while (!(USART2->SR & USART_SR_TC) && guard-- > 0u) {
    }
#endif
}

void UART2_SendBuffer(const uint8_t *data, size_t len) {
    if (data == NULL) {
        return;
    }
    for (size_t i = 0u; i < len; i++) {
        UART2_SendByte(data[i]);
    }
}

void UART2_SendString(const char *str) {
    if (str == NULL) {
        return;
    }
    while (*str != '\0') {
        UART2_SendByte((uint8_t)(*str));
        str++;
    }
}

uint16_t UART2_Available(void) {
#ifdef HOST_TEST
    UART2_PollHost();
#endif
    return RingBuffer_Available(&g_rx_rb);
}

bool UART2_ReadByte(uint8_t *byte) {
#ifdef HOST_TEST
    UART2_PollHost();
#endif
    return RingBuffer_Pop(&g_rx_rb, byte);
}

void UART2_FlushRx(void) {
    __disable_irq();
    RingBuffer_Clear(&g_rx_rb);
    __enable_irq();
}

uint32_t UART2_RxOverflowCount(void) {
    return RingBuffer_OverflowCount(&g_rx_rb);
}

void USART2_IRQHandler(void) {
    uint32_t sr = USART2->SR;

    /* Clear Overrun Error (ORE), Framing Error (FE), or Noise Error (NF) by reading DR */
    if (sr & (USART_SR_ORE | USART_SR_FE | USART_SR_NF)) {
        volatile uint32_t dummy = USART2->DR;
        (void)dummy;
    }

    if (sr & USART_SR_RXNE) {
        uint8_t rx_byte = (uint8_t)(USART2->DR & 0xFFu);
        (void)RingBuffer_Push(&g_rx_rb, rx_byte);
#ifdef HOST_TEST
        USART2->SR &= ~USART_SR_RXNE;
#endif
    }
}

#ifdef HOST_TEST
void UART2_SetTxHook(UART2_TxHook_t hook, void *ctx) {
    g_tx_hook = hook;
    g_tx_ctx = ctx;
}

void UART2_SetRxPollHook(UART2_RxPollHook_t hook, void *ctx) {
    g_rx_poll_hook = hook;
    g_rx_poll_ctx = ctx;
}

void UART2_InjectRxByte(uint8_t byte) {
    /* Simulate hardware placing byte in DR, setting RXNE, and firing USART2_IRQHandler */
    USART2->DR = (uint32_t)byte;
    USART2->SR |= USART_SR_RXNE;
    USART2_IRQHandler();
}

void UART2_InjectRxString(const char *str) {
    if (str == NULL) {
        return;
    }
    while (*str != '\0') {
        UART2_InjectRxByte((uint8_t)(*str));
        str++;
    }
}

void UART2_PollHost(void) {
    if (g_rx_poll_hook != NULL) {
        g_rx_poll_hook(g_rx_poll_ctx);
    }
}
#endif
