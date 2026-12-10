#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

typedef enum { SLOT_SPI_ERROR=-1, SLOT_SPI_BUSY, SLOT_SPI_DONE } slot_spi_result_t;
bool slot_spi_bus_start(void);
void slot_spi_bus_close(void);
/* A completed, malformed/empty slave mailbox has length zero. BUSY emits no clocks. */
slot_spi_result_t slot_spi_frame(char slot,const uint8_t *tx,size_t len,uint8_t *rx,size_t capacity,size_t *received);
bool slot_spi_rom_select(char slot,bool active);
bool slot_spi_rom_byte(char slot,uint8_t tx,uint8_t *rx);
