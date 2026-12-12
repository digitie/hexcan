"""Run the SPI1 foreground/ISR against an MMIO model (C11 compiler, no Cube needed)."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
MODEL = r"""
#include "hexcan_spi_mailbox.h"
#include <assert.h>
#include <stdio.h>
struct peripheral { uint32_t BSRR, IDR, CCR, CNDTR, CMAR, CPAR, CR1, CR2, SR, DR, ISR, IFCR,
                      IMR1, PR1, RTSR1, FTSR1, EXTICR[4], CNT; };
static struct peripheral gpio, irq_gpio, exti, dma, rx, tx, spi, timer, mux[2], sys;
#define GPIOA (&gpio)
#define GPIOC (&irq_gpio)
#define EXTI (&exti)
#define DMA1 (&dma)
#define DMA1_Channel1 (&rx)
#define DMA1_Channel2 (&tx)
#define SPI1 (&spi)
#define TIM2 (&timer)
#define DMAMUX1_Channel0 (&mux[0])
#define DMAMUX1_Channel1 (&mux[1])
#define SYSCFG (&sys)
enum { GPIO_PIN_4=16, GPIO_PIN_5=32, GPIO_PIN_6=64, GPIO_PIN_7=128,
  EXTI_IMR1_IM4=16, EXTI_PR1_PIF4=16, EXTI_RTSR1_RT4=16, EXTI_FTSR1_FT4=16,
  DMA_CCR_EN=1, DMA_CCR_PL=12, DMA_CCR_PL_1=8, DMA_CCR_MINC=16, DMA_CCR_DIR=32,
  DMA_IFCR_CGIF1=1, DMA_IFCR_CGIF2=16, DMA_ISR_TEIF1=8, DMA_ISR_TEIF2=128,
  SPI_SR_OVR=1, SPI_SR_MODF=2, SPI_SR_FRLVL=12, SPI_CR2_DS_Pos=8, SPI_CR2_FRXTH=16,
  SPI_CR2_RXDMAEN=1, SPI_CR2_TXDMAEN=2, SPI_CR1_SPE=64, GPIO_MODE_AF_PP=2,
  GPIO_MODE_OUTPUT_OD=3, GPIO_SPEED_FREQ_LOW=0,
  GPIO_NOPULL=0, GPIO_SPEED_FREQ_VERY_HIGH=3, GPIO_AF5_SPI1=5, EXTI4_IRQn=10,
  DMA_REQUEST_SPI1_RX=10, DMA_REQUEST_SPI1_TX=11, SYSCFG_EXTICR2_EXTI4=15 };
