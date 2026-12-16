#include "elf.h"
#include <stddef.h>
#include <stdint.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    struct elf_image image;
    (void)elf_parse(data, size, &image);
    return 0;
}
