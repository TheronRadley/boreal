#ifndef BOREAL_ELF_H
#define BOREAL_ELF_H
#include <stddef.h>
#include <stdint.h>

#define ELF_USER_CODE 0x80000000u
#define ELF_USER_DATA 0x80002000u
#define ELF_USER_PAGE 4096u
struct elf_segment {
    uint32_t vaddr, offset, file_size, memory_size;
};
struct elf_image {
    uint32_t entry;
    struct elf_segment code, data;
    int has_data;
};
/* Validate a small, static ELF32/i386 executable without allocating or
   touching any user memory. Returns 0 for supported images, -1 otherwise. */
int elf_parse(const uint8_t *bytes, size_t length, struct elf_image *out);
#endif
