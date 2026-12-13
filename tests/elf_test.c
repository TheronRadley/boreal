#include "../elf.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void put16(uint8_t *p, uint16_t x) { p[0] = (uint8_t)x; p[1] = (uint8_t)(x >> 8); }
static void put32(uint8_t *p, uint32_t x) { for (int i = 0; i < 4; ++i) p[i] = (uint8_t)(x >> (8*i)); }
static void valid(uint8_t *b)
{
    memset(b, 0, 256);
    b[0] = 0x7f; b[1] = 'E'; b[2] = 'L'; b[3] = 'F'; b[4] = b[5] = b[6] = 1;
    put16(b + 16, 2); put16(b + 18, 3); put32(b + 20, 1);
    put32(b + 24, ELF_USER_CODE + 2); put32(b + 28, 52);
    put16(b + 40, 52); put16(b + 42, 32); put16(b + 44, 2);
    uint8_t *c = b + 52;
    put32(c, 1); put32(c + 4, 116); put32(c + 8, ELF_USER_CODE);
    put32(c + 16, 8); put32(c + 20, 8); put32(c + 24, 5); put32(c + 28, 1);
    uint8_t *d = c + 32;
    put32(d, 1); put32(d + 4, 124); put32(d + 8, ELF_USER_DATA);
    put32(d + 16, 6); put32(d + 20, 16); put32(d + 24, 6); put32(d + 28, 1);
}
int main(void)
{
    uint8_t b[256]; struct elf_image out;
    valid(b);
    assert(!elf_parse(b, 130, &out));
    assert(out.entry == ELF_USER_CODE + 2 && out.code.offset == 116 && out.has_data);
    assert(out.data.file_size == 6 && out.data.memory_size == 16);
    assert(elf_parse(b, 51, &out));
    assert(elf_parse(b, 129, &out));
    b[5] = 2; assert(elf_parse(b, 130, &out)); valid(b);
    put16(b + 18, 62); assert(elf_parse(b, 130, &out)); valid(b);
    put16(b + 16, 3); assert(elf_parse(b, 130, &out)); valid(b);
    put32(b + 28, 0xfffffff0u); assert(elf_parse(b, 130, &out)); valid(b);
    put16(b + 44, 33); assert(elf_parse(b, 130, &out)); valid(b);
    put32(b + 52 + 4, 0xfffffff0u); assert(elf_parse(b, 130, &out)); valid(b);
    put32(b + 52 + 16, 9); assert(elf_parse(b, 130, &out)); valid(b);
    put32(b + 52 + 20, 4097); assert(elf_parse(b, 130, &out)); valid(b);
    put32(b + 52 + 24, 7); assert(elf_parse(b, 130, &out)); valid(b);
    put32(b + 52 + 28, 3); assert(elf_parse(b, 130, &out)); valid(b);
    put32(b + 52 + 28, 4096); assert(elf_parse(b, 130, &out)); valid(b);
    put32(b + 24, ELF_USER_CODE + 8); assert(elf_parse(b, 130, &out)); valid(b);
    put32(b + 52 + 32, 3); assert(elf_parse(b, 130, &out)); valid(b); /* interpreter */
    put32(b + 52 + 32 + 8, ELF_USER_CODE); assert(elf_parse(b, 130, &out)); valid(b);
    put32(b + 52 + 32 + 24, 7); assert(elf_parse(b, 130, &out)); valid(b);
    assert(!elf_parse(b, 130, &out));
    puts("ELF validation tests passed");
}
