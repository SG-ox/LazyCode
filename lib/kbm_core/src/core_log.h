// =============================================================================
//  core_log.h : logging hook for the shared core. Each platform provides the
//  implementation (firmware: Serial1 UART, desktop: console).
// =============================================================================
#pragma once

#if defined(__GNUC__)
void core_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
#else
void core_log(const char* fmt, ...);
#endif
