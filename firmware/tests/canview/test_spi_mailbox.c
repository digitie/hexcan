#ifdef NDEBUG
#undef NDEBUG
#endif
#include "hexcan_spi_mailbox.h"
#include <assert.h>

int main(void)
{
    uint8_t block[HEXCAN_SPI_BLOCK] = {0}, data[HEXCAN_SPI_PAYLOAD];
    const uint8_t *decoded;
    size_t used;
    assert(!hexcan_spi_unpack(block, &decoded, &used));
    assert(hexcan_spi_pack(block, NULL, 0));
    assert(hexcan_spi_unpack(block, &decoded, &used) && !used);
    block[HEXCAN_SPI_BLOCK - 1] = 1;
    assert(!hexcan_spi_unpack(block, &decoded, &used));

    memset(data, 0x01, sizeof(data));
    data[HEXCAN_SPI_PAYLOAD - 1] = 0;
    assert(hexcan_spi_pack(block, data, sizeof(data)));
    assert(hexcan_spi_unpack(block, &decoded, &used) && used == sizeof(data));
    assert(!memcmp(decoded, data, used));
    block[6] ^= 1;
    assert(!hexcan_spi_unpack(block, &decoded, &used));
    block[6] ^= 1;
    block[HEXCAN_SPI_HEADER + 3] = 0;
    assert(!hexcan_spi_unpack(block, &decoded, &used));
    data[1] = 0;
    assert(hexcan_spi_pack(block, data, 2));
    assert(hexcan_spi_unpack(block, &decoded, &used) && used == 2);
    assert(!hexcan_spi_pack(block, data, 3));
    assert(!hexcan_spi_pack(block, NULL, 2));
    assert(!hexcan_spi_pack(block, data, HEXCAN_SPI_PAYLOAD + 1));
    return 0;
}
