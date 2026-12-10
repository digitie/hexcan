#include "addon_io.h"
#include "stm32g4xx_hal.h"
#include <string.h>

enum { CHANNELS = 3, ALL_CHANNELS = 7, TX_PENDING_MS = 30 };
typedef struct {
    FDCAN_GlobalTypeDef *instance;
    GPIO_TypeDef *port;
    uint16_t rx, tx;
    uint32_t af, prescaler;
} channel_t;
static const channel_t channel[CHANNELS] = {
    {FDCAN1, GPIOA, GPIO_PIN_11, GPIO_PIN_12, GPIO_AF9_FDCAN1, 2},
    {FDCAN2, GPIOB, GPIO_PIN_5, GPIO_PIN_6, GPIO_AF9_FDCAN2, 2},
    {FDCAN3, GPIOB, GPIO_PIN_3, GPIO_PIN_4, GPIO_AF11_FDCAN3, 8}
};
static FDCAN_HandleTypeDef can[CHANNELS];
static bool peripherals_ready;
static bool initialized;
static uint8_t active, dropped;
static uint32_t tx_started, last_gate_check;
static uint32_t last_tick;
static uint64_t elapsed_us;
static bool pending_tx(void);
static bool tx_healthy(void);

void SysTick_Handler(void)
{
    HAL_IncTick();
}

static void gpio(GPIO_TypeDef *port, uint32_t pins, uint32_t mode, uint32_t alternate)
{
    GPIO_InitTypeDef init = {.Pin = pins, .Mode = mode, .Pull = GPIO_NOPULL,
                             .Speed = GPIO_SPEED_FREQ_HIGH, .Alternate = alternate};
    HAL_GPIO_Init(port, &init);
}

static void tx_pads(uint8_t mask)
{
    for (unsigned i = 0; i < CHANNELS; ++i) {
        bool connect = (mask & (1U << i)) != 0;
        gpio(channel[i].port, channel[i].tx, connect ? GPIO_MODE_AF_PP : GPIO_MODE_ANALOG,
             connect ? channel[i].af : 0);
    }
}

static void latch(uint8_t mask)
{
    /* PB0..2 drive the three JP inputs. The common positive edge copies all
     * three D pins. Disconnecting a jumper changes D but does not clear Q. */
    GPIOB->BSRR = ((uint32_t)(ALL_CHANNELS & ~mask) << 16) | mask;
    __DSB();
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_6, GPIO_PIN_SET);
    __DSB();
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_6, GPIO_PIN_RESET);
    __DSB();
}

static bool gate_matches(uint8_t mask)
{
    uint32_t pins = GPIOB->IDR;
    uint8_t q = ((pins & GPIO_PIN_13) ? 1U : 0U) | ((pins & GPIO_PIN_11) ? 2U : 0U) |
                ((pins & GPIO_PIN_15) ? 4U : 0U);
    return q == mask && (!mask || (pins & GPIO_PIN_12));
}

static void phy_standby(void)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4 | GPIO_PIN_5, GPIO_PIN_SET);
    /* TJA1055 EN first, then STB: 11 -> 10 -> 00, avoiding go-to-sleep 01. */
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_6, GPIO_PIN_RESET);
}

static void phy_receive(void)
{
    /* TCAN1044A needs STB low for full-speed RX. TJA1055 needs STB=EN=1. */
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_6, GPIO_PIN_SET);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_SET);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4 | GPIO_PIN_5, GPIO_PIN_RESET);
}

void addon_io_stop(void)
{
    /* GPIO clocks and output latches are prepared by addon_io_start before
     * any CAN controller or transceiver can drive. */
    latch(0);
    tx_pads(0);
    phy_standby();
    if (__HAL_RCC_FDCAN_IS_CLK_ENABLED()) {
        __HAL_RCC_FDCAN_FORCE_RESET();
        __DSB();
        __HAL_RCC_FDCAN_RELEASE_RESET();
    }
    active = 0;
    initialized = false;
}

