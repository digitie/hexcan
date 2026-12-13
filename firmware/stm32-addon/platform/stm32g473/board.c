#include "addon_io.h"
#include "slot_spi.h"
#ifdef HEXCAN_GATEWAY
#include "addon_gateway_io.h"
#endif
#include "stm32g4xx_hal.h"
#include <string.h>
#ifdef HEXCAN_PARK_POWER
#include "hexcan_slot_power.h"
#endif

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
#ifdef HEXCAN_GATEWAY
static addon_timing_t timing[CHANNELS]={{500000,0,HEXCAN_GW_FORMAT_CLASSIC},
    {500000,0,HEXCAN_GW_FORMAT_CLASSIC},{125000,0,HEXCAN_GW_FORMAT_CLASSIC}};
static uint32_t reconfigure_lost[CHANNELS], gateway_tx_start[CHANNELS], gateway_tx_lost[CHANNELS];
static uint8_t gateway_pending;
static hexcan_ids_port_t id_inventory[CHANNELS];
static uint32_t id_pending_tx[CHANNELS];
static const uint8_t dlc_length[]={0,1,2,3,4,5,6,7,8,12,16,20,24,32,48,64};
#endif
static bool pending_tx(void);
static bool tx_healthy(void);

#ifdef HEXCAN_PARK_POWER
enum { PARK_HS1=GPIO_PIN_11, PARK_HS2=GPIO_PIN_5, PARK_PG=GPIO_PIN_12,
       PARK_EXTI=PARK_HS1|PARK_HS2|PARK_PG, FT_SLEEP_US=60 };
static bool power_parked, power_waiting;
static volatile bool power_went_low;

static bool power_good(void)
{
    return (GPIOB->IDR & PARK_PG)!=0;
}

static void power_sample(void)
{
    if (!power_good()) { power_went_low=true; }
    else if (power_went_low) { addon_spi_wake_latch(); }
}

void EXTI9_5_IRQHandler(void)
{
    if (EXTI->PR1 & PARK_HS2) {
        EXTI->PR1=PARK_HS2;
        addon_spi_wake_latch();
    }
}

void EXTI15_10_IRQHandler(void)
{
    uint32_t pending=EXTI->PR1 & (PARK_HS1|PARK_PG);
    EXTI->PR1=pending;
    if (pending & PARK_PG) { power_sample(); }
    if (pending & PARK_HS1) { addon_spi_wake_latch(); }
}

static void power_listen(void)
{
    uint32_t primask=__get_PRIMASK();
    __disable_irq();
    power_went_low=false;
    addon_spi_wake_clear();
    /* EXTI11=PA11, EXTI5=PB5, EXTI12=PB12. Keep SPI EXTI4 untouched. */
    MODIFY_REG(SYSCFG->EXTICR[1],SYSCFG_EXTICR2_EXTI5,SYSCFG_EXTICR2_EXTI5_PB);
    CLEAR_BIT(SYSCFG->EXTICR[2],SYSCFG_EXTICR3_EXTI11);
    MODIFY_REG(SYSCFG->EXTICR[3],SYSCFG_EXTICR4_EXTI12,SYSCFG_EXTICR4_EXTI12_PB);
    EXTI->RTSR1=(EXTI->RTSR1 & ~(PARK_HS1|PARK_HS2)) | PARK_PG;
    EXTI->FTSR1|=PARK_EXTI;
    EXTI->PR1=PARK_EXTI;
    NVIC_ClearPendingIRQ(EXTI9_5_IRQn);
    NVIC_ClearPendingIRQ(EXTI15_10_IRQn);
    EXTI->IMR1|=PARK_EXTI;
    HAL_GPIO_WritePin(GPIOA,GPIO_PIN_0|GPIO_PIN_1,GPIO_PIN_SET);
    power_sample();
    if (!(GPIOA->IDR & PARK_HS1) || !(GPIOB->IDR & PARK_HS2)) { addon_spi_wake_latch(); }
    __DSB();
    __set_PRIMASK(primask);
}

static void power_unlisten(void)
{
    uint32_t primask=__get_PRIMASK();
    __disable_irq();
    /* EXTI4's NSS handler updates the same IMR1 register. */
    EXTI->IMR1&=~PARK_EXTI;
    EXTI->PR1=PARK_EXTI;
    NVIC_ClearPendingIRQ(EXTI9_5_IRQn);
    NVIC_ClearPendingIRQ(EXTI15_10_IRQn);
    __DSB();
    __set_PRIMASK(primask);
}
#endif

