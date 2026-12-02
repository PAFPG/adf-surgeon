#ifndef UTILS_PPM_H
#define UTILS_PPM_H

#include <stdint.h>

#include "utils-gfx.h"

int save_indexed_as_ppm(const char* filename, const uint8_t* image_data,
                        int width, int height, const uint8_t* palette, int color_count,
                        int transparent_color);
int save_standard_as_ppm(const char* filename, const uint8_t* image_data,
                         int width, int height, uint8_t plane_pick, uint8_t plane_on_off,
                         gfx_palette_t palette);

#endif