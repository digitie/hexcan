#include "mirror_id.h"
#include "stm32g071xx.h"

#define ID_PINS (GPIO_IDR_ID11 | GPIO_IDR_ID12)
#define ID_PULL_MASK (GPIO_PUPDR_PUPD11 | GPIO_PUPDR_PUPD12)
#define ID_UP (GPIO_PUPDR_PUPD11_0 | GPIO_PUPDR_PUPD12_0)
#define ID_DOWN (GPIO_PUPDR_PUPD11_1 | GPIO_PUPDR_PUPD12_1)

static uint32_t sample(uint32_t pull, void (*delay_ms)(uint32_t))
{
    GPIOA->PUPDR = (GPIOA->PUPDR & ~ID_PULL_MASK) | pull;
    delay_ms(1U);
    return GPIOA->IDR & ID_PINS;
}

mirror_id_t mirror_id_read(void (*delay_ms)(uint32_t))
{
    if (!delay_ms) {
        return MIRROR_ID_INVALID;
    }
    RCC->IOPENR |= RCC_IOPENR_GPIOAEN;
    RCC->APBENR2 |= RCC_APBENR2_SYSCFGEN;
    (void)RCC->APBENR2;
    if (SYSCFG->CFGR1 & (SYSCFG_CFGR1_PA11_RMP | SYSCFG_CFGR1_PA12_RMP)) {
        return MIRROR_ID_INVALID;
    }
    GPIOA->MODER &= ~(GPIO_MODER_MODE11 | GPIO_MODER_MODE12);
    uint32_t initial = 0U;
    for (uint32_t i = 0U; i < 8U; ++i) {
        if (sample(ID_DOWN, delay_ms) != 0U) {
            return MIRROR_ID_INVALID;
        }
        uint32_t pins = sample(ID_UP, delay_ms);
        if ((pins != GPIO_IDR_ID11 && pins != GPIO_IDR_ID12) ||
            (i != 0U && pins != initial)) {
            GPIOA->PUPDR = (GPIOA->PUPDR & ~ID_PULL_MASK) | ID_DOWN;
            return MIRROR_ID_INVALID;
        }
        initial = pins;
    }
    /* Keep inputs defined without the strap's continuous pull-up current. */
    GPIOA->PUPDR = (GPIOA->PUPDR & ~ID_PULL_MASK) | ID_DOWN;
    return initial == GPIO_IDR_ID12 ? MIRROR_ID_LEFT : MIRROR_ID_RIGHT;
}
