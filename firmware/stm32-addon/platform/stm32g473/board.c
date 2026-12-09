#include "addon_io.h"
#include "stm32g4xx_hal.h"
#include <string.h>

static FDCAN_HandleTypeDef can;
static uint32_t last_tick;
static uint64_t elapsed_us;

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

void addon_io_stop(void)
{
    /* GPIOA clock is enabled before any path can expose the receiver. */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);
    gpio(GPIOA, GPIO_PIN_4, GPIO_MODE_OUTPUT_PP, 0);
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

static bool setup_can(void)
{
    __HAL_RCC_FDCAN_CLK_ENABLE();
    gpio(GPIOA, GPIO_PIN_11, GPIO_MODE_AF_PP, GPIO_AF9_FDCAN1);
    /* PA12 never becomes a CAN output in either build. */
    can.Instance = FDCAN1;
    can.Init = (FDCAN_InitTypeDef){
        .ClockDivider = FDCAN_CLOCK_DIV1, .FrameFormat = FDCAN_FRAME_CLASSIC,
        .Mode = addon_io_loopback() ? FDCAN_MODE_INTERNAL_LOOPBACK : FDCAN_MODE_BUS_MONITORING,
        .AutoRetransmission = DISABLE, .TransmitPause = DISABLE,
        .ProtocolException = DISABLE, .NominalPrescaler = 2, .NominalSyncJumpWidth = 1,
        .NominalTimeSeg1 = 13, .NominalTimeSeg2 = 2, .DataPrescaler = 2,
        .DataSyncJumpWidth = 1, .DataTimeSeg1 = 13, .DataTimeSeg2 = 2,
        .StdFiltersNbr = 0, .ExtFiltersNbr = 0, .TxFifoQueueMode = FDCAN_TX_FIFO_OPERATION};
    return HAL_FDCAN_Init(&can) == HAL_OK &&
           HAL_FDCAN_ConfigGlobalFilter(&can, FDCAN_ACCEPT_IN_RX_FIFO0, FDCAN_ACCEPT_IN_RX_FIFO0,
                                        FDCAN_FILTER_REMOTE, FDCAN_FILTER_REMOTE) == HAL_OK &&
           HAL_FDCAN_Start(&can) == HAL_OK;
}

bool addon_io_start(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    addon_io_stop();
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2, GPIO_PIN_RESET);
    gpio(GPIOB, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2, GPIO_MODE_OUTPUT_PP, 0);
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_6, GPIO_PIN_RESET);
    gpio(GPIOC, GPIO_PIN_6, GPIO_MODE_OUTPUT_PP, 0);
    gpio(GPIOA, GPIO_PIN_12, GPIO_MODE_ANALOG, 0);
    gpio(GPIOB, GPIO_PIN_13, GPIO_MODE_INPUT, 0);
    if (HAL_Init() != HAL_OK || !setup_clocks() || !setup_can()) { return false; }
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
    if (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_13) != GPIO_PIN_RESET) { return false; }
    if (!addon_io_loopback()) { HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET); }
    return true;
}

void addon_io_capture(hexcan_slot_queue_t *queue)
{
    uint32_t now = TIM2->CNT;
    elapsed_us += (uint32_t)(now - last_tick);
    last_tick = now;
    if (__HAL_FDCAN_GET_FLAG(&can, FDCAN_FLAG_RX_FIFO0_MESSAGE_LOST)) {
        __HAL_FDCAN_CLEAR_FLAG(&can, FDCAN_FLAG_RX_FIFO0_MESSAGE_LOST);
        hexcan_slot_lost(queue);
    }
    if (!HAL_FDCAN_GetRxFifoFillLevel(&can, FDCAN_RX_FIFO0)) { return; }
    FDCAN_RxHeaderTypeDef header;
    uint8_t raw[64];
    if (HAL_FDCAN_GetRxMessage(&can, FDCAN_RX_FIFO0, &header, raw) != HAL_OK ||
        header.FDFormat != FDCAN_CLASSIC_CAN || header.DataLength > 8U) {
        hexcan_slot_lost(queue);
        return;
    }
    hexcan_slot_sample_t sample = {.time_us = elapsed_us};
    sample.record.can_id = header.Identifier;
    sample.record.flags = (header.IdType == FDCAN_EXTENDED_ID ? 1U : 0U) |
                          (header.RxFrameType == FDCAN_REMOTE_FRAME ? 2U : 0U);
    sample.record.dlc = (uint8_t)header.DataLength;
    if (header.RxFrameType == FDCAN_DATA_FRAME) { memcpy(sample.record.data, raw, header.DataLength); }
    (void)hexcan_slot_capture(queue, &sample); /* Queue counts overflow. */
}

bool addon_io_service(void)
{
    if (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_13) != GPIO_PIN_RESET ||
        (FDCAN1->PSR & FDCAN_PSR_BO) != 0U) { return false; }
#if HEXCAN_INTERNAL_LOOPBACK
    static uint32_t last_ms;
    uint32_t now = HAL_GetTick();
    if ((uint32_t)(now - last_ms) >= 100U) {
        last_ms = now;
        FDCAN_TxHeaderTypeDef header = {.Identifier = 0x321U, .IdType = FDCAN_STANDARD_ID,
            .TxFrameType = FDCAN_DATA_FRAME, .DataLength = FDCAN_DLC_BYTES_4,
            .FDFormat = FDCAN_CLASSIC_CAN, .BitRateSwitch = FDCAN_BRS_OFF};
        uint8_t data[4] = {'H','X','L','B'};
        return HAL_FDCAN_AddMessageToTxFifoQ(&can, &header, data) == HAL_OK;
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