static bool setup_clocks(void)
{
    RCC_OscInitTypeDef osc = {.OscillatorType = RCC_OSCILLATORTYPE_HSE,
                              .HSEState = RCC_HSE_ON, .PLL.PLLState = RCC_PLL_NONE};
    RCC_ClkInitTypeDef clocks = {.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK |
                                    RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2,
                                 .SYSCLKSource = RCC_SYSCLKSOURCE_HSE,
                                 .AHBCLKDivider = RCC_SYSCLK_DIV1,
                                 .APB1CLKDivider = RCC_HCLK_DIV1, .APB2CLKDivider = RCC_HCLK_DIV1};
    RCC_PeriphCLKInitTypeDef peripheral = {.PeriphClockSelection = RCC_PERIPHCLK_FDCAN |
                                             RCC_PERIPHCLK_USART2,
                                           .FdcanClockSelection = RCC_FDCANCLKSOURCE_HSE,
                                           .Usart2ClockSelection = RCC_USART2CLKSOURCE_PCLK1};
    return HAL_RCC_OscConfig(&osc) == HAL_OK &&
           HAL_RCC_ClockConfig(&clocks, FLASH_LATENCY_0) == HAL_OK &&
           HAL_RCCEx_PeriphCLKConfig(&peripheral) == HAL_OK;
}

bool addon_io_loopback(void)
{
    return HEXCAN_INTERNAL_LOOPBACK != 0;
}

static bool setup_can(unsigned i, bool writable)
{
    const channel_t *ch = &channel[i];
    FDCAN_HandleTypeDef *h = &can[i];
    h->Instance = ch->instance;
    h->Init = (FDCAN_InitTypeDef){
        .ClockDivider = FDCAN_CLOCK_DIV1, .FrameFormat = FDCAN_FRAME_CLASSIC,
        .Mode = addon_io_loopback() ? FDCAN_MODE_INTERNAL_LOOPBACK :
                (writable ? FDCAN_MODE_NORMAL : FDCAN_MODE_BUS_MONITORING),
        .AutoRetransmission = DISABLE, .TransmitPause = DISABLE,
        .ProtocolException = DISABLE, .NominalPrescaler = ch->prescaler, .NominalSyncJumpWidth = 1,
        .NominalTimeSeg1 = 13, .NominalTimeSeg2 = 2, .DataPrescaler = ch->prescaler,
        .DataSyncJumpWidth = 1, .DataTimeSeg1 = 13, .DataTimeSeg2 = 2,
        .StdFiltersNbr = 0, .ExtFiltersNbr = 0, .TxFifoQueueMode = FDCAN_TX_FIFO_OPERATION};
    return HAL_FDCAN_Init(h) == HAL_OK &&
           HAL_FDCAN_ConfigGlobalFilter(h, FDCAN_ACCEPT_IN_RX_FIFO0, FDCAN_ACCEPT_IN_RX_FIFO0,
                                        FDCAN_FILTER_REMOTE, FDCAN_FILTER_REMOTE) == HAL_OK &&
           HAL_FDCAN_Start(h) == HAL_OK;
}

