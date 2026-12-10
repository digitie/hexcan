/* Embedded release descriptor, little-endian on the STM32G473. */
#include "hexcan_stm_info.h"
#include "addon_io.h"
#include "identity.h"
#include <stddef.h>

struct app_descriptor {
    char magic[8];
    uint32_t board, layout, release, complement, vector, size;
};
_Static_assert(sizeof(struct app_descriptor)==32 && offsetof(struct app_descriptor,release)==16,
               "fixed ROM image descriptor");

/* Volatile const makes inventory read the same flash words the packager inspected. */
static const struct app_descriptor identity __attribute__((used,section(".hexcan_identity"))) = {
    {'H','X','G','4','A','P','P','2'}, 0x0473, 2, HEXCAN_STM_RELEASE, ~(uint32_t)HEXCAN_STM_RELEASE, 0x08000000, 32
};

size_t addon_identity_reply(const canview_wire_view_t *view,uint8_t out[HEXCAN_STM_INFO_PACKET])
{
    uint32_t sequence;
    if (!hexcan_stm_info_is_request(view,&sequence)) { return 0; }
    const volatile struct app_descriptor *flash=&identity;
    hexcan_stm_info_t info={.board=(uint16_t)flash->board,.layout=(uint16_t)flash->layout,
                           .release=flash->release};
    if (!info.release || info.release>INT32_MAX || flash->complement!=~info.release ||
        !addon_io_healthy_uid(info.uid)) { return 0; }
    return hexcan_stm_info_reply(sequence,&info,out);
}
