#pragma once
#include "hexcan_ota.h"
#include "hexcan_stm_info.h"

#define STM_ROM_BASE UINT32_C(0x08000000)
#define STM_ROM_LIMIT UINT32_C(122880)
#define STM_ROM_PAGE 2048U
typedef struct {
    void *ctx;
    bool (*send)(void *,const uint8_t *,size_t);
    bool (*receive)(void *,uint8_t *,size_t,uint32_t timeout_ms);
} stm_rom_link_t;

bool stm_rom_identify(const stm_rom_link_t *io,const uint8_t uid[12],uint32_t body_size);
bool stm_rom_read(const stm_rom_link_t *io,uint32_t address,uint8_t *dest,size_t size);
bool stm_rom_erase(const stm_rom_link_t *io,uint32_t page);
bool stm_rom_write(const stm_rom_link_t *io,uint32_t offset,const uint8_t *data,size_t size);
