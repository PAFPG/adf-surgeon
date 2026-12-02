#include "utils-gfx.h"

#include <stdio.h>
#include <stdlib.h>

#include "common.h"

static const uint8_t wb13_palette[16][3] = {
  {0, 85, 170}, {255, 255, 255}, {0, 0, 34}, {255, 136, 0}, {0, 85, 170}, {255, 255, 255}, {0, 0, 34}, {255, 136, 0}, {0, 85, 170}, {255, 255, 255}, {0, 0, 34}, {255, 136, 0}, {0, 85, 170}, {255, 255, 255}, {0, 0, 34}, {255, 136, 0}};
static const uint8_t wb20_palette[16][3] = {
  {170, 170, 170}, {0, 0, 0}, {255, 255, 255}, {102, 136, 187}, {170, 170, 170}, {0, 0, 0}, {255, 255, 255}, {102, 136, 187}, {170, 170, 170}, {0, 0, 0}, {255, 255, 255}, {102, 136, 187}, {170, 170, 170}, {0, 0, 0}, {255, 255, 255}, {102, 136, 187}};
static const uint8_t magicwb_palette[16][3] = {
  {170, 170, 170}, {0, 0, 0}, {255, 255, 255}, {102, 136, 187}, {123, 123, 123}, {175, 175, 175}, {170, 144, 124}, {255, 169, 151}, {170, 170, 170}, {0, 0, 0}, {255, 255, 255}, {102, 136, 187}, {123, 123, 123}, {175, 175, 175}, {170, 144, 124}, {255, 169, 151}};

const uint8_t (*gfx_palette_rgb(gfx_palette_t palette))[3] {
    if (palette == GFX_PALETTE_WB20) return wb20_palette;
    if (palette == GFX_PALETTE_MAGICWB) return magicwb_palette;
    return wb13_palette;
}

void gfx_pixel_rgb(const uint8_t* palette, int color_count, int transparent_color,
                   uint8_t pixel, uint8_t rgb[3]) {
    int index = pixel;
    if (index == transparent_color) {
        rgb[0] = 0;
        rgb[1] = 0;
        rgb[2] = 0;
    } else if (palette && index >= 0 && index < color_count) {
        rgb[0] = palette[index * 3];
        rgb[1] = palette[index * 3 + 1];
        rgb[2] = palette[index * 3 + 2];
    } else {
        rgb[0] = 0;
        rgb[1] = 0;
        rgb[2] = 0;
    }
}

static void display_row_pixel(uint8_t rgb[3]) {
    printf("\033[48;2;%u;%u;%um ", rgb[0], rgb[1], rgb[2]);
}

static void display_condensed_pixel(uint8_t top[3], uint8_t bottom[3]) {
    printf("\033[38;2;%u;%u;%um\033[48;2;%u;%u;%um\xE2\x96\x80",
           top[0], top[1], top[2], bottom[0], bottom[1], bottom[2]);
}

void display_indexed_rgb(const uint8_t* image_data, int width, int height,
                         const uint8_t* palette, int color_count, int transparent_color,
                         int condensed) {
    int y;
    if (!image_data || width <= 0 || height <= 0) return;
    for (y = 0; y < height; y += condensed ? 2 : 1) {
        int x;
        for (x = 0; x < width; x++) {
            uint8_t top[3];
            uint8_t bottom[3];
            gfx_pixel_rgb(palette, color_count, transparent_color, image_data[y * width + x], top);
            if (condensed && y + 1 < height) {
                gfx_pixel_rgb(palette, color_count, transparent_color,
                              image_data[(y + 1) * width + x], bottom);
                display_condensed_pixel(top, bottom);
            } else if (condensed) {
                display_condensed_pixel(top, top);
            } else {
                display_row_pixel(top);
            }
        }
        printf("\033[0m\n");
    }
    printf("\033[0m");
}

void display_standard_rgb(const uint8_t* image_data, int width, int height,
                          uint8_t plane_pick, uint8_t plane_on_off,
                          gfx_palette_t palette, int condensed) {
    uint8_t* indexed;
    int      x;
    int      y;
    const uint8_t(*colors)[3] = gfx_palette_rgb(palette);

    if (!image_data || width <= 0 || height <= 0) return;
    indexed = (uint8_t*)malloc((size_t)width * (size_t)height);
    if (!indexed) return;
    for (y = 0; y < height; y++) {
        for (x = 0; x < width; x++) {
            indexed[y * width + x] = (uint8_t)((image_data[y * width + x] & plane_pick) | plane_on_off);
        }
    }
    display_indexed_rgb(indexed, width, height, &colors[0][0], 16, -1, condensed);
    free(indexed);
}