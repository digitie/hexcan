#ifndef MIRROR_ID_H
#define MIRROR_ID_H

#include <stdint.h>

typedef enum {
    MIRROR_ID_INVALID = 0,
    MIRROR_ID_LEFT,
    MIRROR_ID_RIGHT
} mirror_id_t;

/* Call at startup with LIN and motor drive inhibited, before assigning an address.
 * delay_ms must wait for at least the specified time. */
mirror_id_t mirror_id_read(void (*delay_ms)(uint32_t));

#endif
