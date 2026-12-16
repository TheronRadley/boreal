#include "boot_framebuffer.h"
#include <stdint.h>
#include <stddef.h>

#define MB_FRAMEBUFFER (1u << 12)
#define MB_FRAMEBUFFER_END 116u
#define MAX_DIMENSION 4096u
#define MAX_FRAMEBUFFER_SIZE (64u * 1024u * 1024u)

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
int boot_framebuffer_region(const uint8_t *info, size_t length, uint32_t *address, uint32_t *size)
{
    if (!info || !address || !size || length < 4 || !(get32(info) & MB_FRAMEBUFFER) || length < 108)
        return -1;
    uint32_t base = get32(info + 88), high = get32(info + 92);
    uint32_t pitch = get32(info + 96), height = get32(info + 104);
    if (high || !base || !height || !pitch || height > MAX_DIMENSION ||
        pitch > MAX_FRAMEBUFFER_SIZE / height) return -1;
    uint32_t bytes = pitch * height;
    if (base > UINT32_MAX - (bytes - 1u)) return -1;
    *address = base; *size = bytes;
    return 0;
}
int boot_framebuffer_parse(const uint8_t *info, size_t length, struct boot_framebuffer *out)
{
    uint32_t address, size;
    if (!out || length < MB_FRAMEBUFFER_END || boot_framebuffer_region(info, length, &address, &size)) return -1;
    uint32_t pitch = get32(info + 96), width = get32(info + 100), height = get32(info + 104);
    /* Multiboot RGB type 1, exactly B,G,R,X byte layout; reject indexed,
       text, 24-bit, masks with other order or width, and high 64-bit addresses. */
    if (address < 0x100000u || info[108] != 32 || info[109] != 1 ||
        info[110] != 16 || info[111] != 8 || info[112] != 8 || info[113] != 8 ||
        info[114] != 0 || info[115] != 8 || width < 64 || height < 64 ||
        width > MAX_DIMENSION || height > MAX_DIMENSION || pitch < width * 4u) return -1;
    out->address = address; out->size = size; out->width = width; out->height = height; out->pitch = pitch;
    return 0;
}
