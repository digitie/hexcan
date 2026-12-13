#include "runtime.h"
#include "addon_io.h"

int main(void)
{
    if (addon_io_boot_watchdog()) {
        addon_io_stack_mark();
        addon_runtime_run();
        /* The runtime has isolated the bus. Leave a failed foreground iteration
         * unacknowledged so the IWDG can perform its bounded recovery attempt. */
    } else {
        addon_io_quarantine();
    }
    for (;;) {}
}
