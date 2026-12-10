"""Run with Python 3 and a native C11 compiler: python3 test_board_gates.py.

Compile the production gate/queue functions against a model of the board's D/Q
latches and CAN peripherals. This test does not require CubeG4 or a board.
The separate ARM cross-build verifies the HAL integration. Actual OE timing,
PHY signaling, bit rates and analog rail transitions require board measurements.
"""
import os
from pathlib import Path
import re
import subprocess
import tempfile
import unittest


BOARD = Path(__file__).resolve().parents[1] / "platform/stm32g473/board.c"
FUNCTIONS = ("latch", "gate_matches", "phy_standby", "phy_receive", "addon_io_stop",
             "configure", "restore_monitor", "addon_io_set_modes", "addon_io_modes",
             "pending_tx", "tx_healthy", "addon_io_send", "addon_io_service")


def target_functions(names=FUNCTIONS):
    source = BOARD.read_text(encoding="utf-8")
    code = []
    for name in names:
        # Definitions in this driver put their outer braces on separate lines.
        definition = re.search(r"^(?:static )?(?:bool|void|uint8_t) " + name
                               + r"\([^\n;]*\)\n\{.*?^\}", source, re.MULTILINE | re.DOTALL)
        if definition is None:
            raise ValueError(f"missing board function {name}")
        code.append(definition.group())
    return "\n".join(code)


MODEL = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { CHANNELS=3, ALL_CHANNELS=7, TX_PENDING_MS=30 };
enum { GPIO_PIN_0=1, GPIO_PIN_1=2, GPIO_PIN_10=1024, GPIO_PIN_4=1<<4, GPIO_PIN_5=1<<5, GPIO_PIN_6=1<<6, GPIO_PIN_8=1<<8,
       GPIO_PIN_11=1<<11, GPIO_PIN_12=1<<12, GPIO_PIN_13=1<<13, GPIO_PIN_15=1<<15 };
enum { GPIO_PIN_SET=1, GPIO_PIN_RESET=0, FDCAN_PSR_BO=128, FDCAN_RX_FIFO0=0 };
typedef struct { unsigned IDR, BSRR, TXBRP, PSR; } registers_t;
static registers_t ports[3], cores[3];
#define GPIOA (&ports[0])
#define GPIOB (&ports[1])
#define GPIOC (&ports[2])
#define FDCAN1 (&cores[0])
#define FDCAN2 (&cores[1])
#define FDCAN3 (&cores[2])
static struct { registers_t *instance; } channel[3] = {{FDCAN1}, {FDCAN2}, {FDCAN3}};
typedef struct { unsigned bus_id, flags, dlc, can_id; uint8_t data[8]; } canview_wire_can_record_t;
static int can[3];
static bool initialized, peripherals_ready=true;
static uint8_t active, dropped;
static unsigned tx_started, last_gate_check, tick=1, jumpers, supervisor;
static unsigned connected, normal_modes;
static bool setup_fault;
static void addon_spi_service(void) {}
static unsigned HAL_GetTick(void) { return tick; }
static bool addon_io_loopback(void) { return HEXCAN_INTERNAL_LOOPBACK; }
static void tx_pads(unsigned mask) {
    assert(!HEXCAN_INTERNAL_LOOPBACK || !mask);
    connected = mask;
}
static void peripheral_reset(void) {
    assert(!connected);
    memset(cores, 0, sizeof(cores));
    normal_modes = 0;
}
#define __DSB() ((void)0)
#define __HAL_RCC_FDCAN_IS_CLK_ENABLED() 1
#define __HAL_RCC_FDCAN_FORCE_RESET() peripheral_reset()
#define __HAL_RCC_FDCAN_RELEASE_RESET() ((void)0)
#define HAL_FDCAN_GetRxFifoFillLevel(h,f) 0U
#define __HAL_FDCAN_GET_FLAG(h,f) 0U

