"""Compile the actual STM32 watchdog paths with register-boundary test doubles."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from test_board_gates import target_functions


MODEL = r"""
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define HEXCAN_STM_RELEASE 6U
static uint8_t healthy_feeds, uid_data[12];
#define UID_BASE uid_data
enum { RCC_CSR_IWDGRSTF=1, RCC_CSR_BORRSTF=2, RCC_CSR_PINRSTF=4,
       RCC_CSR_SFTRSTF=8, RCC_CSR_WWDGRSTF=16, RCC_CSR_LPWRRSTF=32,
       RCC_CSR_OBLRSTF=64, RCC_APB1RSTR1_FDCANRST=8 };
enum { GPIO_PIN_0=1, GPIO_PIN_1=2, GPIO_PIN_8=256, GPIO_PIN_10=1024 };
enum { BOOT_FRESH=0x57444730, BOOT_RETRY, BOOT_LOCKED };
static struct { uint32_t state, complement; } retained;
static struct { volatile uint32_t KR, PR, RLR, SR; } watchdog;
static struct { uint32_t CSR, APB1RSTR1; } rcc;
static struct { uint32_t MODER, IDR; } pins[2];
static struct { uint32_t CNT; } timer;
#define IWDG (&watchdog)
#define TIM2 (&timer)
#define RCC (&rcc)
#define GPIOA (&pins[0])
#define GPIOB (&pins[1])
#define __DSB() ((void)0)
static uint32_t ms, isolated, last_feed_ms, last_feed_us;
static bool initialized, watchdog_started;
static uint32_t HAL_GetTick(void) { return ms; }
static void isolate_at_boot(void) { isolated++; }
#define __HAL_RCC_CLEAR_RESET_FLAGS() do { assert(isolated); rcc.CSR=0; } while(0)
"""
CASES = r"""
static bool boot(uint32_t cause) {
    rcc.CSR=cause; watchdog.KR=0; watchdog_started=false; isolated=0;
    bool ok=addon_io_boot_watchdog();
    assert(isolated==1 && !rcc.CSR);
    return ok;
}
int main(void) {
    /* Empty SRAM on power-on; combined PIN flag is expected on internal resets. */
    assert(boot(RCC_CSR_BORRSTF|RCC_CSR_PINRSTF));
    assert(watchdog_started && watchdog.KR==0xAAAA && watchdog.PR==2 && watchdog.RLR==499);
    assert(boot(RCC_CSR_IWDGRSTF|RCC_CSR_PINRSTF));
    assert(boot(RCC_CSR_SFTRSTF|RCC_CSR_PINRSTF)); /* no new retry budget */
    assert(!boot(RCC_CSR_IWDGRSTF|RCC_CSR_PINRSTF));
    for (unsigned i=0; i<10; ++i) {
        assert(!boot(RCC_CSR_IWDGRSTF|RCC_CSR_PINRSTF));
        assert(!watchdog_started && !watchdog.KR);
    }
    assert(!boot(RCC_CSR_SFTRSTF|RCC_CSR_PINRSTF));
    assert(!boot(RCC_CSR_WWDGRSTF|RCC_CSR_PINRSTF));
    assert(boot(RCC_CSR_PINRSTF));
    retained.complement^=1;
    assert(!boot(RCC_CSR_IWDGRSTF));
    assert(boot(RCC_CSR_BORRSTF));
    watchdog.SR=1; assert(!boot(RCC_CSR_PINRSTF)); assert(watchdog.KR!=0xAAAA);
    watchdog.SR=0; assert(boot(RCC_CSR_PINRSTF));

    watchdog.KR=0; initialized=false; ms=25; timer.CNT=25000;
    addon_io_watchdog_progress(); assert(!watchdog.KR);
    initialized=true; ms=24;
    addon_io_watchdog_progress(); assert(!watchdog.KR);
    ms=25; timer.CNT=24999;
    addon_io_watchdog_progress(); assert(!watchdog.KR);
    timer.CNT=25000; addon_io_watchdog_progress(); assert(watchdog.KR==0xAAAA);
    watchdog.KR=0; ms+=1000; /* timer halted while main/SysTick keep running */
    addon_io_watchdog_progress(); assert(!watchdog.KR);
    ms=25; timer.CNT+=1000000;
    addon_io_watchdog_progress(); assert(!watchdog.KR);
    last_feed_ms=UINT32_MAX-10; last_feed_us=UINT32_MAX-10000;
    ms=20; timer.CNT=16000;
    addon_io_watchdog_progress(); assert(watchdog.KR==0xAAAA);

    uint8_t uid[12]={0}; healthy_feeds=0;
    for (unsigned k=0;k<39;k++) {
        assert(!addon_io_healthy_uid(uid)); ms+=25; timer.CNT+=25000; addon_io_watchdog_progress();
    }
    for (unsigned k=0;k<100;k++) { ++ms; addon_io_watchdog_progress(); }
    assert(healthy_feeds==39 && !addon_io_healthy_uid(uid)); /* stopped TIM2 */
    timer.CNT+=25000; addon_io_watchdog_progress(); assert(healthy_feeds==40);
    assert(!addon_io_healthy_uid(uid)); memset(uid_data,255,12); assert(!addon_io_healthy_uid(uid));
    uid_data[3]=0x81; assert(addon_io_healthy_uid(uid) && !memcmp(uid,uid_data,12));
    initialized=false; assert(!addon_io_healthy_uid(uid)); initialized=true;
    rcc.APB1RSTR1=RCC_APB1RSTR1_FDCANRST;
    pins[0].MODER=3UL<<24; pins[1].MODER=(3UL<<8)|(3UL<<12);
    pins[0].IDR=GPIO_PIN_0|GPIO_PIN_1;
    assert(quarantine_contained());
    pins[1].IDR|=GPIO_PIN_10; assert(!quarantine_contained()); pins[1].IDR&=~GPIO_PIN_10;
    pins[0].IDR|=GPIO_PIN_8; assert(!quarantine_contained()); pins[0].IDR&=~GPIO_PIN_8;
    pins[1].MODER^=1UL<<8; assert(!quarantine_contained()); pins[1].MODER^=1UL<<8;
    rcc.APB1RSTR1=0; assert(!quarantine_contained());
    puts("IWDG retry/quarantine, rate, tick stalls, time wrap and physical containment passed");
}
"""

IDLE_MODEL = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
enum { CHANNELS=3, FDCAN_IR_RF0N=1, FDCAN_IE_RF0NE=1, FDCAN_RXF0S_F0FL=7 };
typedef struct { uint32_t IR, IE, RXF0S; } can_t;
static can_t can[CHANNELS];
#define FDCAN1 (&can[0])
#define FDCAN2 (&can[1])
#define FDCAN3 (&can[2])
static const struct { can_t *instance; } channel[]={{FDCAN1},{FDCAN2},{FDCAN3}};
static bool initialized, pending, spi_idle, race;
static unsigned active, mask, slept;
static bool pending_tx(void) { return pending; }
static bool addon_spi_can_idle(void) { assert(mask); return spi_idle; }
static unsigned __get_PRIMASK(void) { return mask; }
static void __disable_irq(void) { mask=1; }
static void __set_PRIMASK(unsigned saved) { mask=saved; }
static void __DSB(void) {
    if (race && (FDCAN1->IE & FDCAN_IE_RF0NE)) { FDCAN3->RXF0S=1; }
}
static void __WFI(void) {
    assert(mask && FDCAN1->IE==1 && FDCAN2->IE==1 && FDCAN3->IE==1);
    ++slept;
    FDCAN2->RXF0S=1; /* Message arrives across the sleep instruction. */
}
"""

