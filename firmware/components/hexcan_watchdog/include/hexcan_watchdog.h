#ifndef HEXCAN_WATCHDOG_H
#define HEXCAN_WATCHDOG_H

/** Call once at the start of app_main, before creating supervised tasks.
 * CPU0 idle and supervised workers must each make progress within 30 s. */
void hexcan_watchdog_start(void);
/** Supervise the calling task until it explicitly unsubscribes. */
void hexcan_watchdog_subscribe(void);
/** Mark completion of bounded work, even when no peripheral/peer data arrived. */
void hexcan_watchdog_feed(void);
/** Release the calling task immediately before an intentional exit. */
void hexcan_watchdog_unsubscribe(void);
/** Yield without feeding after reporting an unrecoverable fault in a subscribed task. */
_Noreturn void hexcan_watchdog_wait_for_reset(void);

#include <stddef.h>
/** Local health snapshot. Minimum stack is sampled across supervised tasks. */
void hexcan_health_observe(void (*callback)(unsigned));
unsigned hexcan_health_fault(void);
void hexcan_health_format(char *line, size_t capacity);
#endif