void SysTick_Handler(void)
{
    HAL_IncTick();
}

/* The wake IRQ acknowledges arrival only. The foreground owns all FIFO reads
 * and the independent FIFO-lost/error flags. */
void FDCAN1_IT0_IRQHandler(void) { FDCAN1->IR = FDCAN_IR_RF0N; }
void FDCAN2_IT0_IRQHandler(void) { FDCAN2->IR = FDCAN_IR_RF0N; }
void FDCAN3_IT0_IRQHandler(void) { FDCAN3->IR = FDCAN_IR_RF0N; }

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
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0 | GPIO_PIN_1, GPIO_PIN_SET);
    /* TJA1055 EN first, then STB: 11 -> 10 -> 00, avoiding go-to-sleep 01. */
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_RESET);
}

static void phy_receive(void)
{
    /* TCAN1044A needs STB low for full-speed RX. TJA1055 needs STB=EN=1. */
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_SET);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_SET);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0 | GPIO_PIN_1, GPIO_PIN_RESET);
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
                              .HSEState = RCC_HSE_ON,
                              .PLL = {.PLLState = RCC_PLL_ON, .PLLSource = RCC_PLLSOURCE_HSE,
                                      .PLLM = RCC_PLLM_DIV2, .PLLN = 24, .PLLP = RCC_PLLP_DIV2,
                                      .PLLQ = RCC_PLLQ_DIV2, .PLLR = RCC_PLLR_DIV2}};
    RCC_ClkInitTypeDef clocks = {.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK |
                                    RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2,
                                 .SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK,
                                 .AHBCLKDivider = RCC_SYSCLK_DIV1,
                                 .APB1CLKDivider = RCC_HCLK_DIV1, .APB2CLKDivider = RCC_HCLK_DIV1};
    RCC_PeriphCLKInitTypeDef peripheral = {.PeriphClockSelection = RCC_PERIPHCLK_FDCAN,
                                           .FdcanClockSelection = RCC_FDCANCLKSOURCE_HSE};
    __HAL_RCC_PWR_CLK_ENABLE();
    return HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1) == HAL_OK &&
           HAL_RCC_OscConfig(&osc) == HAL_OK &&
           HAL_RCC_ClockConfig(&clocks, FLASH_LATENCY_4) == HAL_OK &&
           HAL_RCCEx_PeriphCLKConfig(&peripheral) == HAL_OK &&
           HAL_RCC_GetPCLK1Freq() == 96000000U && HAL_RCC_GetPCLK2Freq() == 96000000U;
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
#ifdef HEXCAN_GATEWAY
    const addon_timing_t *t=&timing[i];
    h->Init.NominalPrescaler=1000000U/t->nominal; /* 16 MHz / 16 nominal time quanta */
    h->Init.FrameFormat=t->format==HEXCAN_GW_FORMAT_BRS ? FDCAN_FRAME_FD_BRS :
                        t->format==HEXCAN_GW_FORMAT_FD ? FDCAN_FRAME_FD_NO_BRS : FDCAN_FRAME_CLASSIC;
    if(t->data) {
        const uint32_t tq=16000000U/t->data;
        h->Init.DataPrescaler=1;
        h->Init.DataTimeSeg2=tq/4U;
        h->Init.DataTimeSeg1=tq-h->Init.DataTimeSeg2-1U;
        h->Init.DataSyncJumpWidth=1;
    }
#endif
    bool ready = HAL_FDCAN_Init(h) == HAL_OK &&
#ifdef HEXCAN_GATEWAY
           (!timing[i].data || (HAL_FDCAN_ConfigTxDelayCompensation(h,h->Init.DataTimeSeg1+1U,0)==HAL_OK &&
                                 HAL_FDCAN_EnableTxDelayCompensation(h)==HAL_OK)) &&
#endif
           HAL_FDCAN_ConfigGlobalFilter(h, FDCAN_ACCEPT_IN_RX_FIFO0, FDCAN_ACCEPT_IN_RX_FIFO0,
                                        FDCAN_FILTER_REMOTE, FDCAN_FILTER_REMOTE) == HAL_OK &&
           HAL_FDCAN_Start(h) == HAL_OK;
    /* HAL defaults RX FIFO0 to line 0. Restore its line enable after a reset. */
    if (ready) { h->Instance->ILE |= FDCAN_ILE_EINT0; }
    return ready;
}

