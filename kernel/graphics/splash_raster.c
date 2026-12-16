#include "splash_raster.h"
#include <stddef.h>
#include <stdint.h>

/* Explicit bounds keep the calculations portable on 32-bit freestanding x86. */
#define MAX_DIMENSION 4096u
static void pixel(const struct splash_surface *s, uint32_t x, uint32_t y,
                  uint8_t r, uint8_t g, uint8_t b)
{
    volatile uint8_t *p = s->pixels + (size_t)y * s->pitch + (size_t)x * 4u;
    p[0] = b; p[1] = g; p[2] = r; p[3] = 0;
}
static int valid(const struct splash_surface *s, const struct splash_image *i)
{
    if (!s || !i || !s->pixels || !i->rgb || s->width < 64 || s->height < 64 ||
        s->width > MAX_DIMENSION || s->height > MAX_DIMENSION ||
        !i->width || !i->height || i->width > MAX_DIMENSION || i->height > MAX_DIMENSION ||
        s->pitch < s->width * 4u || (size_t)s->pitch > s->size / s->height ||
        (size_t)i->width * i->height > i->size / 3u) return 0;
    return 1;
}
int splash_raster_begin(struct splash_raster *state, const struct splash_surface *surface,
                        const struct splash_image *image)
{
    if (!state) return -1;
    state->ready = 0;
    if (!valid(surface, image)) return -1;
    state->surface = *surface;
    uint32_t max_w = surface->width * 3u / 4u, max_h = surface->height / 2u;
    uint32_t w = max_w, h = w * image->height / image->width;
    if (h > max_h) { h = max_h; w = h * image->width / image->height; }
    if (!w || !h) return -1;
    uint32_t left = (surface->width - w) / 2u, top = (surface->height - h) / 2u;
    for (uint32_t y = 0; y < surface->height; ++y)
        for (uint32_t x = 0; x < surface->width; ++x) pixel(surface, x, y, 0, 0, 0);
    for (uint32_t y = 0; y < h; ++y) {
        uint32_t sy = y * image->height / h;
        for (uint32_t x = 0; x < w; ++x) {
            uint32_t sx = x * image->width / w;
            const uint8_t *p = image->rgb + ((size_t)sy * image->width + sx) * 3u;
            pixel(surface, left + x, top + y, p[0], p[1], p[2]);
        }
    }
    /* Fit the indicator below even on the smallest accepted surface. */
    state->radius = surface->height / 40u;
    if (state->radius < 2) state->radius = 2;
    if (state->radius > 16) state->radius = 16;
    state->indicator_x = surface->width / 2u;
    state->indicator_y = top + h + (surface->height - (top + h)) / 2u;
    state->ready = 1;
    splash_raster_frame(state, 0);
    return 0;
}
void splash_raster_frame(struct splash_raster *state, uint32_t phase)
{
    if (!state || !state->ready) return;
    /* Eight small points, with a continuously moving, linearly interpolated
       brightness trail. Each update touches only these points. */
    static const int8_t dx[8] = {0, 3, 4, 3, 0, -3, -4, -3};
    static const int8_t dy[8] = {-4, -3, 0, 3, 4, 3, 0, -3};
    const struct splash_surface *s = &state->surface;
    uint32_t r = state->radius, dot = r >= 8 ? 2u : 1u;
    phase %= 64u;
    for (uint32_t n = 0; n < 8; ++n) {
        uint32_t distance = (phase + 64u - n * 8u) % 64u;
        uint8_t level = (uint8_t)(38u + (63u - distance) * 2u);
        uint32_t cx = (uint32_t)((int32_t)state->indicator_x + dx[n] * (int32_t)r / 4);
        uint32_t cy = (uint32_t)((int32_t)state->indicator_y + dy[n] * (int32_t)r / 4);
        for (int32_t y = -(int32_t)dot; y <= (int32_t)dot; ++y)
            for (int32_t x = -(int32_t)dot; x <= (int32_t)dot; ++x)
                if (x*x + y*y <= (int32_t)(dot*dot))
                    pixel(s, (uint32_t)((int32_t)cx + x), (uint32_t)((int32_t)cy + y), level, level, level);
    }
}
void splash_raster_end(struct splash_raster *state)
{
    if (state) state->ready = 0;
}
