#ifndef BOREAL_BOOT_FRAMEBUFFER_H
#define BOREAL_BOOT_FRAMEBUFFER_H
#include <stddef.h>
#include <stdint.h>

struct boot_framebuffer {
    uint32_t address, size, width, height, pitch;
};
/* Extract a bounded physical reservation even for an unsupported pixel format.
   Does not prove the range is safe to map or use for graphics. */
int boot_framebuffer_region(const uint8_t *info, size_t length, uint32_t *address, uint32_t *size);
/* Decode the Multiboot 1 framebuffer fields. This does not probe or map
   hardware. Only 32-bit physical, little-endian XRGB8888 is accepted.
   Output remains unchanged on failure. The caller must supply at least the
   indicated number of readable boot-info bytes. */
int boot_framebuffer_parse(const uint8_t *info, size_t length, struct boot_framebuffer *out);
#endif