static bool configure(uint8_t mask)
{
    uint8_t physical = addon_io_loopback() ? 0 : mask;
    latch(0);
    tx_pads(0);
    active = 0;
    if (initialized) {
        for (unsigned i = 0; i < CHANNELS; ++i) {
            uint32_t n = HAL_FDCAN_GetRxFifoFillLevel(&can[i], FDCAN_RX_FIFO0);
            if (__HAL_FDCAN_GET_FLAG(&can[i], FDCAN_FLAG_RX_FIFO0_MESSAGE_LOST)) { ++n; }
            dropped = n > (uint32_t)(UINT8_MAX - dropped) ? UINT8_MAX : (uint8_t)(dropped + n);
        }
    }
    initialized = false;
    /* Shared RCC reset clears all pending TX requests, including those blocked
     * by arbitration. A peripheral stop or asynchronous TXBCR alone cannot
     * establish that an old request will never transmit after re-arming. */
    __HAL_RCC_FDCAN_FORCE_RESET();
    __DSB();
    __HAL_RCC_FDCAN_RELEASE_RESET();
    memset(can, 0, sizeof(can));
    if (!gate_matches(0)) { return false; }
    latch(physical);
    if (!gate_matches(physical)) { return false; }
    for (unsigned i = 0; i < CHANNELS; ++i) {
        if (!gate_matches(physical) || !setup_can(i, (physical & (1U << i)) != 0)) { return false; }
    }
    latch(physical);
    if (!gate_matches(physical)) { return false; }
    tx_pads(physical);
    if (!addon_io_loopback()) { phy_receive(); }
    active = mask;
    initialized = true;
    return true;
}

static bool restore_monitor(void)
{
    if (configure(0)) { return true; }
    addon_io_stop();
    return false;
}

bool addon_io_set_modes(uint8_t mask)
{
    if (!initialized) {
        if (!peripherals_ready || mask != 0) { return false; }
        return restore_monitor();
    }
    uint8_t physical = addon_io_loopback() ? 0 : mask;
    uint8_t prior = addon_io_loopback() ? 0 : active;
    /* A supervisor pulse clears Q asynchronously. Never re-clock a lost arm
     * before sampling it, even if the supervisor has since released clear. */
    if (!gate_matches(prior) || !tx_healthy()) {
        (void)restore_monitor();
        return mask == 0 && initialized;
    }
    if (mask == active && (mask != 0 || !pending_tx())) {
        latch(physical);
        if (gate_matches(physical)) { return true; }
    } else if (!(mask & ~ALL_CHANNELS) && configure(mask)) {
        return true;
    }
    (void)restore_monitor();
    return false;
}

uint8_t addon_io_modes(void)
{
    uint8_t physical = addon_io_loopback() ? 0 : active;
    if (active && (!gate_matches(physical) || !tx_healthy())) {
        (void)restore_monitor();
    }
    return active;
}

uint32_t addon_io_now_ms(void) { return HAL_GetTick(); }

bool addon_io_seed(uint32_t *seed)
{
    if (!seed) { return false; }
    *seed = 0;
    RCC_OscInitTypeDef osc = {.OscillatorType = RCC_OSCILLATORTYPE_HSI48,
                              .HSI48State = RCC_HSI48_ON, .PLL.PLLState = RCC_PLL_NONE};
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) { return false; }
    __HAL_RCC_RNG_CONFIG(RCC_RNGCLKSOURCE_HSI48);
    __HAL_RCC_RNG_CLK_ENABLE();
    __HAL_RCC_RNG_FORCE_RESET();
    __HAL_RCC_RNG_RELEASE_RESET();
    RNG->CR = RNG_CR_RNGEN;
    const uint32_t errors = RNG_SR_CECS | RNG_SR_SECS | RNG_SR_CEIS | RNG_SR_SEIS;
    uint32_t start = HAL_GetTick(), previous = 0;
    bool have_previous = false;
    while ((uint32_t)(HAL_GetTick() - start) < 10U) {
        uint32_t status = RNG->SR;
        if (status & errors) { break; }
        if (!(status & RNG_SR_DRDY)) { continue; }
        uint32_t word = RNG->DR;
        if (RNG->SR & errors) { break; }
        if (have_previous) {
            if (word && word != previous) { *seed = word; }
            break;
        }
        have_previous = true;
        previous = word;
    }
    RNG->CR = 0;
    __HAL_RCC_RNG_CLK_DISABLE();
    __HAL_RCC_HSI48_DISABLE();
    return *seed != 0;
}