IDLE_CASES = r"""
int main(void) {
    addon_io_idle(); assert(!slept && !mask); /* Uninitialized. */
    initialized=true; spi_idle=true;
    active=1; addon_io_idle(); assert(!slept && !mask);
    active=0; pending=true; addon_io_idle(); assert(!slept && !mask);
    pending=false; spi_idle=false; addon_io_idle(); assert(!slept && !mask);
    spi_idle=true; FDCAN1->RXF0S=3; addon_io_idle(); assert(!slept && !mask);
    FDCAN1->RXF0S=0; race=true; addon_io_idle(); assert(!slept && !mask);
    assert(!FDCAN1->IE && !FDCAN2->IE && !FDCAN3->IE && FDCAN3->RXF0S==1);
    FDCAN3->RXF0S=0; race=false; addon_io_idle(); assert(slept==1 && !mask);
    assert(!FDCAN1->IE && !FDCAN2->IE && !FDCAN3->IE && FDCAN2->RXF0S==1);
    addon_io_idle(); assert(slept==1); /* Do not sleep again while FIFO data remains. */
}
"""

PARK_MODEL = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include "hexcan_slot_power.h"
enum { PARK_HS1=1U<<11, PARK_HS2=1U<<5, PARK_PG=1U<<12,
       PARK_EXTI=PARK_HS1|PARK_HS2|PARK_PG, GPIO_PIN_0=1, GPIO_PIN_1=2,
       GPIO_PIN_SET=1, GPIO_PIN_RESET=0, GPIO_PIN_8=1U<<8, GPIO_PIN_10=1U<<10,
       SYSCFG_EXTICR2_EXTI5=0xf0, SYSCFG_EXTICR2_EXTI5_PB=0x10,
       SYSCFG_EXTICR3_EXTI11=0xf000, SYSCFG_EXTICR4_EXTI12=0xf, SYSCFG_EXTICR4_EXTI12_PB=1,
       EXTI9_5_IRQn=5, EXTI15_10_IRQn=10, FT_SLEEP_US=60 };