#ifdef HEXCAN_GATEWAY
const hexcan_ids_port_t *addon_io_ids(void) { return id_inventory; }

static void observe_rx(unsigned bus, const FDCAN_RxHeaderTypeDef *header)
{
    if (!addon_io_loopback()) {
        hexcan_ids_record(&id_inventory[bus], header->Identifier, header->IdType == FDCAN_EXTENDED_ID, false);
    }
}

static void observe_tx(unsigned bus)
{
    uint32_t key = id_pending_tx[bus];
    if (key && (channel[bus].instance->TXBTO & can[bus].LatestTxFifoQRequest)) {
        hexcan_ids_record(&id_inventory[bus], key & HEXCAN_IDS_ID_MASK, (key & HEXCAN_IDS_EXT) != 0, true);
        id_pending_tx[bus] = 0;
    }
}
#endif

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
#ifdef HEXCAN_GATEWAY
            observe_tx(i);
            id_pending_tx[i] = 0;
            reconfigure_lost[i]+=n;
            if ((gateway_pending&(1U<<i)) && !(can[i].Instance->TXBTO & can[i].LatestTxFifoQRequest)) {
                ++gateway_tx_lost[i];
            }
            gateway_pending&=(uint8_t)~(1U<<i);
#endif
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

static void isolate_at_boot(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    phy_standby();
    gpio(GPIOA, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_8, GPIO_MODE_OUTPUT_PP, 0);
    gpio(GPIOB, GPIO_PIN_10, GPIO_MODE_OUTPUT_PP, 0);
    gpio(GPIOB, GPIO_PIN_7, GPIO_MODE_INPUT, 0);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2, GPIO_PIN_RESET);
    gpio(GPIOB, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2, GPIO_MODE_OUTPUT_PP, 0);
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_6, GPIO_PIN_RESET);
    gpio(GPIOC, GPIO_PIN_6, GPIO_MODE_OUTPUT_PP, 0);
    gpio(GPIOB, GPIO_PIN_11 | GPIO_PIN_12 | GPIO_PIN_13 | GPIO_PIN_15, GPIO_MODE_INPUT, 0);
    addon_io_stop();
    __HAL_RCC_FDCAN_FORCE_RESET();
}

/* SRAM1 survives a system reset. The linker keeps only this diagnostic outside
 * .bss. No TX permissions, queue contents, or session tokens survive startup. */
static volatile struct { uint32_t state, complement; } retained
    __attribute__((section(".noinit.watchdog")));
enum { BOOT_FRESH = 0x57444730, BOOT_RETRY, BOOT_LOCKED };
static bool watchdog_started;
static uint32_t last_feed_ms, last_feed_us;

static bool allow_boot(uint32_t flags)
{
    uint32_t state = retained.state;
    bool valid = (state ^ retained.complement) == UINT32_MAX &&
                 state >= BOOT_FRESH && state <= BOOT_LOCKED;
    if (flags & RCC_CSR_IWDGRSTF) {
        state = valid && state == BOOT_FRESH ? BOOT_RETRY : BOOT_LOCKED;
    } else if ((flags & RCC_CSR_BORRSTF) || ((flags & RCC_CSR_PINRSTF) &&
               !(flags & (RCC_CSR_SFTRSTF | RCC_CSR_WWDGRSTF | RCC_CSR_LPWRRSTF | RCC_CSR_OBLRSTF)))) {
        state = BOOT_FRESH;
    } else if (!valid) {
        state = BOOT_LOCKED;
    }
    retained.state = state;
    retained.complement = ~state;
    __DSB();
    return state != BOOT_LOCKED;
}

