#include "log.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static char printed[LOG_CAPACITY + 1];
static size_t printed_length;
void vga_putc(char c) { assert(printed_length < LOG_CAPACITY); printed[printed_length++] = c; }
int main(void)
{
    char out[LOG_CAPACITY + 1], tiny[5] = "xxxx";
    assert(log_snapshot(NULL, 10) == 0);
    assert(log_snapshot(tiny, 0) == 0 && !strcmp(tiny, "xxxx"));
    assert(log_snapshot(out, sizeof(out)) == 0 && out[0] == '\0');
    log_message("one"); log_message("two");
    assert(log_snapshot(out, sizeof(out)) == 8 && !strcmp(out, "one\ntwo\n"));
    assert(log_snapshot(tiny, sizeof(tiny)) == 4 && !strcmp(tiny, "two\n"));
    assert(log_snapshot(tiny, 1) == 0 && tiny[0] == '\0');
    log_print();
    assert(printed_length == 8 && !memcmp(printed, "one\ntwo\n", 8));
    /* More than a full ring: snapshot is the newest bytes, in order. */
    char long_message[5001];
    for (size_t i = 0; i < sizeof(long_message) - 1; ++i) long_message[i] = (char)('A' + i % 26);
    long_message[5000] = '\0';
    log_message(long_message);
    assert(log_snapshot(out, sizeof(out)) == LOG_CAPACITY);
    assert(!memcmp(out, long_message + 5001 - LOG_CAPACITY, LOG_CAPACITY - 1));
    assert(out[LOG_CAPACITY - 1] == '\n' && out[LOG_CAPACITY] == '\0');
    assert(log_snapshot(tiny, sizeof(tiny)) == 4 && !memcmp(tiny, out + LOG_CAPACITY - 4, 4));
    printed_length = 0; log_print();
    assert(printed_length == LOG_CAPACITY && !memcmp(printed, out, LOG_CAPACITY));
    puts("Kernel log snapshot and ring tests passed");
    return 0;
}
