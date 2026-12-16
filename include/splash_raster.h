#ifndef BOREAL_SPLASH_RASTER_H
#define BOREAL_SPLASH_RASTER_H
#include <stddef.h>
#include <stdint.h>

/* Pure software rasterizer; the caller owns and maps the framebuffer. Only
   little-endian XRGB8888 (bytes B,G,R,X) is supported. No mode is selected. */
struct splash_surface {
    volatile uint8_t *pixels;
    size_t size;
    uint32_t width, height, pitch;
};
struct splash_image {
    const uint8_t *rgb; /* tightly packed RGB888 */
    size_t size;
    uint32_t width, height;
};
struct splash_raster {
    struct splash_surface surface;
    uint32_t indicator_x, indicator_y, radius;
    int ready;
};
/* Invalid inputs are rejected before any pixel is modified. The buffers must
   not overlap. Image remains owned by the caller and is only read here. */
int splash_raster_begin(struct splash_raster *state, const struct splash_surface *surface,
                        const struct splash_image *image);
/* Draw one indeterminate animation frame. phase is caller-supplied, not a
   progress value. Only the indicator area is touched; no waiting or IRQ work. */
void splash_raster_frame(struct splash_raster *state, uint32_t phase);
void splash_raster_end(struct splash_raster *state);
#endif