bool addon_io_boot_watchdog(void)
{
    isolate_at_boot();
    bool allowed = allow_boot(RCC->CSR);
    __HAL_RCC_CLEAR_RESET_FLAGS();
    if (!allowed) { return false; }
    /* RM0440 IWDG; DS12712 table 45 gives 29.5..34 kHz over the full range.
     * 500 ticks at LSI/16 give 235.3..271.2 ms. The reset-default maximum
     * window permits a refresh at any count. Startup does not depend on HSE. */
    IWDG->KR = 0xCCCCU;
    watchdog_started = true;
    IWDG->KR = 0x5555U;
    IWDG->PR = 2U;
    IWDG->RLR = 499U;
    for (uint32_t tries = 0; tries < 200000U; ++tries) {
        if (!IWDG->SR && IWDG->PR == 2U && IWDG->RLR == 499U) {
            IWDG->KR = 0xAAAAU;
            return true;
        }
    }
    return false;
}

#ifdef HEXCAN_STM_RELEASE
/* 40 real feeds, each gated by SysTick and TIM2, take at least one second. */
static uint8_t healthy_feeds;
bool addon_io_healthy_uid(uint8_t uid[12])
{
    if (!uid || healthy_feeds<40 || !initialized || !watchdog_started) { return false; }
    memcpy(uid,(const void *)UID_BASE,12);
    uint8_t any=0, all=UINT8_MAX;
    for (size_t i=0;i<12;++i) { any|=uid[i]; all&=uid[i]; }
    return any!=0 && all!=UINT8_MAX;
}
#endif

void addon_io_watchdog_progress(void)
{
    uint32_t ms = HAL_GetTick(), us = TIM2->CNT;
    bool responsive=initialized;
#ifdef HEXCAN_PARK_POWER
    responsive=responsive || power_parked || power_waiting;
#endif
    if (responsive && watchdog_started &&
        (uint32_t)(ms - last_feed_ms) >= 25U && (uint32_t)(us - last_feed_us) >= 25000U) {
        last_feed_ms = ms;
        last_feed_us = us;
        IWDG->KR = 0xAAAAU;
#ifdef HEXCAN_STM_RELEASE
        if (initialized && healthy_feeds<40) { ++healthy_feeds; }
#endif
    }
}

static bool quarantine_contained(void)
{
    const uint32_t analog_a = 3UL << (2U * 12U);
    const uint32_t analog_b = (3UL << (2U * 4U)) | (3UL << (2U * 6U));
    const uint32_t phy = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_8;
    return (RCC->APB1RSTR1 & RCC_APB1RSTR1_FDCANRST) &&
           (GPIOA->MODER & analog_a) == analog_a && (GPIOB->MODER & analog_b) == analog_b &&
           (GPIOA->IDR & phy) == (GPIO_PIN_0 | GPIO_PIN_1) && !(GPIOB->IDR & GPIO_PIN_10);
}

void addon_io_quarantine(void)
{
    /* External TXD pullups provide recessive levels with the alternate
     * functions disconnected, independently of a stuck Q or jumper. */
    __HAL_RCC_FDCAN_FORCE_RESET();
    for (;;) {
        /* With the normal software option, a locked boot leaves the watchdog
         * off. If it is already running, supervise this isolated state only. */
        if (quarantine_contained() && (watchdog_started || !(FLASH->OPTR & FLASH_OPTR_IWDG_SW))) {
            IWDG->KR = 0xAAAAU;
        }
    }
}

