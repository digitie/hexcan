#pragma once
#include "stm_rom.h"
#include "slot_update.h"

typedef enum { STM_DIGEST_ERROR, STM_DIGEST_MISMATCH, STM_DIGEST_MATCH } stm_digest_t;
typedef struct {
    stm_rom_link_t wire;
    stm_digest_t (*hash)(void *ctx,const hexcan_stm_install_t *image,bool flash);
    bool (*mode)(void *ctx,bool rom,bool hold_reset);
    bool (*info)(void *ctx,hexcan_stm_info_t *i,uint32_t timeout_ms);
    void (*progress)(void *ctx,slot_update_phase_t phase,uint32_t bytes);
    void (*remember_failed_boot)(void *ctx,const hexcan_stm_install_t *image);
    const hexcan_stm_install_t *failed_boot;
    bool initially_held;
} stm_program_io_t;

bool stm_program_source(const hexcan_stm_install_t *image,uint32_t offset,uint8_t *p,size_t n);
slot_update_phase_t stm_program(const hexcan_stm_install_t *image,const stm_program_io_t *io);
