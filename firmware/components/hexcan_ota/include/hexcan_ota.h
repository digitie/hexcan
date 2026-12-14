#ifndef HEXCAN_OTA_H
#define HEXCAN_OTA_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef int (*hexcan_stm_reader_t)(void *context, uint32_t offset, uint8_t *data, size_t size);
typedef struct {
    char slot;
    uint8_t uid[12], sha256[32];
    uint32_t length;
    uint64_t sequence;
    bool restore_confirmed; /* Explicit repair of the exact device-specific confirmed file. */
    hexcan_stm_reader_t read;
    void *context;
} hexcan_stm_install_t;
/** Register before starting Controller transports. Callback returns true only after app confirmation. */
void hexcan_ota_set_stm_installer(bool (*install)(const hexcan_stm_install_t *));
/** Revalidate the latest committed package and apply it only to the named socket and physical UID. */
bool hexcan_ota_resume_stm(char slot, const uint8_t uid[12]);
/** Reapply the last confirmed image retained for this physical device. */
bool hexcan_ota_restore_stm(char slot, const uint8_t uid[12]);

/* Call before radio startup. True means the service owns the radio until reset. */
bool hexcan_ota_boot(void);
/** Keep trial rollback and wired recovery available if RF board setup failed. */
bool hexcan_ota_boot_with_radio(bool radio_available);
/** Check native signed-update policy and availability of the configured manifest verification key. */
bool hexcan_ota_trust_ready(void);
/* Report the outcome of local equipment and radio initialization on every boot. */
void hexcan_ota_health(bool passed);
/** Recheck local equipment after the trial observation delay, before marking the image valid. */
void hexcan_ota_health_checked(bool passed, bool (*preconfirm)(void));
/** Start Base maintenance. An uncommissioned Base supports wired updates only. */
bool hexcan_ota_receiver_start(void);
/** Base startup only. Hand complete local non-OTA lines to the application on the console task. */
bool hexcan_ota_receiver_start_with_console(void (*command)(const char *));
/** Base startup only. Called after manifest validation, before the first flash write. */
void hexcan_ota_set_stage_hook(bool (*inhibit)(void));
/** Add OTA reception and remote diagnostics to an already running radio. */
bool hexcan_ota_display_start(void);
/** Start the dedicated serial debug console and the two-source log receiver. */
bool hexcan_ota_debug_start(void);
void hexcan_ota_info(void);
/** Publish an application log locally and to the commissioned debug peer. */
void hexcan_diag_info(const char *tag, const char *format, ...) __attribute__((format(printf, 2, 3)));
#endif