bool addon_io_start(void)
{
    if (HAL_Init() != HAL_OK || !setup_clocks()) { return false; }
    __HAL_RCC_FDCAN_CLK_ENABLE();
    for (unsigned i = 0; i < CHANNELS; ++i) {
        gpio(channel[i].port, channel[i].rx, GPIO_MODE_AF_PP, channel[i].af);
    }
    peripherals_ready = true;
#ifdef HEXCAN_PARK_POWER
    power_waiting=!power_good();
    if (!power_waiting && !restore_monitor()) { return false; }
#else
    if (!restore_monitor()) { return false; }
#endif
    __HAL_RCC_TIM2_CLK_ENABLE();
    TIM2->PSC = 95U;
    TIM2->ARR = UINT32_MAX;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->CR1 = TIM_CR1_CEN;
    /* Shallow Sleep gates the core only. Keep the active mailbox and CAN
     * receive paths clocked while the core is asleep. */
    __HAL_RCC_DMA1_CLK_SLEEP_ENABLE();
    __HAL_RCC_DMAMUX1_CLK_SLEEP_ENABLE();
    __HAL_RCC_SRAM1_CLK_SLEEP_ENABLE();
    __HAL_RCC_SPI1_CLK_SLEEP_ENABLE();
    __HAL_RCC_TIM2_CLK_SLEEP_ENABLE();
    __HAL_RCC_FDCAN_CLK_SLEEP_ENABLE();
    SCB->SCR &= ~(SCB_SCR_SLEEPDEEP_Msk | SCB_SCR_SLEEPONEXIT_Msk);
    NVIC_SetPriority(FDCAN1_IT0_IRQn, 2U);
    NVIC_SetPriority(FDCAN2_IT0_IRQn, 2U);
    NVIC_SetPriority(FDCAN3_IT0_IRQn, 2U);
    NVIC_EnableIRQ(FDCAN1_IT0_IRQn);
    NVIC_EnableIRQ(FDCAN2_IT0_IRQn);
    NVIC_EnableIRQ(FDCAN3_IT0_IRQn);
#ifdef HEXCAN_PARK_POWER
    NVIC_SetPriority(EXTI9_5_IRQn,2U);
    NVIC_SetPriority(EXTI15_10_IRQn,2U);
    NVIC_EnableIRQ(EXTI9_5_IRQn);
    NVIC_EnableIRQ(EXTI15_10_IRQn);
#endif
    if (!addon_spi_start()) { return false; }
#ifdef HEXCAN_PARK_POWER
    if (power_waiting) { power_listen(); }
#endif
    return true;
}

#ifdef HEXCAN_PARK_POWER
bool addon_io_power_running(void)
{
    return initialized && !power_parked && !power_waiting;
}

void addon_io_power_host_poll(void)
{
    /* A normal snapshot proves the powered Controller is already servicing
     * this slot. The parked Controller only sends power messages. */
    if (addon_io_power_running()) { addon_spi_wake_clear(); }
}

uint8_t addon_io_power_status(void)
{
    return (power_parked ? HEXCAN_POWER_PARKED : 0) |
           (power_good() ? HEXCAN_POWER_GOOD : 0) |
           (!active && gate_matches(0) && (initialized || power_parked) ? HEXCAN_POWER_RO : 0) |
           (addon_spi_wake_pending() ? HEXCAN_POWER_WAKE : 0);
}

bool addon_io_power_park(void)
{
    if (power_parked) { return gate_matches(0); }
    if (!addon_io_power_running() || !power_good() || !addon_io_set_modes(0) || !gate_matches(0)) {
        return false;
    }
    tx_pads(0);
    __HAL_RCC_FDCAN_FORCE_RESET();
    initialized=false;
    power_parked=true;
    /* Both HS receivers enter VIO-only standby. Arm EXTI before asking
     * either power rail or FT transceiver to change state. */
    power_listen();
    /* TJA1055 normal STB/EN=11 clears PWON. Keep 01 above the 50 us
     * maximum go-to-sleep delay, then select 00. */
    HAL_GPIO_WritePin(GPIOB,GPIO_PIN_10,GPIO_PIN_RESET);
    uint32_t began=TIM2->CNT;
    while ((uint32_t)(TIM2->CNT-began)<FT_SLEEP_US) {}
    HAL_GPIO_WritePin(GPIOA,GPIO_PIN_8,GPIO_PIN_RESET);
    return gate_matches(0);
}

bool addon_io_power_resume(void)
{
    if (!power_good() || !gate_matches(0)) { return false; }
    if (addon_io_power_running()) {
        if (active || pending_tx()) { return false; }
        addon_spi_wake_clear();
        return true;
    }
    power_unlisten();
    addon_spi_wake_clear();
    if (!restore_monitor() || !power_good() || !gate_matches(0)) {
        addon_io_stop();
        return false;
    }
    power_parked=power_waiting=false;
    return true;
}
#endif

static bool can_rx_pending(void)
{
    return ((FDCAN1->RXF0S | FDCAN2->RXF0S | FDCAN3->RXF0S) & FDCAN_RXF0S_F0FL) != 0U;
}

