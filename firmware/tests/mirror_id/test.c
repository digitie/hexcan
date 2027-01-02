/* Host test. Use the same STM32G071 CMSIS headers as the target build. */
#include <assert.h>
#include <stdio.h>
#include "stm32g071xx.h"

static GPIO_TypeDef port;
static RCC_TypeDef clocks;
static SYSCFG_TypeDef config;
#undef GPIOA
#undef RCC
#undef SYSCFG
#define GPIOA (&port)
#define RCC (&clocks)
#define SYSCFG (&config)
#include "../../mirror-ims/mirror_id.c"

static unsigned step, fault_at;
static uint32_t up, down;

static void tick(uint32_t ms)
{
    assert(ms == 1U);
    assert((port.MODER & (GPIO_MODER_MODE11 | GPIO_MODER_MODE12)) == 0U);
    assert((port.PUPDR & ID_PULL_MASK) == ((step & 1U) ? ID_UP : ID_DOWN));
    port.IDR = (step & 1U) ? up : down;
    if (step++ == fault_at) {
        port.IDR ^= ID_PINS;
    }
}

static void check(uint32_t lo, uint32_t hi, unsigned fault, mirror_id_t expected)
{
    port.MODER = UINT32_MAX;
    port.PUPDR = 0x55555555U;
    down = lo;
    up = hi;
    step = 0U;
    fault_at = fault;
    assert(mirror_id_read(tick) == expected);
    assert(step > 0U && step <= 16U);
    assert(expected == MIRROR_ID_INVALID || step == 16U);
    assert(port.MODER == (UINT32_MAX & ~(GPIO_MODER_MODE11 | GPIO_MODER_MODE12)));
    assert(port.PUPDR == ((0x55555555U & ~ID_PULL_MASK) | ID_DOWN));
}

int main(void)
{
    assert(mirror_id_read(NULL) == MIRROR_ID_INVALID);
    config.CFGR1 = SYSCFG_CFGR1_PA11_RMP;
    assert(mirror_id_read(tick) == MIRROR_ID_INVALID);
    config.CFGR1 = SYSCFG_CFGR1_PA12_RMP;
    assert(mirror_id_read(tick) == MIRROR_ID_INVALID);
    config.CFGR1 = 0;
    for (unsigned low = 0; low < 4; ++low) {
        for (unsigned high = 0; high < 4; ++high) {
            mirror_id_t id = MIRROR_ID_INVALID;
            if (low == 0 && high == 2) id = MIRROR_ID_LEFT;
            if (low == 0 && high == 1) id = MIRROR_ID_RIGHT;
            check(low << 11, high << 11, 16, id);
        }
    }
    for (unsigned i = 0; i < 16; ++i) {
        check(0, GPIO_IDR_ID11, i, MIRROR_ID_INVALID);
        check(0, GPIO_IDR_ID12, i, MIRROR_ID_INVALID);
    }
    puts("PASS 16 strap combinations, 32 sample faults, 2 remaps and null delay");
}
