#ifndef HEXCAN_OTA_H
#define HEXCAN_OTA_H
#include <stdbool.h>

/* Call before radio startup. True means the service owns the radio until reset. */
bool hexcan_ota_boot(void);
/* Report the outcome of local equipment and radio initialization on every boot. */
void hexcan_ota_health(bool passed);
#endif