bool addon_io_start(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    phy_standby();
    gpio(GPIOA, GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_8, GPIO_MODE_OUTPUT_PP, 0);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2, GPIO_PIN_RESET);
    gpio(GPIOB, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2, GPIO_MODE_OUTPUT_PP, 0);
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_6, GPIO_PIN_RESET);
    gpio(GPIOC, GPIO_PIN_6, GPIO_MODE_OUTPUT_PP, 0);
    gpio(GPIOB, GPIO_PIN_11 | GPIO_PIN_12 | GPIO_PIN_13 | GPIO_PIN_15, GPIO_MODE_INPUT, 0);
    addon_io_stop();
    if (HAL_Init() != HAL_OK || !setup_clocks()) { return false; }
    __HAL_RCC_FDCAN_CLK_ENABLE();
    for (unsigned i = 0; i < CHANNELS; ++i) {
        gpio(channel[i].port, channel[i].rx, GPIO_MODE_AF_PP, channel[i].af);
    }
    peripherals_ready = true;
    if (!restore_monitor()) { return false; }
    __HAL_RCC_USART2_CLK_ENABLE();
    gpio(GPIOA, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3, GPIO_MODE_AF_PP, GPIO_AF7_USART2);
    USART2->BRR = 16U; /* 16 MHz PCLK1, oversampling 16, 1 Mbaud. */
    USART2->CR3 = USART_CR3_RTSE | USART_CR3_CTSE;
    USART2->CR1 = USART_CR1_FIFOEN | USART_CR1_RE | USART_CR1_TE | USART_CR1_UE;
    __HAL_RCC_TIM2_CLK_ENABLE();
    TIM2->PSC = 15U;
    TIM2->ARR = UINT32_MAX;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->CR1 = TIM_CR1_CEN;
    return true;
}

static void capture_one(unsigned i, hexcan_slot_queue_t *queue)
{
    FDCAN_HandleTypeDef *h = &can[i];
    if (__HAL_FDCAN_GET_FLAG(h, FDCAN_FLAG_RX_FIFO0_MESSAGE_LOST)) {
        __HAL_FDCAN_CLEAR_FLAG(h, FDCAN_FLAG_RX_FIFO0_MESSAGE_LOST);
        hexcan_slot_lost(queue);
    }
    if (!HAL_FDCAN_GetRxFifoFillLevel(h, FDCAN_RX_FIFO0)) { return; }
    FDCAN_RxHeaderTypeDef header;
    uint8_t raw[64];
    if (HAL_FDCAN_GetRxMessage(h, FDCAN_RX_FIFO0, &header, raw) != HAL_OK ||
        header.FDFormat != FDCAN_CLASSIC_CAN || header.DataLength > 8U) {
        hexcan_slot_lost(queue);
        return;
    }
    uint32_t now = TIM2->CNT;
    elapsed_us += (uint32_t)(now - last_tick);
    last_tick = now;
    hexcan_slot_sample_t sample = {.time_us = elapsed_us};
    sample.record.bus_id = (uint8_t)i;
    sample.record.can_id = header.Identifier;
    sample.record.flags = (header.IdType == FDCAN_EXTENDED_ID ? 1U : 0U) |
                          (header.RxFrameType == FDCAN_REMOTE_FRAME ? 2U : 0U);
    sample.record.dlc = (uint8_t)header.DataLength;
    if (header.RxFrameType == FDCAN_DATA_FRAME) { memcpy(sample.record.data, raw, header.DataLength); }
    (void)hexcan_slot_capture(queue, &sample);
}

void addon_io_capture(hexcan_slot_queue_t *queue)
{
    uint32_t now = TIM2->CNT;
    elapsed_us += (uint32_t)(now - last_tick);
    last_tick = now;
    if (!initialized || !queue) { return; }
    uint32_t lost = (uint32_t)queue->dropped + dropped;
    queue->dropped = lost > UINT8_MAX ? UINT8_MAX : (uint8_t)lost;
    dropped = 0;
    static unsigned first;
    for (unsigned j = 0; j < CHANNELS; ++j) { capture_one((first + j) % CHANNELS, queue); }
    first = (first + 1U) % CHANNELS;
}

