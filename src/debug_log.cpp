#include "debug_log.h"

#include <stdarg.h>
#include <stdio.h>
#include "core_log.h"

// Logging hook for lib/kbm_core (InputMapper messages).
void core_log(const char* fmt, ...) {
  if (!cfg::DEBUG_UART) return;
  char buf[128];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  Serial1.print(buf);
}
