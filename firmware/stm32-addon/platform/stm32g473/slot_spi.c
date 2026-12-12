/* SPI1 slave owns DMA1 channels 1/2. A rising hardware NSS delimits a single
 * full-duplex exchange. Only the foreground parses and publishes packets. */
#include "slot_spi.h"
#include "addon_io.h"
#include "hexcan_spi_mailbox.h"
#include "stm32g4xx_hal.h"
#include "stm32g4xx_hal_dma.h"

static uint8_t rx_block[HEXCAN_SPI_BLOCK], tx_block[HEXCAN_SPI_BLOCK];
static uint8_t response[HEXCAN_SPI_PAYLOAD];
static const uint8_t *request;
static size_t unread, response_size;
static bool armed, low_seen, interrupted, delimiter, idle_checked;
static volatile bool ended;
static volatile uint32_t ended_at;
static uint32_t low_since, idle_checked_at;
#ifdef HEXCAN_PARK_POWER
static volatile bool wake_pending;

void addon_spi_wake_latch(void)
{
    wake_pending=true;
    GPIOC->BSRR=(uint32_t)GPIO_PIN_4 << 16U;
}

void addon_spi_wake_clear(void)
{
    /* Called after the wake EXTI sources are masked. The next arm/EXTI
     * publishes the actual response state; it owns release of PC4. */
    wake_pending=false;
}

bool addon_spi_wake_pending(void) { return wake_pending; }
#endif

static void drive_irq(bool response_ready)
{
#ifdef HEXCAN_PARK_POWER
    /* Serialize writes from foreground, NSS EXTI and the wake EXTI handlers. */
    uint32_t primask=__get_PRIMASK();
    __disable_irq();
    response_ready=response_ready || wake_pending;
#endif
    GPIOC->BSRR=response_ready ? ((uint32_t)GPIO_PIN_4 << 16U) : GPIO_PIN_4;
#ifdef HEXCAN_PARK_POWER
    __set_PRIMASK(primask);
#endif
}

static bool deselected(void)
{
    return (GPIOA->IDR & GPIO_PIN_4) != 0;
}

/* Mask after the first rising edge. Extra clocks cannot concatenate a short
 * request with the next one; another rising edge is retained in EXTI->PR1. */
void EXTI4_IRQHandler(void)
{
    EXTI->IMR1 &= ~EXTI_IMR1_IM4;
    EXTI->PR1 = EXTI_PR1_PIF4;
    DMA1_Channel1->CCR &= ~DMA_CCR_EN;
    DMA1_Channel2->CCR &= ~DMA_CCR_EN;
    drive_irq(false);
    __DSB();
    ended_at = TIM2->CNT;
    ended = true;
}

static void link_fault(void)
{
    drive_irq(false);
    interrupted = true;
    unread = 0;
    response_size = 0;
}

/* Prepare the complete TX image while NSS is high. SPI1 peripheral reset
 * removes any stale TX FIFO bytes, including a previous partial exchange. */
static void arm(void)
{
    if (!deselected()) { return; }
    if (!hexcan_spi_pack(tx_block, response, response_size)) {
        link_fault();
        return;
    }
    __HAL_RCC_SPI1_FORCE_RESET();
    __HAL_RCC_SPI1_RELEASE_RESET();
    DMA1_Channel1->CCR = 0;
    DMA1_Channel2->CCR = 0;
    DMA1->IFCR = DMA_IFCR_CGIF1 | DMA_IFCR_CGIF2;
    DMA1_Channel1->CMAR = (uint32_t)(uintptr_t)rx_block;
    DMA1_Channel2->CMAR = (uint32_t)(uintptr_t)tx_block;
    DMA1_Channel1->CNDTR = HEXCAN_SPI_BLOCK;
    DMA1_Channel2->CNDTR = HEXCAN_SPI_BLOCK;
    SPI1->CR2 = (7U << SPI_CR2_DS_Pos) | SPI_CR2_FRXTH | SPI_CR2_RXDMAEN | SPI_CR2_TXDMAEN;
    EXTI->PR1 = EXTI_PR1_PIF4;
    NVIC_ClearPendingIRQ(EXTI4_IRQn);
    ended = false;
    __DMB();
    DMA1_Channel1->CCR = DMA_CCR_PL | DMA_CCR_MINC | DMA_CCR_EN;
    DMA1_Channel2->CCR = DMA_CCR_PL_1 | DMA_CCR_MINC | DMA_CCR_DIR | DMA_CCR_EN;
    SPI1->CR1 = SPI_CR1_SPE;  /* Hardware NSS, slave, full duplex, mode 0, MSB first. */
    armed = true;
    low_seen = false;
    if (!deselected() || (EXTI->PR1 & EXTI_PR1_PIF4)) {
        /* A select overlapped setup. Never accept a suffix as a new request. */
        link_fault();
        DMA1_Channel1->CCR &= ~DMA_CCR_EN;
        DMA1_Channel2->CCR &= ~DMA_CCR_EN;
        armed = false;
        return;
    }
    /* PC4 active-low indicates a complete response armed in DMA. */
    drive_irq(response_size != 0);
    EXTI->IMR1 |= EXTI_IMR1_IM4;
}

