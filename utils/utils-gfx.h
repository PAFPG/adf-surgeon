#ifndef UTILS_GFX_H
#define UTILS_GFX_H

#include <stdint.h>

typedef enum
{
    GFX_PALETTE_WB13,
    GFX_PALETTE_WB20,
    GFX_PALETTE_MAGICWB
} gfx_palette_t;

const uint8_t (*gfx_palette_rgb(gfx_palette_t palette))[3];
void gfx_pixel_rgb(const uint8_t* palette, int color_count, int transparent_color,
                   uint8_t pixel, uint8_t rgb[3]);
void display_indexed_rgb(const uint8_t* image_data, int width, int height,
                         const uint8_t* palette, int color_count, int transparent_color,
                         int condensed);
void display_standard_rgb(const uint8_t* image_data, int width, int height,
                          uint8_t plane_pick, uint8_t plane_on_off,
                          gfx_palette_t palette, int condensed);

#endif