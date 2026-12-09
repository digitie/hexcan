#ifndef HEXCAN_OTA_H
#define HEXCAN_OTA_H
#include <stdbool.h>

/* Call before radio startup. True means the service owns the radio until reset. */
bool hexcan_ota_boot(void);
/** Keep trial rollback and wired recovery available if RF board setup failed. */
bool hexcan_ota_boot_with_radio(bool radio_available);
/* Report the outcome of local equipment and radio initialization on every boot. */
void hexcan_ota_health(bool passed);
/** Start Base maintenance. An uncommissioned Base supports wired updates only. */
bool hexcan_ota_receiver_start(void);
/** Add OTA reception and remote diagnostics to an already running radio. */
bool hexcan_ota_display_start(void);
/** Start the dedicated serial debug console and the two-source log receiver. */
bool hexcan_ota_debug_start(void);
/** Publish an application log locally and to the commissioned debug peer. */
void hexcan_diag_info(const char *tag, const char *format, ...) __attribute__((format(printf, 2, 3)));
#endif