typedef struct {uint32_t Pin,Mode,Pull,Speed,Alternate;} GPIO_InitTypeDef;
#define __DMB() ((void)0)
#define __DSB() ((void)0)
static uint32_t primask;
static uint32_t __get_PRIMASK(void) { return primask; }
static void __disable_irq(void) { primask=1; }
static void __set_PRIMASK(uint32_t saved) { primask=saved; }
#define __HAL_RCC_SPI1_FORCE_RESET() memset(&spi,0,sizeof(spi))
#define __HAL_RCC_SPI1_RELEASE_RESET() ((void)0)
#define __HAL_RCC_DMA1_CLK_ENABLE() ((void)0)
#define __HAL_RCC_DMAMUX1_CLK_ENABLE() ((void)0)
#define __HAL_RCC_SPI1_CLK_ENABLE() ((void)0)
#define __HAL_RCC_SYSCFG_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOC_CLK_ENABLE() ((void)0)
#define NVIC_ClearPendingIRQ(i) ((void)(i))
#define NVIC_EnableIRQ(i) ((void)(i))
#define NVIC_SetPriority(i,p) ((void)(i),(void)(p))
static void HAL_GPIO_Init(struct peripheral *bank,const GPIO_InitTypeDef *pins) {
    if (bank == GPIOC) {
        assert(pins->Pin == GPIO_PIN_4 && pins->Mode == GPIO_MODE_OUTPUT_OD && !pins->Pull);
        assert(irq_gpio.BSRR == GPIO_PIN_4);
        return;
    }
    assert(bank==GPIOA && pins->Pin==240 && pins->Mode==2 && !pins->Pull &&
           pins->Speed==3 && pins->Alternate==5);
}
"""
CASES = r"""
static const uint8_t packet[]={2,0x5a,0};
static void transfer(unsigned remaining, unsigned sr, unsigned flags, bool second_edge) {
    assert(armed && (exti.IMR1 & EXTI_IMR1_IM4));
    gpio.IDR=GPIO_PIN_4;
    rx.CNDTR=tx.CNDTR=remaining; spi.SR=sr; dma.ISR=flags;
    exti.PR1=EXTI_PR1_PIF4; EXTI4_IRQHandler();
    assert(!((tx.CCR|rx.CCR)&DMA_CCR_EN));
    assert(irq_gpio.BSRR == (addon_spi_wake_pending() ? (GPIO_PIN_4 << 16U) : GPIO_PIN_4));
    assert(!addon_spi_can_idle()); /* Foreground still has a completed transaction. */
    if(second_edge) {exti.PR1=EXTI_PR1_PIF4;}
    addon_spi_service();
}
static void accept_fault(void) {
    assert(!armed && addon_io_read()==-2 && addon_io_read()==0 && addon_io_read()==-1);
    addon_spi_service(); assert(armed);
}
int main(void) {
    assert(addon_spi_start() && !armed); /* selected during startup */
    assert(!addon_spi_can_idle());
    gpio.IDR=GPIO_PIN_4;
    addon_spi_service(); assert(armed && mux[0].CCR==10 && mux[1].CCR==11);
    assert(addon_spi_can_idle());
    assert(rx.CNDTR==520 && tx.CNDTR==520 && spi.CR1==SPI_CR1_SPE);
    const uint8_t *out; size_t n;
    assert(hexcan_spi_unpack(tx_block,&out,&n) && n==0);
    assert(hexcan_spi_pack(rx_block,packet,sizeof(packet)));
    transfer(0,0,0,false); assert(!armed);
    assert(!addon_spi_can_idle()); /* Unread mailbox input. */
    assert(addon_io_read()==2); addon_spi_service(); assert(!armed);
    assert(addon_io_read()==0x5a && addon_io_read()==0 && addon_io_read()==-1);
    for(size_t i=0;i<sizeof(packet);++i) {assert(addon_io_write(packet[i]));}
    assert(!addon_spi_can_idle()); /* Response still needs to be armed. */
    addon_spi_service(); assert(armed);
    assert(hexcan_spi_unpack(tx_block,&out,&n) && n==sizeof(packet) && !memcmp(out,packet,n));
    assert(irq_gpio.BSRR == (GPIO_PIN_4 << 16U));
    assert(addon_spi_can_idle()); /* Armed response can be clocked during WFI. */
    addon_spi_wake_latch();
    assert(hexcan_spi_pack(rx_block,NULL,0)); transfer(0,0,0,false);
    assert(armed && hexcan_spi_unpack(tx_block,&out,&n) && !n);
    assert(addon_spi_wake_pending() && irq_gpio.BSRR==(GPIO_PIN_4<<16U));
    addon_spi_wake_clear();
    transfer(0,0,0,false);
    assert(!addon_spi_wake_pending() && irq_gpio.BSRR==GPIO_PIN_4);
    assert(hexcan_spi_pack(rx_block,packet,sizeof(packet)));
    transfer(1,0,0,false); accept_fault(); /* 519 bytes */
    transfer(0,SPI_SR_FRLVL,0,false); accept_fault(); /* 521 bytes */
    transfer(0,SPI_SR_OVR,0,false); accept_fault();
    transfer(0,0,DMA_ISR_TEIF1,false); accept_fault();
    transfer(0,0,DMA_ISR_TEIF2,false); accept_fault();
    transfer(0,0,0,true); accept_fault();
    rx_block[0]^=1; transfer(0,0,0,false); accept_fault();
    assert(hexcan_spi_pack(rx_block,packet,sizeof(packet)));
    gpio.IDR=0; timer.CNT=UINT32_MAX-100; addon_spi_service(); timer.CNT+=5000;
    transfer(0,0,0,false); accept_fault(); /* end before next foreground pass */
    gpio.IDR=0; addon_spi_service(); timer.CNT+=5000; addon_spi_service();
    assert(!armed && irq_gpio.BSRR == GPIO_PIN_4 && addon_io_read()==-2 && addon_io_read()==0);
    addon_spi_service(); assert(!armed);
    gpio.IDR=GPIO_PIN_4; addon_spi_service(); assert(armed);
    timer.CNT=20000;
    assert(addon_spi_can_idle());
    gpio.IDR=0; timer.CNT+=900; addon_spi_service(); /* Low first noticed after sleep. */
    timer.CNT+=4100; addon_spi_service();
    assert(!armed && addon_io_read()==-2 && addon_io_read()==0);
    puts("SPI1 NSS/DMA request/reply pipeline, short/extra/lost edges, faults and held NSS passed");
}
"""
source = (ROOT / "platform/stm32g473/slot_spi.c").read_text(encoding="utf-8")
source = "\n".join(line for line in source.splitlines() if not line.startswith("#include"))
# These two registers use write-one-to-clear semantics, unlike plain host memory.
source = source.replace("EXTI->PR1 = EXTI_PR1_PIF4;", "EXTI->PR1 &= ~EXTI_PR1_PIF4;")
source = source.replace("DMA1->IFCR = DMA_IFCR_CGIF1 | DMA_IFCR_CGIF2;", "DMA1->ISR=0;")
with tempfile.TemporaryDirectory() as temp:
    model = Path(temp) / "model.c"
    model.write_text(MODEL + source + CASES, encoding="utf-8")
    test = Path(temp) / "test"
    subprocess.run([os.environ.get("CC","cc"), "-std=c11", "-Wall", "-Wextra", "-Werror", "-DHEXCAN_PARK_POWER",
                    "-I", str(ROOT.parent / "components/hexcan_slot/include"),
                    str(model), "-o", str(test)], check=True)
    subprocess.run([str(test)], check=True)