void addon_io_idle(void)
{
#ifdef HEXCAN_PARK_POWER
    if (power_parked || power_waiting) {
        uint32_t primask=__get_PRIMASK();
        __disable_irq();
        if (addon_spi_can_idle()) { __DSB(); __WFI(); }
        __set_PRIMASK(primask);
        return;
    }
#endif
    if (!initialized || active || pending_tx() || can_rx_pending()) { return; }

    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    if (addon_spi_can_idle()) {
        /* Enable arrival IRQs only across idle. First clear old arrival flags,
         * then recheck FIFO levels to cover a frame received before that clear. */
        for (unsigned i = 0; i < CHANNELS; ++i) {
            channel[i].instance->IR = FDCAN_IR_RF0N;
            channel[i].instance->IE |= FDCAN_IE_RF0NE;
        }
        __DSB();
        if (!can_rx_pending()) { __WFI(); }
        for (unsigned i = 0; i < CHANNELS; ++i) {
            channel[i].instance->IE &= ~FDCAN_IE_RF0NE;
        }
        __DSB();
    }
    /* Pending NVIC IRQs wake WFI even with PRIMASK set. Run their handlers
     * after removing the wake-only CAN interrupt enables. */
    __set_PRIMASK(primask);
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
    HAL_StatusTypeDef received = HAL_FDCAN_GetRxMessage(h, FDCAN_RX_FIFO0, &header, raw);
#ifdef HEXCAN_GATEWAY
    if (received == HAL_OK) { observe_rx(i, &header); }
#endif
    if (!queue) { return; }
    if (received != HAL_OK || header.FDFormat != FDCAN_CLASSIC_CAN || header.DataLength > 8U) {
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
    if (!initialized) { return; }
    if (queue) {
        uint32_t lost = (uint32_t)queue->dropped + dropped;
        queue->dropped = lost > UINT8_MAX ? UINT8_MAX : (uint8_t)lost;
        dropped = 0;
    }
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
        uint32_t status=channel[i].instance->PSR;
        if (status & FDCAN_PSR_BO) { return false; }
#ifdef HEXCAN_GATEWAY
        if ((active&(1U<<i)) && ((status&FDCAN_PSR_EP) ||
            (channel[i].instance->IR&(FDCAN_FLAG_ARB_PROTOCOL_ERROR|FDCAN_FLAG_DATA_PROTOCOL_ERROR)))) { return false; }
        observe_tx(i);
        if (gateway_pending&(1U<<i)) {
            uint32_t buffer=can[i].LatestTxFifoQRequest;
            if (channel[i].instance->TXBTO & buffer) { gateway_pending &= (uint8_t)~(1U<<i); }
            else if ((channel[i].instance->TXBCF & buffer) ||
                     (uint32_t)(HAL_GetTick()-gateway_tx_start[i])>=TX_PENDING_MS) { return false; }
            /* RM0440 44.4.27: TXBRP may lag TXBAR during a running Tx scan.
             * Until completion, cancellation or deadline the software slot stays occupied. */
        } else if (channel[i].instance->TXBRP && (uint32_t)(HAL_GetTick()-tx_started)>=TX_PENDING_MS) {
            return false;
        }
#endif
    }
#ifdef HEXCAN_GATEWAY
    return true;
#else
    return !pending_tx() || (uint32_t)(HAL_GetTick() - tx_started) < TX_PENDING_MS;
#endif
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
#ifdef HEXCAN_GATEWAY
    observe_tx(r->bus_id);
#endif
    if (submit(r)) {
#ifdef HEXCAN_GATEWAY
        if (!addon_io_loopback()) {
            id_pending_tx[r->bus_id] = r->can_id | HEXCAN_IDS_TX | ((r->flags & 1U) ? HEXCAN_IDS_EXT : 0U);
        }
#endif
        return true;
    }
    (void)restore_monitor();
    return false;
}

