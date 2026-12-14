#ifndef BOREAL_LOG_H
#define BOREAL_LOG_H
/* Single-CPU boot/kernel log; not safe for use in interrupt handlers. */
void log_message(const char *message);
void log_print(void);
#endif
