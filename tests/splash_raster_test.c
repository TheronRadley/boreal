#include "splash_raster.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 800u
#define H 600u
#define PITCH (W * 4u + 16u)
static uint8_t memory[PITCH * H + 32u], previous[PITCH * H + 32u];
static uint8_t logo[384u * 256u * 3u];
static void invalid_inputs(void)
{
    uint8_t rgb[] = {255, 0, 0};
    struct splash_surface s = {memory + 16, PITCH * H, W, H, PITCH};
    struct splash_image i = {rgb, sizeof(rgb), 1, 1};
    struct splash_raster state = {0};
    memset(memory, 0xa5, sizeof(memory));
    memcpy(previous, memory, sizeof(memory));
    s.size--;
    assert(splash_raster_begin(&state, &s, &i) < 0);
    s.size++; s.pitch = W * 4 - 1;
    assert(splash_raster_begin(&state, &s, &i) < 0);
    s.pitch = PITCH; s.width = 4097;
    assert(splash_raster_begin(&state, &s, &i) < 0);
    s.width = W; i.size = 2;
    assert(splash_raster_begin(&state, &s, &i) < 0);
    i.size = 3; i.width = 4096; i.height = 1; i.size = 4096u * 3u;
    /* Extreme aspect ratios that round to zero are rejected without writes. */
    assert(splash_raster_begin(&state, &s, &i) < 0);
    splash_raster_frame(&state, 5);
    assert(!memcmp(memory, previous, sizeof(memory)));
}
static uint8_t *at(uint32_t x, uint32_t y) { return memory + 16u + y * PITCH + x * 4u; }
static void multiple_sizes(void)
{
    static const uint32_t sizes[][2] = {{64, 64}, {320, 200}, {1024, 768}, {1920, 1080}, {200, 600}};
    for (unsigned int n = 0; n < sizeof(sizes) / sizeof(sizes[0]); ++n) {
        uint32_t w = sizes[n][0], h = sizes[n][1];
        size_t bytes = (size_t)w * h * 4u;
        uint8_t *buffer = malloc(bytes + 32u);
        assert(buffer); memset(buffer, 0xa5, bytes + 32u);
        struct splash_surface s = {buffer + 16, bytes, w, h, w * 4};
        struct splash_image i = {logo, sizeof(logo), 384, 256};
        struct splash_raster state = {0};
        assert(splash_raster_begin(&state, &s, &i) == 0);
        for (uint32_t phase = 0; phase < 64; ++phase) splash_raster_frame(&state, phase);
        for (unsigned int j = 0; j < 16; ++j) assert(buffer[j] == 0xa5 && buffer[bytes + 16 + j] == 0xa5);
        splash_raster_end(&state);
        free(buffer);
    }
}
int main(void)
{
    FILE *f = fopen("build/boreal-boot.rgb", "rb");
    assert(f && fread(logo, 1, sizeof(logo), f) == sizeof(logo) && fgetc(f) == EOF);
    fclose(f);
    invalid_inputs();
    multiple_sizes();
    memset(memory, 0xa5, sizeof(memory));
    struct splash_surface s = {memory + 16, PITCH * H, W, H, PITCH};
    struct splash_image i = {logo, sizeof(logo), 384, 256};
    struct splash_raster state = {0};
    assert(splash_raster_begin(&state, &s, &i) == 0);
    /* 450x300 preserves the supplied 3:2 image aspect and is screen-centered. */
    assert(state.indicator_x == 400 && state.indicator_y == 525);
    assert(at(0, 0)[0] == 0 && at(0, 0)[1] == 0 && at(0, 0)[2] == 0);
    int colorful = 0;
    for (uint32_t y = 150; y < 450; ++y) for (uint32_t x = 175; x < 625; ++x) {
        uint8_t *p = at(x, y);
        if (p[1] > p[0] + 10 && p[1] > p[2] + 10) colorful = 1;
    }
    assert(colorful); /* Actual supplied green logo, not a substitute. */
    /* Exact nearest-neighbour mapping checks centering, aspect, and channels. */
    for (uint32_t y = 0; y < 300; y += 7) for (uint32_t x = 0; x < 450; x += 7) {
        const uint8_t *src = logo + ((y * 256u / 300u) * 384u + x * 384u / 450u) * 3u;
        const uint8_t *dst = at(175 + x, 150 + y);
        assert(dst[0] == src[2] && dst[1] == src[1] && dst[2] == src[0]);
    }
    for (uint32_t y = 0; y < H; ++y)
        for (uint32_t x = W * 4; x < PITCH; ++x) assert(memory[16 + y * PITCH + x] == 0xa5);
    for (unsigned int n = 0; n < 16; ++n) assert(memory[n] == 0xa5 && memory[16 + PITCH * H + n] == 0xa5);
    memcpy(previous, memory, sizeof(memory));
    splash_raster_frame(&state, 3);
    assert(memcmp(memory, previous, sizeof(memory)));
    for (uint32_t y = 0; y < H; ++y) for (uint32_t x = 0; x < W; ++x) {
        if (x + state.radius + 2 < state.indicator_x || x > state.indicator_x + state.radius + 2 ||
            y + state.radius + 2 < state.indicator_y || y > state.indicator_y + state.radius + 2)
            assert(!memcmp(at(x, y), previous + 16 + y * PITCH + x * 4, 4));
    }
    memcpy(previous, memory, sizeof(memory));
    splash_raster_end(&state);
    splash_raster_frame(&state, 30);
    assert(!memcmp(memory, previous, sizeof(memory)));
    puts("Boot splash raster, real artwork, bounds and animation tests passed");
    return 0;
}
