#ifndef HEXCAN_SLOT_MAINTENANCE_H
#define HEXCAN_SLOT_MAINTENANCE_H
#include <stdbool.h>
#include <stdint.h>

/* Private handoff of one physical SPI socket to a synchronous maintenance operation.
 * Only an RO socket without pending controls can be borrowed. */
typedef struct { char slot; int port; uint32_t id; bool was_held; } slot_maintenance_t;
bool slot_maintenance_acquire(char slot, slot_maintenance_t *out);
bool slot_maintenance_active(const slot_maintenance_t *lease);
bool slot_maintenance_reset(const slot_maintenance_t *lease, bool asserted);
bool slot_maintenance_has_boot0(char slot);
bool slot_maintenance_boot0(const slot_maintenance_t *lease, bool high);
void slot_maintenance_quarantine(const slot_maintenance_t *lease, bool hold);
void slot_maintenance_release(const slot_maintenance_t *lease, bool target_restarted);
#endif
