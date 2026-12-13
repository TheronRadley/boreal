#include "log.h"
#include "vga.h"
#include <stddef.h>
#define LOG_SIZE 4096u
static char data[LOG_SIZE];
static size_t start, count;
static void append(char c)
{
    if (count < LOG_SIZE) data[(start + count++) % LOG_SIZE] = c;
    else { data[start] = c; start = (start + 1) % LOG_SIZE; }
}
void log_message(const char *message)
{
    while (*message) append(*message++);
    append('\n');
}
void log_print(void)
{
    for (size_t i = 0; i < count; ++i) vga_putc(data[(start + i) % LOG_SIZE]);
}
