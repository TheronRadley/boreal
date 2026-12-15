#ifndef BOREAL_LOG_H
#define BOREAL_LOG_H
#include <stddef.h>
#define LOG_CAPACITY 4096u
/* Single-CPU boot/kernel log; not safe for use in interrupt handlers. */
void log_message(const char *message);
void log_print(void);
/* Copy the newest bytes that fit, NUL-terminated. Does not alter the log.
   Returns bytes copied; capacity zero or NULL output returns zero. */
size_t log_snapshot(char *out, size_t capacity);
#endif
