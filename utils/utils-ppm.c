#include "utils-ppm.h"

#include <stdio.h>
#include <stdlib.h>

#include "common.h"

static int save_indexed(FILE* file, const uint8_t* image_data, int width, int height,
                        const uint8_t* palette, int color_count, int transparent_color) {
    int y;
    if (fprintf(file, "P6\n%d %d\n255\n", width, height) < 0) return 0;
    for (y = 0; y < height; y++) {
        int x;
        for (x = 0; x < width; x++) {
            uint8_t rgb[3];
            gfx_pixel_rgb(palette, color_count, transparent_color, image_data[y * width + x], rgb);
            if (fwrite(rgb, 1, sizeof(rgb), file) != sizeof(rgb)) return 0;
        }
    }
    return 1;
}

int save_indexed_as_ppm(const char* filename, const uint8_t* image_data,
                        int width, int height, const uint8_t* palette, int color_count,
                        int transparent_color) {
    FILE* file;
    int   result;
    if (!filename || !image_data || width <= 0 || height <= 0) return 0;
#ifdef __linux__
    file = fopen(filename, "wbx");
    if (!file) { perror(filename); return 0; }
#else
    file = fopen(filename, "wb");
    if (!file) return 0;
#endif
    result = save_indexed(file, image_data, width, height, palette, color_count, transparent_color);
    if (fclose(file) != 0) result = 0;
#ifdef __linux__
    if (!result) remove(filename);
#endif
    return result;
}

int save_standard_as_ppm(const char* filename, const uint8_t* image_data,
                         int width, int height, uint8_t plane_pick, uint8_t plane_on_off,
                         gfx_palette_t palette) {
    uint8_t* indexed;
    int      x;
    int      y;
    int      result;
    const uint8_t(*colors)[3] = gfx_palette_rgb(palette);

    if (!filename || !image_data || width <= 0 || height <= 0) return 0;
    indexed = (uint8_t*)malloc((size_t)width * (size_t)height);
    if (!indexed) return 0;
    for (y = 0; y < height; y++) {
        for (x = 0; x < width; x++) {
            indexed[y * width + x] = (uint8_t)((image_data[y * width + x] & plane_pick) | plane_on_off);
        }
    }
    result = save_indexed_as_ppm(filename, indexed, width, height, &colors[0][0], 16, -1);
    free(indexed);
    return result;
}