#pragma once
#include <stdbool.h>

/* Start before slot polling. Restore can run once the normal Controller runtime is ready. */
bool gateway_console_start(void);
void gateway_console_restore(void);
void gateway_console_run(const char *line);
