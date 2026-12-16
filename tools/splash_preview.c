/* Host-only illustration of the rasterizer, not a boot-mode switch. */
#include "splash_raster.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define WIDTH 800u
#define HEIGHT 600u
static uint8_t logo[384u * 256u * 3u];
static uint8_t framebuffer[WIDTH * HEIGHT * 4u];
int main(void)
{
    FILE *in = fopen("build/boreal-boot.rgb", "rb");
    if (!in || fread(logo, 1, sizeof(logo), in) != sizeof(logo) || fgetc(in) != EOF) {
        fprintf(stderr, "Could not read prepared logo\n"); return 1;
    }
    fclose(in);
    struct splash_surface surface = {framebuffer, sizeof(framebuffer), WIDTH, HEIGHT, WIDTH * 4};
    struct splash_image image = {logo, sizeof(logo), 384, 256};
    struct splash_raster state = {0};
    if (splash_raster_begin(&state, &surface, &image)) return 1;
    FILE *out = fopen("build/splash-preview.ppm", "wb");
    if (!out) return 1;
    if (fprintf(out, "P6\n%u %u\n255\n", WIDTH, HEIGHT) < 0) return 1;
    for (unsigned int i = 0; i < WIDTH * HEIGHT; ++i) {
        uint8_t rgb[3] = {framebuffer[i * 4 + 2], framebuffer[i * 4 + 1], framebuffer[i * 4]};
        if (fwrite(rgb, 1, sizeof(rgb), out) != sizeof(rgb)) return 1;
    }
    if (fclose(out)) return 1;
    puts("Host preview written to build/splash-preview.ppm (not an OS boot screenshot)");
    return 0;
}