bool addon_spi_start(void)
{
    __HAL_RCC_DMA1_CLK_ENABLE();
    __HAL_RCC_DMAMUX1_CLK_ENABLE();
    __HAL_RCC_SPI1_CLK_ENABLE();
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    GPIOC->BSRR = GPIO_PIN_4;
    GPIO_InitTypeDef irq = {.Pin=GPIO_PIN_4, .Mode=GPIO_MODE_OUTPUT_OD,
                                  .Pull=GPIO_NOPULL, .Speed=GPIO_SPEED_FREQ_LOW};
    HAL_GPIO_Init(GPIOC, &irq);
    GPIO_InitTypeDef pins = {.Pin = GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_7,
        .Mode = GPIO_MODE_AF_PP, .Pull = GPIO_NOPULL, .Speed = GPIO_SPEED_FREQ_VERY_HIGH,
        .Alternate = GPIO_AF5_SPI1};
    HAL_GPIO_Init(GPIOA, &pins);
    DMA1_Channel1->CPAR = DMA1_Channel2->CPAR = (uint32_t)(uintptr_t)&SPI1->DR;
    DMAMUX1_Channel0->CCR = DMA_REQUEST_SPI1_RX;
    DMAMUX1_Channel1->CCR = DMA_REQUEST_SPI1_TX;
    SYSCFG->EXTICR[1] &= ~SYSCFG_EXTICR2_EXTI4;  /* PA4, electrical NSS. */
    EXTI->IMR1 &= ~EXTI_IMR1_IM4;
    EXTI->FTSR1 &= ~EXTI_FTSR1_FT4;
    EXTI->RTSR1 |= EXTI_RTSR1_RT4;
    NVIC_SetPriority(EXTI4_IRQn, 1U);
    NVIC_EnableIRQ(EXTI4_IRQn);
    arm();
    /* A host holding NSS active at power-on cannot prevent safe CAN bring-up. */
    return true;
}

void addon_spi_service(void)
{
    if (armed && ended) {
        __DMB();
        armed = false;
        bool exact = deselected() && !(EXTI->PR1 & EXTI_PR1_PIF4) &&
            (!low_seen || (uint32_t)(ended_at - low_since) < 5000U) &&
            DMA1_Channel1->CNDTR == 0 && DMA1_Channel2->CNDTR == 0 &&
            !(DMA1->ISR & (DMA_ISR_TEIF1 | DMA_ISR_TEIF2)) &&
            !(SPI1->SR & (SPI_SR_OVR | SPI_SR_MODF | SPI_SR_FRLVL));
        response_size = 0;
        if (!exact || !hexcan_spi_unpack(rx_block, &request, &unread)) { link_fault(); }
    }
    if (armed && !ended && !deselected()) {
        if (!low_seen) {
            /* Bound NSS falling while asleep by the last idle check, so
             * entering Sleep never extends the stalled transfer deadline. */
            low_since = idle_checked ? idle_checked_at : TIM2->CNT;
            low_seen = true;
        }
        if (!interrupted && (uint32_t)(TIM2->CNT - low_since) >= 5000U) {
            /* A stalled transaction revokes TX promptly. Drop even a valid
             * suffix when the host eventually releases NSS. */
            EXTI->IMR1 &= ~EXTI_IMR1_IM4;
            DMA1_Channel1->CCR &= ~DMA_CCR_EN;
            DMA1_Channel2->CCR &= ~DMA_CCR_EN;
            armed = false;
            link_fault();
        }
    }
    idle_checked = false;
    if (!armed && !unread && !interrupted && !delimiter) { arm(); }
}

int32_t addon_io_read(void)
{
    /* Tell the existing COBS stream consumer where continuity was lost and
     * immediately establish a delimiter before accepting a fresh mailbox. */
    if (interrupted) { interrupted = false; delimiter = true; return -2; }
    if (delimiter) { delimiter = false; return 0; }
    if (!unread) { return -1; }
    --unread;
    return *request++;
}

bool addon_io_write(uint8_t byte)
{
    if (armed || response_size >= sizeof(response)) { return false; }
    response[response_size++] = byte;
    return true;
}

bool addon_spi_can_idle(void)
{
    uint32_t now = TIM2->CNT;
    idle_checked = armed && !ended && !unread && !interrupted && !delimiter &&
                   deselected() && !(EXTI->PR1 & EXTI_PR1_PIF4);
    if (idle_checked) { idle_checked_at = now; }
    return idle_checked;
}