static void HAL_GPIO_WritePin(registers_t *port, unsigned pins, unsigned set) {
    if (port == GPIOA || (port == GPIOB && pins == GPIO_PIN_10)) {
        if (set) { port->IDR |= pins; } else { port->IDR &= ~pins; }
        /* No TJA1055 go-to-sleep (STB=0, EN=1) transient in the requested order. */
        assert(!(GPIOA->IDR & GPIO_PIN_8) || (GPIOB->IDR & GPIO_PIN_10));
        return;
    }
    assert(port == GPIOC && pins == GPIO_PIN_6);
    if (!set) { return; }
    unsigned q = supervisor ? (GPIOB->BSRR & jumpers & 7U) : 0;
    GPIOB->IDR = (GPIOB->IDR & GPIO_PIN_10) | (supervisor<<12) | ((q&1U)<<13) | ((q&2U)<<10) | ((q&4U)<<13);
}
static bool setup_can(unsigned bus, bool writable) {
    static const unsigned feedback[] = {GPIO_PIN_13, GPIO_PIN_11, GPIO_PIN_15};
    assert(!connected);
    if (writable) {
        assert(supervisor && (GPIOB->IDR & feedback[bus]));
        normal_modes |= 1U<<bus;
    }
    return !setup_fault;
}
static bool pending_tx(void), tx_healthy(void);
static bool submit(const canview_wire_can_record_t *record) {
    assert(!pending_tx());
    tx_started = tick;
    cores[record->bus_id].TXBRP = 1;
    return true;
}
"""

CASES = r"""
int main(void) {
    unsigned cases = 0;
    phy_standby();
    for (supervisor=0; supervisor<2; ++supervisor) {
        for (jumpers=0; jumpers<8; ++jumpers) {
            for (unsigned mask=0; mask<9; ++mask) {
                assert(configure(0));
                bool expected = mask<8 && (HEXCAN_INTERNAL_LOOPBACK || mask==0 ||
                                          (supervisor && (jumpers&mask)==mask));
                assert(addon_io_set_modes(mask) == expected);
                unsigned result = expected ? mask : 0;
                assert(addon_io_modes() == result);
                assert(connected == (HEXCAN_INTERNAL_LOOPBACK ? 0 : result));
                assert(normal_modes == connected);
                unsigned phy = GPIOA->IDR & (GPIO_PIN_0|GPIO_PIN_1|GPIO_PIN_8);
                assert(phy == (HEXCAN_INTERNAL_LOOPBACK ? (GPIO_PIN_0|GPIO_PIN_1) : GPIO_PIN_8));
                assert(!!(GPIOB->IDR & GPIO_PIN_10) == !HEXCAN_INTERNAL_LOOPBACK);
                for (unsigned i=0; i<3; ++i) {
                    canview_wire_can_record_t r = {.bus_id=i, .can_id=0x42, .dlc=4};
                    bool allowed = (result & (1U<<i)) != 0;
                    assert(addon_io_send(&r) == allowed);
                    if (allowed) { assert(!addon_io_send(&r)); cores[i].TXBRP=0; }
                    r.flags=2; assert(!addon_io_send(&r));
                }
                ++cases;
            }
        }
    }
    jumpers=7; supervisor=1; assert(configure(0)); assert(addon_io_set_modes(7));
    canview_wire_can_record_t r = {.can_id=1};
    assert(addon_io_send(&r)); tick+=30; assert(addon_io_service());
    assert(!active && !pending_tx() && !connected);
    assert(addon_io_set_modes(7)); r.bus_id=1; assert(addon_io_send(&r));
    assert(addon_io_set_modes(0)); assert(!pending_tx() && !connected);
    if (!HEXCAN_INTERNAL_LOOPBACK) {
        assert(addon_io_set_modes(7)); GPIOB->IDR=GPIO_PIN_12 | (GPIOB->IDR & GPIO_PIN_10); /* cleared Q, rail restored */
        assert(!addon_io_send(&r)); assert(!active && !connected);
        assert(addon_io_set_modes(7)); jumpers=3; ++tick; assert(addon_io_service());
        assert(!active && !connected); jumpers=7;
        assert(addon_io_set_modes(7)); GPIOB->IDR=GPIO_PIN_12 | (GPIOB->IDR & GPIO_PIN_10); assert(!addon_io_modes());
        assert(!connected);
    }
    setup_fault=true; assert(!addon_io_set_modes(1)); assert(!initialized && !connected);
    setup_fault=false; assert(addon_io_set_modes(0)); assert(initialized);
    printf("loopback=%d: %u gate combinations and fault cases passed\n", HEXCAN_INTERNAL_LOOPBACK, cases);
}
"""


class BoardGateTest(unittest.TestCase):
    def test_delayed_gateway_tx_request(self):
        model = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#define HEXCAN_GATEWAY 1
enum { CHANNELS=3, TX_PENDING_MS=30, FDCAN_PSR_BO=128, FDCAN_PSR_EP=32,
       FDCAN_FLAG_ARB_PROTOCOL_ERROR=1, FDCAN_FLAG_DATA_PROTOCOL_ERROR=2 };
static struct regs {uint32_t PSR,IR,TXBRP,TXBTO,TXBCF;} regs[3];
static struct {struct regs *instance;} channel[]={{regs},{regs+1},{regs+2}};
static struct {uint32_t LatestTxFifoQRequest;} can[3];
static uint8_t active=1,gateway_pending=1;
static uint32_t gateway_tx_start[3],tx_started,tick;
static uint32_t HAL_GetTick(void){return tick;}
#define HEXCAN_IDS_ID_MASK UINT32_C(0x1fffffff)
#define HEXCAN_IDS_EXT UINT32_C(0x20000000)
#define HEXCAN_IDS_TX UINT32_C(0x80000000)
static uint32_t id_pending_tx[3], id_inventory[3];
static void hexcan_ids_record(uint32_t *port,uint32_t id,bool ext,bool tx)
{ assert(tx && ext); *port=id; }
"""
        checks = r"""
int main(void){
    can[0].LatestTxFifoQRequest=4;
    id_pending_tx[0]=HEXCAN_IDS_TX|HEXCAN_IDS_EXT|0x12345U;
    assert(tx_healthy() && gateway_pending==1 && !id_inventory[0]); /* TXBAR written; hardware TXBRP not visible */
    regs[0].TXBRP=4; tick=5; assert(tx_healthy() && gateway_pending==1);
    regs[0].TXBRP=0; regs[0].TXBTO=4; assert(tx_healthy() && !gateway_pending);
    assert(id_inventory[0]==0x12345U && !id_pending_tx[0]);
    id_pending_tx[0]=HEXCAN_IDS_TX|HEXCAN_IDS_EXT|0x12346U;
    regs[0].TXBTO=0; regs[0].TXBCF=4; gateway_pending=1; assert(!tx_healthy());
    assert(id_inventory[0]==0x12345U);
    regs[0].TXBCF=0; tick=29; assert(tx_healthy()); tick=30; assert(!tx_healthy());
    gateway_pending=0; regs[0].IR=1; assert(!tx_healthy()); regs[0].IR=0;
    regs[0].PSR=FDCAN_PSR_EP; assert(!tx_healthy()); active=0; assert(tx_healthy());
    regs[0].PSR=FDCAN_PSR_BO; assert(!tx_healthy());
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / ("pending.exe" if os.name == "nt" else "pending")
            subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Werror", "-x", "c", "-",
                            "-o", str(exe)], input=model + target_functions(("observe_tx", "tx_healthy")) + checks,
                           text=True, check=True)
            subprocess.run([str(exe)], check=True)

    def test_mode_and_fault_matrix(self):
        code = MODEL + target_functions() + CASES
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / ("gates.exe" if os.name == "nt" else "gates")
            for loopback in (0, 1):
                with self.subTest(loopback=loopback):
                    subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-x", "c", "-",
                                    f"-DHEXCAN_INTERNAL_LOOPBACK={loopback}", "-o", str(exe)],
                                   input=code, text=True, check=True)
                    subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    unittest.main()