typedef struct { uint32_t IDR, out; } port_t;
static port_t porta, portb;
static struct { uint32_t PR1,IMR1,FTSR1,RTSR1; } exti;
static struct { uint32_t EXTICR[4]; } sys;
static unsigned runs, ft_sleep_at, mask;
static bool power_waiting, power_parked, initialized, stuck_q, wake, active;
static volatile bool power_went_low;
static uint32_t ticks;
static uint32_t *timer_count(void) { ++ticks; return &ticks; }
#define TIM2 ((struct { uint32_t CNT; } *)timer_count())
#define GPIOA (&porta)
#define GPIOB (&portb)
#define EXTI (&exti)
#define SYSCFG (&sys)
#define MODIFY_REG(dst,clear,set) ((dst)=((dst)&~(clear))|(set))
#define CLEAR_BIT(dst,clear) ((dst)&=~(clear))
#define __DSB() ((void)0)
#define NVIC_ClearPendingIRQ(n) ((void)(n))
#define __HAL_RCC_FDCAN_FORCE_RESET() ((void)0)
static unsigned __get_PRIMASK(void) { return mask; }
static void __disable_irq(void) { mask=1; }
static void __set_PRIMASK(unsigned saved) { mask=saved; }
static void HAL_GPIO_WritePin(port_t *p,uint32_t pins,unsigned high) {
    if (high) { p->out|=pins; } else { p->out&=~pins; }
    if (p==GPIOB && pins==GPIO_PIN_10 && !high) {
        assert(GPIOA->out&GPIO_PIN_8); /* FT was in normal mode. */
        ft_sleep_at=ticks;
    }
    if (p==GPIOA && pins==GPIO_PIN_8 && !high) { assert(ticks-ft_sleep_at>=60); }
}
static bool gate_matches(uint8_t mask) { return !stuck_q && mask==0; }
static bool addon_io_set_modes(uint8_t mask) { active=false; return !mask; }
static void tx_pads(uint8_t current) { assert(!current && !active); }
static bool pending_tx(void) { return false; }
static bool restore_monitor(void) { ++runs; return initialized=true; }
static void addon_io_stop(void) { initialized=false; }
static void addon_spi_wake_latch(void) { wake=true; }
static void addon_spi_wake_clear(void) { wake=false; }
static bool addon_spi_wake_pending(void) { return wake; }
"""

PARK_CASES = r"""
int main(void) {
    porta.IDR=PARK_HS1; portb.IDR=PARK_HS2|PARK_PG;
    porta.out=GPIO_PIN_8; portb.out=GPIO_PIN_10;
    initialized=active=true;
    assert(addon_io_power_park() && !active && !initialized && !wake && !mask);
    assert((porta.out&3)==3 && (exti.IMR1&PARK_EXTI)==PARK_EXTI);
    assert((sys.EXTICR[1]&0xf0)==0x10 && (sys.EXTICR[3]&0xf)==1);
    assert(addon_io_power_status()==(HEXCAN_POWER_PARKED|HEXCAN_POWER_GOOD|HEXCAN_POWER_RO));
    portb.IDR&=~PARK_PG;
    exti.PR1=PARK_PG; EXTI15_10_IRQHandler();
    assert(power_went_low && !wake && !addon_io_power_resume());
    exti.PR1=PARK_HS1; EXTI15_10_IRQHandler(); assert(wake);
    wake=false;
    exti.PR1=PARK_HS2; EXTI9_5_IRQHandler(); assert(wake);
    wake=false;
    portb.IDR|=PARK_PG;
    exti.PR1=PARK_PG; EXTI15_10_IRQHandler(); assert(wake);
    stuck_q=true;
    assert(!addon_io_power_resume() && !runs && power_parked);
    stuck_q=false;
    assert(addon_io_power_resume() && runs==1 && !wake && !mask && !(exti.IMR1&PARK_EXTI));
    assert(addon_io_power_status()==(HEXCAN_POWER_GOOD|HEXCAN_POWER_RO));

    initialized=false; power_waiting=true; portb.IDR&=~PARK_PG;
    porta.IDR=0; power_listen(); /* Cold startup with 5V off and RXD already Low. */
    assert(wake && power_went_low && (exti.IMR1&PARK_EXTI)==PARK_EXTI);
    assert(!addon_io_power_resume() && !addon_io_power_running());
    portb.IDR|=PARK_PG;
    assert(addon_io_power_resume() && runs==2 && !wake && addon_io_power_running());
    wake=true; addon_io_power_host_poll(); assert(!wake);
}
"""


class WatchdogTests(unittest.TestCase):
    def test_recovery_and_feed(self):
        source = MODEL + target_functions(("allow_boot", "addon_io_boot_watchdog",
                                           "addon_io_watchdog_progress", "addon_io_healthy_uid", "quarantine_contained")) + CASES
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / ("watchdog.exe" if os.name == "nt" else "watchdog")
            subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Werror", "-x", "c",
                            "-", "-o", str(binary)], input=source, text=True, check=True)
            subprocess.run([str(binary)], check=True)

    def test_readonly_idle(self):
        source = IDLE_MODEL + target_functions(("can_rx_pending", "addon_io_idle")) + IDLE_CASES
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / ("idle.exe" if os.name == "nt" else "idle")
            subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Werror", "-x", "c",
                            "-", "-o", str(binary)], input=source, text=True, check=True)
            subprocess.run([str(binary)], check=True)

    def test_park_supervisor_and_wake_lines(self):
        functions = ("power_good", "power_sample", "EXTI9_5_IRQHandler", "EXTI15_10_IRQHandler",
                     "power_listen", "power_unlisten", "addon_io_power_running", "addon_io_power_host_poll",
                     "addon_io_power_status", "addon_io_power_park", "addon_io_power_resume")
        source = PARK_MODEL + target_functions(functions) + PARK_CASES
        fw = Path(__file__).resolve().parents[2]
        includes = [fw / "components/hexcan_slot/include",
                    fw / "third_party/canview/shared/protocol/include",
                    fw / "third_party/canview/shared/interface"]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / ("park.exe" if os.name == "nt" else "park")
            subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Werror",
                            *["-I" + str(path) for path in includes], "-x", "c", "-", "-o", str(binary)],
                           input=source, text=True, check=True)
            subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    unittest.main()
