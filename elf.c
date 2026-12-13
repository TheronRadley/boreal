#include "elf.h"

static uint16_t u16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static uint32_t u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
int elf_parse(const uint8_t *bytes, size_t length, struct elf_image *out)
{
    if (!bytes || !out || length < 52) return -1;
    if (bytes[0] != 0x7f || bytes[1] != 'E' || bytes[2] != 'L' || bytes[3] != 'F' ||
        bytes[4] != 1 || bytes[5] != 1 || bytes[6] != 1 ||
        u16(bytes + 16) != 2 || u16(bytes + 18) != 3 || u32(bytes + 20) != 1 ||
        u16(bytes + 40) != 52 || u16(bytes + 42) != 32) return -1;
    uint32_t phoff = u32(bytes + 28), entry = u32(bytes + 24);
    uint16_t phnum = u16(bytes + 44);
    if (!phnum || phnum > 32 || phoff < 52 || phoff > length ||
        (size_t)phnum * 32u > length - phoff) return -1;
    struct elf_image image = {0};
    image.entry = entry;
    int has_code = 0;
    for (unsigned int i = 0; i < phnum; ++i) {
        const uint8_t *p = bytes + phoff + i * 32u;
        uint32_t type = u32(p), offset = u32(p + 4), vaddr = u32(p + 8);
        uint32_t file_size = u32(p + 16), memory_size = u32(p + 20);
        uint32_t flags = u32(p + 24), align = u32(p + 28);
        if (type == 0 || type == 4 || type == 6) continue; /* NULL, NOTE, PHDR */
        if (type == 0x6474e551u) { if (flags & 1u) return -1; continue; } /* GNU_STACK */
        if (type != 1) return -1; /* no interpreter, dynamic linking, TLS, etc. */
        if (!memory_size || file_size > memory_size || offset > length || file_size > length - offset) return -1;
        if (align > 1 && ((align & (align - 1u)) || ((vaddr - offset) & (align - 1u)))) return -1;
        struct elf_segment segment = {vaddr, offset, file_size, memory_size};
        if (flags == 5 && vaddr >= ELF_USER_CODE && vaddr < ELF_USER_CODE + ELF_USER_PAGE &&
            memory_size <= ELF_USER_CODE + ELF_USER_PAGE - vaddr) {
            if (has_code) return -1;
            image.code = segment; has_code = 1;
        } else if (flags == 6 && vaddr >= ELF_USER_DATA && vaddr < ELF_USER_DATA + ELF_USER_PAGE &&
                   memory_size <= ELF_USER_DATA + ELF_USER_PAGE - vaddr) {
            if (image.has_data) return -1;
            image.data = segment; image.has_data = 1;
        } else return -1;
    }
    /* Do not jump into zero-filled tail, even if it lies inside p_memsz. */
    if (!has_code || entry < image.code.vaddr || entry - image.code.vaddr >= image.code.file_size) return -1;
    *out = image;
    return 0;
}
