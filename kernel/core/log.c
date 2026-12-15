#include "log.h"
#include "vga.h"
#include <stddef.h>
static char data[LOG_CAPACITY];
static size_t start, count;
static void append(char c)
{
    if (count < LOG_CAPACITY) data[(start + count++) % LOG_CAPACITY] = c;
    else { data[start] = c; start = (start + 1) % LOG_CAPACITY; }
}
void log_message(const char *message)
{
    while (*message) append(*message++);
    append('\n');
}
void log_print(void)
{
    for (size_t i = 0; i < count; ++i) vga_putc(data[(start + i) % LOG_CAPACITY]);
}

size_t log_snapshot(char *out, size_t capacity)
{
    if (!out || !capacity) return 0;
    size_t copied = count < capacity - 1 ? count : capacity - 1;
    size_t skip = count - copied;
    for (size_t i = 0; i < copied; ++i) out[i] = data[(start + skip + i) % LOG_CAPACITY];
    out[copied] = '\0';
    return copied;
}
