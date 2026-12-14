#include "console.h"
#include "vga.h"

void console_u32(uint32_t n)
{
    char digits[10];
    unsigned int i = 0;
    do { digits[i++] = (char)('0' + n % 10); n /= 10; } while (n);
    while (i) vga_putc(digits[--i]);
}

void console_hex(uint32_t n)
{
    static const char digits[] = "0123456789ABCDEF";
    vga_puts("0x");
    for (int i = 7; i >= 0; --i) vga_putc(digits[(n >> (i * 4)) & 15]);
}
