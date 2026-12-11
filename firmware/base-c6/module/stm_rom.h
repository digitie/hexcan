#pragma once
#include "hexcan_ota.h"
#include "hexcan_stm_info.h"

#define STM_ROM_BASE UINT32_C(0x08000000)
#define STM_ROM_LIMIT UINT32_C(122880)
#define STM_ROM_PAGE 2048U
typedef struct {
    void *ctx;
    /* One slot NSS stays asserted across one command or sync. On failed
     * assertion the adapter must leave the bus released. */
    bool (*select)(void *ctx, bool active);
    /* AN4286: full-duplex, MSB first, >=15 us between ALL bytes, including
     * across calls. NULL tx clocks zeros; NULL rx discards simultaneous MISO. */
    bool (*exchange)(void *ctx, const uint8_t *tx, uint8_t *rx, size_t size);
    uint32_t (*now_ms)(void *ctx);
    bool (*wait_ms)(void *ctx, uint32_t minimum_ms);
} stm_rom_link_t;

bool stm_rom_identify(const stm_rom_link_t *io,const uint8_t uid[12],uint32_t body_size);
bool stm_rom_read(const stm_rom_link_t *io,uint32_t address,uint8_t *dest,size_t size);
bool stm_rom_erase(const stm_rom_link_t *io,uint32_t page);
bool stm_rom_write(const stm_rom_link_t *io,uint32_t offset,const uint8_t *data,size_t size);
