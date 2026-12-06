#include <stddef.h>
#include <stdint.h>
#include "native_metadata.h"
#include "sdkconfig.h"
#include "profile.h"

typedef struct {
    char magic[8];
    uint16_t version, size;
    uint32_t role, target, epoch, abi, reserved;
    uint64_t sequence;
    char board[64], layout[64];
} ota_metadata_t;

_Static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "little endian image required");
_Static_assert(sizeof(ota_metadata_t) == CANVIEW_OTA_NATIVE_METADATA_BYTES, "metadata size");
_Static_assert(offsetof(ota_metadata_t, board) == 40, "metadata packing");

const ota_metadata_t hexcan_ota_metadata __attribute__((section(".rodata_custom_desc"), used)) = {
    .magic = {'C','V','I','M','G','0','0','1'}, .version = 1, .size = sizeof(ota_metadata_t),
    .role = CANVIEW_OTA_ROLE_CONTROLLER, .target = CANVIEW_OTA_TARGET_CONTROLLER,
    .epoch = 1, .abi = 1, .sequence = CONFIG_HEXCAN_OTA_SEQUENCE,
    .board = HEXCAN_BOARD, .layout = HEXCAN_LAYOUT
};