bool addon_io_service(void)
{
#ifdef HEXCAN_PARK_POWER
    if (power_parked) {
        power_sample();
        addon_spi_service();
        return true;
    }
    if (!power_good()) {
        if (!power_waiting) {
            addon_io_stop();
            power_waiting=true;
            power_listen();
        }
    } else if (power_waiting) {
        power_sample();
        power_unlisten();
        if (!restore_monitor()) { return false; }
        power_waiting=false;
    }
    if (power_waiting) {
        addon_spi_service();
        return true;
    }
#endif
    if (!initialized) { return false; }
    addon_spi_service();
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



#ifdef HEXCAN_GATEWAY
uint32_t addon_io_gateway_tx_lost(uint8_t bus)
{
    uint32_t n=gateway_tx_lost[bus]; gateway_tx_lost[bus]=0; return n;
}
bool addon_io_gateway_barrier(uint32_t lost[3])
{
    /* Even an already RO port may have queued pre-STOP evidence. The shared
     * peripheral reset empties all three RX and TX FIFOs before rechecking. */
    bool ok=restore_monitor();
    for(unsigned i=0;i<CHANNELS;++i) { lost[i]=reconfigure_lost[i]; reconfigure_lost[i]=0; }
    return ok;
}
bool addon_io_retime(uint8_t bus,const addon_timing_t *t)
{
    if (!initialized || bus>=CHANNELS || !t || (active&(1U<<bus))) { return false; }
    bool rate=bus==2 ? (t->nominal==50000 || t->nominal==100000 || t->nominal==125000) :
                       (t->nominal==125000 || t->nominal==250000 || t->nominal==500000 || t->nominal==1000000);
    if (!rate || t->format>HEXCAN_GW_FORMAT_BRS || (bus==2 && t->format!=HEXCAN_GW_FORMAT_CLASSIC) ||
        (t->format==HEXCAN_GW_FORMAT_BRS ?
         (t->data!=1000000 && t->data!=2000000 && t->data!=4000000) : t->data!=0)) { return false; }
    if (timing[bus].nominal==t->nominal && timing[bus].data==t->data && timing[bus].format==t->format) { return true; }
    FDCAN_HandleTypeDef *h=&can[bus];
    if (HAL_FDCAN_Stop(h)!=HAL_OK) { return false; }
    /* The G4 FIFOs contain three 72-byte elements per controller. HAL GetRxMessage
     * requires BUSY, so clear any remaining hardware get indices directly in INIT. */
    for (unsigned i=0;i<3 && (h->Instance->RXF0S&FDCAN_RXF0S_F0FL);++i) {
        h->Instance->RXF0A=(h->Instance->RXF0S&FDCAN_RXF0S_F0GI)>>FDCAN_RXF0S_F0GI_Pos;
        ++reconfigure_lost[bus];
    }
    if (h->Instance->RXF0S&FDCAN_RXF0S_F0FL) { return false; }
    timing[bus]=*t;
    __HAL_FDCAN_CLEAR_FLAG(h,FDCAN_FLAG_ARB_PROTOCOL_ERROR|FDCAN_FLAG_DATA_PROTOCOL_ERROR);
    return setup_can(bus,false);
}

bool addon_io_gateway_receive(uint8_t bus,hexcan_gw_frame_t *f,uint32_t *lost,bool *error)
{
    if (!initialized || bus>=CHANNELS || !f || !lost || !error) { return false; }
    uint32_t tick=TIM2->CNT;
    elapsed_us+=(uint32_t)(tick-last_tick); last_tick=tick;
    FDCAN_HandleTypeDef *h=&can[bus];
    *lost=reconfigure_lost[bus]; reconfigure_lost[bus]=0;
    uint32_t ir=h->Instance->IR;
    const uint32_t errors=FDCAN_FLAG_ARB_PROTOCOL_ERROR|FDCAN_FLAG_DATA_PROTOCOL_ERROR;
    *error=(ir&errors)!=0;
    if(ir&FDCAN_FLAG_RX_FIFO0_MESSAGE_LOST) { ++*lost; }
    __HAL_FDCAN_CLEAR_FLAG(h,ir&(errors|FDCAN_FLAG_RX_FIFO0_MESSAGE_LOST));
    if (!HAL_FDCAN_GetRxFifoFillLevel(h,FDCAN_RX_FIFO0)) { return false; }
    FDCAN_RxHeaderTypeDef header;
    *f=(hexcan_gw_frame_t){.port=bus,.time_us=elapsed_us,
        .origin=addon_io_loopback() ? HEXCAN_GW_ECHO : HEXCAN_GW_RAW};
    HAL_StatusTypeDef received = HAL_FDCAN_GetRxMessage(h,FDCAN_RX_FIFO0,&header,f->data);
    if (received == HAL_OK) { observe_rx(bus, &header); }
    if (received != HAL_OK || header.DataLength>15) {
        ++*lost; return false;
    }
    f->id=header.Identifier;
    f->flags=(header.IdType==FDCAN_EXTENDED_ID ? HEXCAN_GW_IDE : 0U) |
             (header.RxFrameType==FDCAN_REMOTE_FRAME ? HEXCAN_GW_RTR : 0U) |
             (header.FDFormat==FDCAN_FD_CAN ? HEXCAN_GW_FD : 0U) |
             (header.BitRateSwitch==FDCAN_BRS_ON ? HEXCAN_GW_BRS : 0U) |
             (header.FDFormat==FDCAN_FD_CAN && header.ErrorStateIndicator==FDCAN_ESI_PASSIVE ? HEXCAN_GW_ESI : 0U);
    f->len=dlc_length[header.DataLength];
    if (header.RxFrameType==FDCAN_REMOTE_FRAME) { memset(f->data,0,sizeof(f->data)); }
    if (!hexcan_gw_frame_valid(f)) { ++*lost; return false; }
    return true;
}

uint8_t addon_io_gateway_send(uint8_t bus,const hexcan_gw_frame_t *f)
{
    if (!initialized || bus>=CHANNELS || !hexcan_gw_frame_valid(f) || !(active&(1U<<bus)) ||
        ((f->flags&HEXCAN_GW_FD) && timing[bus].format==HEXCAN_GW_FORMAT_CLASSIC) ||
        ((f->flags&HEXCAN_GW_BRS) && !timing[bus].data)) { return HEXCAN_GW_REFUSED; }
    uint8_t physical=addon_io_loopback() ? 0 : active;
    if (!gate_matches(physical) || !tx_healthy()) { (void)restore_monitor(); return HEXCAN_GW_FAILED; }
    latch(physical);
    if (!gate_matches(physical)) { (void)restore_monitor(); return HEXCAN_GW_FAILED; }
    if ((gateway_pending&(1U<<bus)) || can[bus].Instance->TXBRP) { return HEXCAN_GW_BUSY; }
    uint8_t dlc=0;
    while(dlc<15 && dlc_length[dlc]<f->len) { ++dlc; }
    FDCAN_TxHeaderTypeDef h={.Identifier=f->id,.IdType=f->flags&HEXCAN_GW_IDE ? FDCAN_EXTENDED_ID : FDCAN_STANDARD_ID,
        .TxFrameType=f->flags&HEXCAN_GW_RTR ? FDCAN_REMOTE_FRAME : FDCAN_DATA_FRAME,
        .FDFormat=f->flags&HEXCAN_GW_FD ? FDCAN_FD_CAN : FDCAN_CLASSIC_CAN,
        .BitRateSwitch=f->flags&HEXCAN_GW_BRS ? FDCAN_BRS_ON : FDCAN_BRS_OFF,
        .ErrorStateIndicator=f->flags&HEXCAN_GW_ESI ? FDCAN_ESI_PASSIVE : FDCAN_ESI_ACTIVE,.DataLength=dlc};
    gateway_tx_start[bus]=HAL_GetTick();
    if (HAL_FDCAN_AddMessageToTxFifoQ(&can[bus],&h,f->data)==HAL_OK) {
        gateway_pending|=(uint8_t)(1U<<bus);
        if (!addon_io_loopback()) {
            id_pending_tx[bus] = f->id | HEXCAN_IDS_TX | ((f->flags & HEXCAN_GW_IDE) ? HEXCAN_IDS_EXT : 0U);
        }
        return HEXCAN_GW_QUEUED;
    }
    (void)restore_monitor(); return HEXCAN_GW_FAILED;
}
#endif

/* Fill unused SRAM below the live MSP before interrupts/peripherals start. */
extern uint32_t end, _estack;
static uintptr_t mark_limit;

void addon_io_stack_mark(void)
{
    uintptr_t top = __get_MSP() - 128U;
    if (top > (uintptr_t)&_estack || top <= (uintptr_t)&end) { return; }
    for (uintptr_t p = (uintptr_t)&end; p < top; p += 4) {
        *(volatile uint32_t *)p = UINT32_C(0xA55AA55A) ^ (uint32_t)p;
    }
    mark_limit = top;
}

uint32_t addon_io_stack_free(void)
{
    uintptr_t p = (uintptr_t)&end;
    while (p < mark_limit && *(volatile uint32_t *)p == (UINT32_C(0xA55AA55A) ^ (uint32_t)p)) {
        p += 4;
    }
    mark_limit = p;
    return (uint32_t)(p - (uintptr_t)&end);
}
