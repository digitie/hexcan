#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define HEXCAN_SPI_PAYLOAD 512U
#define HEXCAN_SPI_HEADER 8U
#define HEXCAN_SPI_BLOCK (HEXCAN_SPI_HEADER + HEXCAN_SPI_PAYLOAD)

/* A block carries an idle marker or exactly one COBS packet ending in zero.
 * Inner CANView CRC, request sequence and correlation check integrity and freshness. */
static inline bool hexcan_spi_packet_shape(const uint8_t *payload, size_t len)
{
    return !len || (payload && len > 1 && len <= HEXCAN_SPI_PAYLOAD &&
                    payload[len - 1] == 0 && !memchr(payload, 0, len - 1));
}

static inline bool hexcan_spi_pack(uint8_t block[HEXCAN_SPI_BLOCK], const uint8_t *payload, size_t len)
{
    if (!block || !hexcan_spi_packet_shape(payload, len)) { return false; }
    uint16_t inverse = (uint16_t)~len;
    memcpy(block, "HXS1", 4);
    block[4] = (uint8_t)len;
    block[5] = (uint8_t)(len >> 8);
    block[6] = (uint8_t)inverse;
    block[7] = (uint8_t)(inverse >> 8);
    if (len) { memcpy(block + HEXCAN_SPI_HEADER, payload, len); }
    memset(block + HEXCAN_SPI_HEADER + len, 0, HEXCAN_SPI_PAYLOAD - len);
    return true;
}

/* Returned packet borrows the DMA block. An idle block has length zero. */
static inline bool hexcan_spi_unpack(const uint8_t block[HEXCAN_SPI_BLOCK],
                                    const uint8_t **payload, size_t *len)
{
    if (!block || !payload || !len) { return false; }
    *payload = NULL;
    *len = 0;
    if (memcmp(block, "HXS1", 4)) { return false; }
    uint16_t size = (uint16_t)(block[4] | ((uint16_t)block[5] << 8));
    uint16_t inverse = (uint16_t)(block[6] | ((uint16_t)block[7] << 8));
    if ((uint16_t)(size ^ inverse) != UINT16_MAX || size > HEXCAN_SPI_PAYLOAD ||
        !hexcan_spi_packet_shape(block + HEXCAN_SPI_HEADER, size)) { return false; }
    for (size_t i = HEXCAN_SPI_HEADER + size; i < HEXCAN_SPI_BLOCK; ++i) {
        if (block[i]) { return false; }
    }
    *payload = block + HEXCAN_SPI_HEADER;
    *len = size;
    return true;
}