static bool pending_tx(void)
{
    return (FDCAN1->TXBRP | FDCAN2->TXBRP | FDCAN3->TXBRP) != 0;
}

static bool tx_healthy(void)
{
    for (unsigned i = 0; i < CHANNELS; ++i) {
        if (channel[i].instance->PSR & FDCAN_PSR_BO) { return false; }
    }
    return !pending_tx() || (uint32_t)(HAL_GetTick() - tx_started) < TX_PENDING_MS;
}

static bool submit(const canview_wire_can_record_t *r)
{
    FDCAN_TxHeaderTypeDef header = {.Identifier = r->can_id,
        .IdType = (r->flags & 1U) ? FDCAN_EXTENDED_ID : FDCAN_STANDARD_ID,
        .TxFrameType = FDCAN_DATA_FRAME,
        .DataLength = r->dlc, .FDFormat = FDCAN_CLASSIC_CAN, .BitRateSwitch = FDCAN_BRS_OFF};
    tx_started = HAL_GetTick();
    return HAL_FDCAN_AddMessageToTxFifoQ(&can[r->bus_id], &header, r->data) == HAL_OK;
}

bool addon_io_send(const canview_wire_can_record_t *r)
{
    if (!initialized || !r || r->bus_id >= CHANNELS || !(active & (1U << r->bus_id)) ||
        r->dlc > 8 || r->flags > 1U ||
        r->can_id > ((r->flags & 1U) ? 0x1fffffffU : 0x7ffU)) { return false; }
    uint8_t physical = addon_io_loopback() ? 0 : active;
    bool allowed = gate_matches(physical) && tx_healthy();
    if (allowed) { latch(physical); }
    if (!allowed || !gate_matches(physical)) {
        (void)restore_monitor();
        return false;
    }
    if (pending_tx()) { return false; }
    if (submit(r)) { return true; }
    (void)restore_monitor();
    return false;
}

bool addon_io_service(void)
{
    if (!initialized) { return false; }
    uint32_t now = HAL_GetTick();
    uint8_t physical = addon_io_loopback() ? 0 : active;
    bool allowed = gate_matches(physical) && tx_healthy();
    if (allowed && physical && now != last_gate_check) { latch(physical); last_gate_check = now; }
    if (!allowed || !gate_matches(physical)) {
        return restore_monitor();
    }
#if HEXCAN_INTERNAL_LOOPBACK
    static uint32_t last_ms;
    static uint8_t bus;
    if (!active && !pending_tx() && (uint32_t)(now - last_ms) >= 100U) {
        const canview_wire_can_record_t fixture = {.bus_id = bus, .can_id = 0x321U + bus,
                                                    .dlc = 4, .data = {'H','X','L','B'}};
        last_ms = now;
        bus = (bus + 1U) % CHANNELS;
        if (!submit(&fixture)) { return false; }
    }
#endif
    return true;
}

int32_t addon_io_read(void)
{
    uint32_t flags = USART2->ISR;
    if (flags & (USART_ISR_ORE | USART_ISR_NE | USART_ISR_FE | USART_ISR_PE)) {
        USART2->ICR = USART_ICR_ORECF | USART_ICR_NECF | USART_ICR_FECF | USART_ICR_PECF;
        USART2->RQR = USART_RQR_RXFRQ;
        return -2;
    }
    return flags & USART_ISR_RXNE_RXFNE ? (int32_t)(USART2->RDR & 0xffU) : -1;
}

bool addon_io_write(uint8_t byte)
{
    if ((USART2->ISR & USART_ISR_TXE_TXFNF) == 0U) { return false; }
    USART2->TDR = byte;
    return true;
}
