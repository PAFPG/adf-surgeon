#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "adf_operations.h"
#include "color.h"
#include "constants.h"
#include "globals.h"
#include "logs.h"
#include "print.h"
#include "preferences.h"
#include "utils-gfx.h"
#include "utils-ppm.h"
#include "utils.h"

#define CRESET "\e[0m"

/* Buffer parsing function - converts 232-byte buffer to preferences struct */
bool parse_preferences_buffer(const mem_buffer_t* input, preferences_t* prefs) {
    const uint8_t* buffer = input ? input->data : NULL;
    size_t         buffer_size = input ? input->size : 0;

    if (!buffer || !prefs || buffer_size < PREFERENCES_BUFFER_SIZE) {
        return false;
    }

    size_t offset = 0;

    /* Basic system settings (0-3) */
    prefs->font_height = buffer[offset++];
    prefs->printer_port = buffer[offset++];
    prefs->baud_rate = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;

    /* Timing values (4-27) */
    prefs->key_repeat_speed.tv_sec = swap_uint32_ptr_endian(&buffer[offset]);
    offset += 4;
    prefs->key_repeat_speed.tv_micro = swap_uint32_ptr_endian(&buffer[offset]);
    offset += 4;
    prefs->key_repeat_delay.tv_sec = swap_uint32_ptr_endian(&buffer[offset]);
    offset += 4;
    prefs->key_repeat_delay.tv_micro = swap_uint32_ptr_endian(&buffer[offset]);
    offset += 4;
    prefs->double_click.tv_sec = swap_uint32_ptr_endian(&buffer[offset]);
    offset += 4;
    prefs->double_click.tv_micro = swap_uint32_ptr_endian(&buffer[offset]);
    offset += 4;

    /* Pointer matrix (28-99) */
    for (int i = 0; i < POINTERSIZE; i++) {
        prefs->pointer_matrix[i] = swap_uint16_ptr_endian(&buffer[offset]);
        offset += 2;
    }

    /* Pointer settings (100-109) */
    prefs->pointer_x_offset = buffer[offset++];
    prefs->pointer_y_offset = buffer[offset++];
    prefs->color17 = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->color18 = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->color19 = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->pointer_ticks = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;

    /* Colors and settings (110-127) */
    prefs->color0 = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->color1 = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->color2 = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->color3 = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;

    prefs->view_x_offset = (int8_t)buffer[offset++];
    prefs->view_y_offset = (int8_t)buffer[offset++];
    prefs->view_init_x = (int16_t)swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->view_init_y = (int16_t)swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->enable_cli = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;

    prefs->printer_type = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;

    /* Printer filename (128-157) */
    memcpy(prefs->printer_filename, &buffer[offset], FILENAME_SIZE);
    prefs->printer_filename[FILENAME_SIZE - 1] = '\0'; /* Ensure null termination */
    offset += FILENAME_SIZE;

    /* Print format settings (158-163) */
    prefs->print_pitch = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->print_quality = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->print_spacing = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;

    /* Print settings and dimensions (164-181) */
    prefs->print_left_margin = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->print_right_margin = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->print_image = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->print_aspect = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->print_shade = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->print_threshold = (int16_t)swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->paper_size = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->paper_length = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->paper_type = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;

    /* Serial settings (182-184) */
    prefs->ser_rw_bits = buffer[offset++];
    prefs->ser_stop_buf = buffer[offset++];
    prefs->ser_par_shk = buffer[offset++];

    prefs->lace_wb = buffer[offset++];

    /* Device name (186-215) - 30 bytes */
    memcpy(prefs->prt_dev_name, &buffer[offset], FILENAME_SIZE);
    prefs->prt_dev_name[FILENAME_SIZE - 1] = '\0'; /* Ensure null termination */
    offset += FILENAME_SIZE;

    /* Pointer and view settings (216-231) */
    prefs->row_size_change = (int8_t)buffer[offset++];
    prefs->column_size_change = (int8_t)buffer[offset++];

    prefs->print_flags = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->print_max_width = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->print_max_height = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->print_density = buffer[offset++];
    prefs->print_x_offset = buffer[offset++];

    prefs->wb_width = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->wb_height = swap_uint16_ptr_endian(&buffer[offset]);
    offset += 2;
    prefs->wb_depth = buffer[offset++];
    prefs->ext_size = buffer[offset++];

    return true;
}

/* Utility functions to get human-readable names */
const char* get_printer_type_name(uint16_t printer_type) {
    switch (printer_type) {
        case CUSTOM_NAME:
            return "Custom";
        case ALPHA_P_101:
            return "Alphacom 101";
        case BROTHER_15XL:
            return "Brother 15XL";
        case CBM_MPS1000:
            return "CBM MPS1000";
        case DIAB_630:
            return "Diablo 630";
        case DIAB_ADV_D25:
            return "Diablo Advantage D25";
        case DIAB_C_150:
            return "Diablo C-150";
        case EPSON:
            return "Epson";
        case EPSON_JX_80:
            return "Epson JX-80";
        case OKIMATE_20:
            return "Okimate 20";
        case QUME_LP_20:
            return "Qume LetterPro 20";
        case HP_LASERJET:
            return "HP LaserJet";
        case HP_LASERJET_PLUS:
            return "HP LaserJet Plus";
        default:
            return "Unknown";
    }
}

const char* get_baud_rate_name(uint16_t baud_rate) {
    switch (baud_rate) {
        case BAUD_110:
            return "110";
        case BAUD_300:
            return "300";
        case BAUD_1200:
            return "1200";
        case BAUD_2400:
            return "2400";
        case BAUD_4800:
            return "4800";
        case BAUD_9600:
            return "9600";
        case BAUD_19200:
            return "19200";
        case BAUD_MIDI:
            return "31250 (MIDI)";
        default:
            return "Unknown";
    }
}

const char* get_paper_size_name(uint16_t paper_size) {
    switch (paper_size) {
        case US_LETTER:
            return "US Letter";
        case US_LEGAL:
            return "US Legal";
        case N_TRACTOR:
            return "Narrow Tractor";
        case W_TRACTOR:
            return "Wide Tractor";
        case CUSTOM:
            return "Custom";
        case EURO_A0:
            return "European A0 (841x1189mm)";
        case EURO_A1:
            return "European A1 (594x841mm)";
        case EURO_A2:
            return "European A2 (420x594mm)";
        case EURO_A3:
            return "European A3 (297x420mm)";
        case EURO_A4:
            return "European A4 (210x297mm)";
        case EURO_A5:
            return "European A5 (148x210mm)";
        case EURO_A6:
            return "European A6 (105x148mm)";
        case EURO_A7:
            return "European A7 (74x105mm)";
        case EURO_A8:
            return "European A8 (52x74mm)";
        default:
            return "Unknown";
    }
}

const char* get_serial_buffer_size_name(uint8_t buffer_size_code) {
    switch (buffer_size_code) {
        case SBUF_512:
            return "512";
        case SBUF_1024:
            return "1024";
        case SBUF_2048:
            return "2048";
        case SBUF_4096:
            return "4096";
        case SBUF_8000:
            return "8000";
        case SBUF_16000:
            return "16000";
        default:
            return "Unknown";
    }
}

const char* get_serial_parity_name(uint8_t parity_code) {
    switch (parity_code) {
        case SPARITY_NONE:
            return "None";
        case SPARITY_EVEN:
            return "Even";
        case SPARITY_ODD:
            return "Odd";
        case SPARITY_MARK:
            return "Mark";
        case SPARITY_SPACE:
            return "Space";
        default:
            return "Unknown";
    }
}

const char* get_serial_handshake_name(uint8_t handshake_code) {
    switch (handshake_code) {
        case SHSHAKE_XON:
            return "XON/XOFF";
        case SHSHAKE_RTS:
            return "RTS/CTS";
        case SHSHAKE_NONE:
            return "None";
        default:
            return "Unknown";
    }
}

static void print_preferences_header(const char* title) {
    print_header(title, C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
}

static void print_preferences_field(const char* label, const char* value) {
    print_field_label_len(label, FIELD_LEN);
    print_field_string(value ? value : "", FIELD_LEN, C_DEF, SD_NL);
}

static void print_preferences_number(const char* label, uint32_t value) {
    print_field_label_len(label, FIELD_LEN);
    print_field_number(value, FIELD_LEN, C_DEF, SD_NL);
}

static void print_preferences_signed(const char* label, int value) {
    char value_text[32];
    snprintf(value_text, sizeof(value_text), "%d", value);
    print_preferences_field(label, value_text);
}

/* Print functions for individual field types */
void print_font_height(uint8_t font_height) {
    char value[64];
    snprintf(value, sizeof(value), "%u", font_height);
    if (font_height == TOPAZ_EIGHTY) {
        snprintf(value, sizeof(value), "%u (Topaz 80-column)", font_height);
    } else if (font_height == TOPAZ_SIXTY) {
        snprintf(value, sizeof(value), "%u (Topaz 60-column)", font_height);
    }
    print_preferences_field("Font Height", value);
}

void print_printer_port(uint8_t printer_port) {
    char value[64];
    snprintf(value, sizeof(value), "%s (%u)",
             printer_port == PARALLEL_PRINTER ? "Parallel" : printer_port == SERIAL_PRINTER ? "Serial"
                                                                                            : "Unknown",
             printer_port);
    print_preferences_field("Printer Port", value);
}

void print_baud_rate(uint16_t baud_rate) {
    char value[64];
    snprintf(value, sizeof(value), "%s baud (%u)", get_baud_rate_name(baud_rate), baud_rate);
    print_preferences_field("Baud Rate", value);
}

void print_timeval(const char* name, const amiga_timeval* tv) {
    char value[64];
    snprintf(value, sizeof(value), "%u.%06u seconds", tv->tv_sec, tv->tv_micro);
    print_preferences_field(name, value);
}

void print_printer_type(uint16_t printer_type) {
    char value[64];
    snprintf(value, sizeof(value), "%s (%u)", get_printer_type_name(printer_type), printer_type);
    print_preferences_field("Printer Type", value);
}

void print_paper_size(uint16_t paper_size) {
    char value[64];
    snprintf(value, sizeof(value), "%s (0x%02X)", get_paper_size_name(paper_size), paper_size);
    print_preferences_field("Paper Size", value);
}

void print_paper_type(uint16_t paper_type) {
    char value[64];
    snprintf(value, sizeof(value), "%s (0x%02X)",
             paper_type == FANFOLD ? "Fanfold" : paper_type == SINGLE ? "Single Sheet"
                                                                      : "Unknown",
             paper_type);
    print_preferences_field("Paper Type", value);
}

void print_print_pitch(uint16_t print_pitch) {
    const char* name;
    switch (print_pitch) {
        case PICA:
            name = "Pica";
            break;
        case ELITE:
            name = "Elite";
            break;
        case FINE:
            name = "Fine";
            break;
        default:
            name = "Unknown";
            break;
    }
    {
        char value[64];
        snprintf(value, sizeof(value), "%s (0x%03X)", name, print_pitch);
        print_preferences_field("Print Pitch", value);
    }
}

void print_print_quality(uint16_t print_quality) {
    char value[64];
    snprintf(value, sizeof(value), "%s (0x%03X)",
             print_quality == DRAFT ? "Draft" : print_quality == LETTER ? "Letter"
                                                                        : "Unknown",
             print_quality);
    print_preferences_field("Print Quality", value);
}

void print_print_spacing(uint16_t print_spacing) {
    char value[64];
    snprintf(value, sizeof(value), "%s (0x%03X)",
             print_spacing == SIX_LPI ? "6 LPI" : print_spacing == EIGHT_LPI ? "8 LPI"
                                                                             : "Unknown",
             print_spacing);
    print_preferences_field("Print Spacing", value);
}

void print_print_image(uint16_t print_image) {
    char value[64];
    snprintf(value, sizeof(value), "%s (%u)",
             print_image == IMAGE_POSITIVE ? "Positive" : print_image == IMAGE_NEGATIVE ? "Negative"
                                                                                        : "Unknown",
             print_image);
    print_preferences_field("Print Image", value);
}

void print_print_aspect(uint16_t print_aspect) {
    char value[64];
    snprintf(value, sizeof(value), "%s (%u)",
             print_aspect == ASPECT_HORIZ ? "Horizontal" : print_aspect == ASPECT_VERT ? "Vertical"
                                                                                       : "Unknown",
             print_aspect);
    print_preferences_field("Print Aspect", value);
}

void print_print_shade(uint16_t print_shade) {
    const char* name;
    switch (print_shade) {
        case SHADE_BW:
            name = "Black & White";
            break;
        case SHADE_GREYSCALE:
            name = "Greyscale";
            break;
        case SHADE_COLOR:
            name = "Color";
            break;
        default:
            name = "Unknown";
            break;
    }
    {
        char value[64];
        snprintf(value, sizeof(value), "%s (%u)", name, print_shade);
        print_preferences_field("Print Shade", value);
    }
}

void print_serial_settings(uint8_t ser_rw_bits, uint8_t ser_stop_buf, uint8_t ser_par_shk) {
    /* Extract values from nibble-packed bytes */
    uint8_t read_bits = 8 - ((ser_rw_bits & SREAD_BITS) >> 4);
    uint8_t write_bits = 8 - (ser_rw_bits & SWRITE_BITS);
    uint8_t stop_bits = ((ser_stop_buf & SSTOP_BITS) >> 4) + 1;
    uint8_t buffer_size_code = ser_stop_buf & SBUFSIZE_BITS;
    uint8_t parity_code = (ser_par_shk & SPARITY_BITS) >> 4;
    uint8_t handshake_code = ser_par_shk & SHSHAKE_BITS;

    print_preferences_number("Read Bits", read_bits);
    print_preferences_number("Write Bits", write_bits);
    print_preferences_number("Stop Bits", stop_bits);
    {
        char value[64];
        snprintf(value, sizeof(value), "%s bytes", get_serial_buffer_size_name(buffer_size_code));
        print_preferences_field("Buffer Size", value);
    }
    print_preferences_field("Parity", get_serial_parity_name(parity_code));
    print_preferences_field("Handshake", get_serial_handshake_name(handshake_code));
}

void print_workbench_interlace(uint8_t lace_wb) {
    char value[64];
    snprintf(value, sizeof(value), "%s", (lace_wb & LACEWB) ? "Yes" : "No");
    if (lace_wb & LW_RESERVED) {
        strncat(value, " (Reserved bit set)", sizeof(value) - strlen(value) - 1);
    }
    {
        char full_value[96];
        snprintf(full_value, sizeof(full_value), "%s (0x%02X)", value, lace_wb);
        print_preferences_field("Workbench Interlace", full_value);
    }
}

void print_enable_cli(uint16_t enable_cli) {
    char value[128];
    snprintf(value, sizeof(value), "%s", enable_cli ? "Yes" : "No");
    if (enable_cli & SCREEN_DRAG) {
        strncat(value, " + Screen Drag", sizeof(value) - strlen(value) - 1);
    }
    if (enable_cli & MOUSE_ACCEL) {
        strncat(value, " + Mouse Acceleration", sizeof(value) - strlen(value) - 1);
    }
    {
        char full_value[160];
        snprintf(full_value, sizeof(full_value), "%s (0x%04X)", value, enable_cli);
        print_preferences_field("Enable CLI", full_value);
    }
}

void print_print_flags(uint16_t print_flags) {
    char value[64];
    snprintf(value, sizeof(value), "0x%04X", print_flags);
    print_preferences_field("Print Flags", value);

    if (print_flags & CORRECT_RED) print_preferences_field("Red", "Color correction");
    if (print_flags & CORRECT_GREEN) print_preferences_field("Green", "Color correction");
    if (print_flags & CORRECT_BLUE) print_preferences_field("Blue", "Color correction");
    if (print_flags & CENTER_IMAGE) print_preferences_field("Center image", "On paper");

    uint16_t dimension_mode = print_flags & DIMENSIONS_MASK;
    switch (dimension_mode) {
        case IGNORE_DIMENSIONS:
            print_preferences_field("Dimensions", "Ignore max width/height");
            break;
        case BOUNDED_DIMENSIONS:
            print_preferences_field("Dimensions", "Use as boundaries");
            break;
        case ABSOLUTE_DIMENSIONS:
            print_preferences_field("Dimensions", "Use as absolutes");
            break;
        case PIXEL_DIMENSIONS:
            print_preferences_field("Dimensions", "Use as printer pixels");
            break;
        case MULTIPLY_DIMENSIONS:
            print_preferences_field("Dimensions", "Use as multipliers");
            break;
        default:
            print_preferences_field("Dimensions", "Unknown");
            break;
    }
    if (print_flags & INTEGER_SCALING) print_preferences_field("Integer scaling", "On");

    uint16_t dither_mode = print_flags & DITHERING_MASK;
    switch (dither_mode) {
        case ORDERED_DITHERING:
            print_preferences_field("Dithering", "Ordered");
            break;
        case HALFTONE_DITHERING:
            print_preferences_field("Dithering", "Halftone");
            break;
        case FLOYD_DITHERING:
            print_preferences_field("Dithering", "Floyd-Steinberg");
            break;
        default:
            print_preferences_field("Dithering", "Unknown");
            break;
    }
    if (print_flags & ANTI_ALIAS) print_preferences_field("Anti-aliasing", "On");
    if (print_flags & GREY_SCALE2) print_preferences_field("Greyscale", "For hi-res monitor");
}

char* interpolate_color_to_ansi_color(uint16_t color_value) {
    /* Amiga color format: 0RGB where each component is 4 bits */
    uint8_t r = (color_value >> 8) & 0x0F;
    uint8_t g = (color_value >> 4) & 0x0F;
    uint8_t b = color_value & 0x0F;

    /* Scale 0-15 to 0-255 */
    r = (r * 255) / 15;
    g = (g * 255) / 15;
    b = (b * 255) / 15;

    /* Use ANSI escape code for RGB background */
    static char ansi_code[20];
    snprintf(ansi_code, sizeof(ansi_code), "\e[48;2;%u;%u;%um", r, g, b);
    return ansi_code;
}

void print_color_value(const char* color_name, uint16_t color_value) {
    uint8_t r = (color_value >> 8) & 0x0F;
    uint8_t g = (color_value >> 4) & 0x0F;
    uint8_t b = color_value & 0x0F;
    char    value[160];

    snprintf(value, sizeof(value), "RGB(%u,%u,%u) [0x%04X] [%s     %s]",
             r, g, b, color_value, interpolate_color_to_ansi_color(color_value), CRESET);
    print_preferences_field(color_name, value);
}

void print_pointer_matrix(const uint16_t* matrix, size_t size) {
    printf("Pointer Matrix (%zu words):\n", size);
    for (size_t i = 0; i < size; i++) {
        if (i % 8 == 0) printf("  ");
        printf("0x%04X ", matrix[i]);
        if ((i + 1) % 8 == 0) printf("\n");
    }
    if (size % 8 != 0) printf("\n");
}

void print_amiga_sprite(const preferences_t* prefs) {
    display_amiga_sprite(prefs, 0);
}

static uint8_t amiga_color_component(uint16_t color_value, unsigned int shift) {
    return (uint8_t)((((color_value >> shift) & 0x0F) * 255) / 15);
}

#define AMIGADOS_CLI_CONTENT_WIDTH 58

static void print_amigados_colors(const uint8_t foreground[3], const uint8_t background[3]) {
    printf("\033[38;2;%u;%u;%um\033[48;2;%u;%u;%um",
           foreground[0], foreground[1], foreground[2],
           background[0], background[1], background[2]);
}

static void print_amigados_fill(const uint8_t foreground[3], const uint8_t background[3], int length) {
    int index;

    print_amigados_colors(foreground, background);
    for (index = 0; index < length; index++) putchar(' ');
}

static const char* amigados_horizontal_glyph(int double_line) {
    if (!utf8) return double_line ? "=" : "-";
    return double_line ? "\xE2\x95\x90" : "\xE2\x94\x80";
}

static const char* amigados_corner_glyph(int upper, int left, int double_line) {
    if (!utf8) return "+";
    if (double_line) {
        if (upper) return left ? "\xE2\x95\x94" : "\xE2\x95\x97";
        return left ? "\xE2\x95\x9A" : "\xE2\x95\x9D";
    }
    if (upper) return left ? "\xE2\x94\x8C" : "\xE2\x94\x90";
    return left ? "\xE2\x94\x94" : "\xE2\x94\x98";
}

static const char* amigados_vertical_glyph(void) {
    return utf8 ? "\xE2\x94\x82" : "|";
}

static void print_amigados_right_gutter(const uint8_t colors[4][3], int workbench_13) {
    if (!workbench_13) print_amigados_fill(colors[1], colors[3], 1);
}

static void print_amigados_horizontal(const uint8_t colors[4][3], int workbench_13,
                                      int upper, int header_line) {
    const uint8_t* border = colors[workbench_13 && header_line ? 1 : (workbench_13 ? (upper ? 2 : 3) : 1)];
    const char*    horizontal = amigados_horizontal_glyph(header_line);
    int            index;

    print_amigados_colors(border, colors[0]);
    fputs(amigados_corner_glyph(upper, 1, header_line), stdout);
    for (index = 0; index < AMIGADOS_CLI_CONTENT_WIDTH - (workbench_13 ? 0 : 1); index++) {
        fputs(horizontal, stdout);
    }
    print_amigados_right_gutter(colors, workbench_13);
    fputs(amigados_corner_glyph(upper, 0, header_line), stdout);
    printf("\033[0m\n");
}

static void print_amigados_body(const uint8_t colors[4][3], int workbench_13,
                                const char* text, int show_cursor) {
    const uint8_t* left_border = colors[workbench_13 ? 2 : 1];
    const uint8_t* right_border = colors[workbench_13 ? 3 : 1];
    int            text_length = text ? (int)strlen(text) : 0;
    int            remaining = AMIGADOS_CLI_CONTENT_WIDTH - text_length - (workbench_13 ? 0 : 1);

    if (remaining < 0) remaining = 0;

    print_amigados_colors(left_border, colors[0]);
    fputs(amigados_vertical_glyph(), stdout);
    if (text_length > 0) {
        print_amigados_colors(colors[1], colors[0]);
        fputs(text, stdout);
    }
    if (show_cursor && remaining > 0) {
        print_amigados_colors(utf8 ? colors[3] : colors[0], utf8 ? colors[0] : colors[3]);
        fputs(utf8 ? "\xE2\x96\x88" : " ", stdout);
        remaining--;
    }
    print_amigados_fill(colors[1], colors[0], remaining);
    print_amigados_right_gutter(colors, workbench_13);
    print_amigados_colors(right_border, colors[0]);
    fputs(amigados_vertical_glyph(), stdout);
    printf("\033[0m\n");
}

static void print_amigados_title(const uint8_t colors[4][3], int workbench_13) {
    const char*    controls = utf8 ? " \xE2\x96\xA1 \xE2\x96\xA3" : (workbench_13 ? " [_] [x]" : " [o] [x]");
    const uint8_t* left_border = colors[workbench_13 ? 2 : 1];
    const uint8_t* right_border = colors[workbench_13 ? 3 : 1];
    const uint8_t* title_background = colors[workbench_13 ? 0 : 3];
    int            controls_width = utf8 ? 4 : 8;
    int            title_width = AMIGADOS_CLI_CONTENT_WIDTH - controls_width - (workbench_13 ? 0 : 1);

    print_amigados_colors(left_border, colors[0]);
    fputs(amigados_vertical_glyph(), stdout);
    print_amigados_colors(colors[1], title_background);
    fputs("AmigaDOS", stdout);
    print_amigados_fill(colors[1], title_background, title_width - (int)strlen("AmigaDOS"));
    print_amigados_colors(colors[workbench_13 ? 3 : 1], colors[workbench_13 ? 2 : 0]);
    fputs(controls, stdout);
    print_amigados_right_gutter(colors, workbench_13);
    print_amigados_colors(right_border, colors[0]);
    fputs(amigados_vertical_glyph(), stdout);
    printf("\033[0m\n");
}

void display_amigados_cli(const preferences_t* prefs, int workbench_13) {
    const uint16_t color_values[4] = {prefs->color0, prefs->color1, prefs->color2, prefs->color3};
    uint8_t        colors[4][3];
    int            index;

    if (!prefs) return;
    for (index = 0; index < 4; index++) {
        colors[index][0] = amiga_color_component(color_values[index], 8);
        colors[index][1] = amiga_color_component(color_values[index], 4);
        colors[index][2] = amiga_color_component(color_values[index], 0);
    }

    print_amigados_horizontal(colors, workbench_13, 1, 0);
    print_amigados_title(colors, workbench_13);
    print_amigados_body(colors, workbench_13,
                        "Copyright (c) 1985-1991 Commodore-Amiga, Inc.", 0);
    print_amigados_body(colors, workbench_13, "All rights reserved.", 0);
    if (workbench_13) print_amigados_body(colors, workbench_13, "Release 1.3", 0);
    print_amigados_body(colors, workbench_13, "", 1);
    for (index = 0; index < 8; index++) print_amigados_body(colors, workbench_13, "", 0);
    print_amigados_horizontal(colors, workbench_13, 0, 0);
    printf("\033[0m");
}

static void build_amiga_sprite_image(const preferences_t* prefs, uint8_t image_data[16 * 16],
                                     uint8_t palette[4 * 3]) {
    const uint16_t colors[4] = {prefs->color0, prefs->color17, prefs->color18, prefs->color19};
    int            color_index;
    int            row;

    for (color_index = 0; color_index < 4; color_index++) {
        palette[color_index * 3] = amiga_color_component(colors[color_index], 8);
        palette[color_index * 3 + 1] = amiga_color_component(colors[color_index], 4);
        palette[color_index * 3 + 2] = amiga_color_component(colors[color_index], 0);
    }

    for (row = 0; row < 16; row++) {
        uint16_t lsb_word = prefs->pointer_matrix[2 + row * 2];
        uint16_t msb_word = prefs->pointer_matrix[3 + row * 2];
        int      pixel;

        for (pixel = 0; pixel < 16; pixel++) {
            int     bit_pos = 15 - pixel;
            uint8_t lsb = (uint8_t)((lsb_word >> bit_pos) & 1);
            uint8_t msb = (uint8_t)((msb_word >> bit_pos) & 1);
            image_data[row * 16 + pixel] = (uint8_t)((msb << 1) | lsb);
        }
    }
}

void display_amiga_sprite(const preferences_t* prefs, int condensed) {
    uint8_t image_data[16 * 16];
    uint8_t palette[4 * 3];

    if (!prefs) return;
    build_amiga_sprite_image(prefs, image_data, palette);
    display_indexed_rgb(image_data, 16, 16, palette, 4, -1, condensed);
}

int save_amiga_sprite_as_ppm(const char* filename, const preferences_t* prefs) {
    uint8_t image_data[16 * 16];
    uint8_t palette[4 * 3];

    if (!prefs) return 0;
    build_amiga_sprite_image(prefs, image_data, palette);
    return save_indexed_as_ppm(filename, image_data, 16, 16, palette, 4, -1);
}

/* Main print function */
void print_preferences(const preferences_t* prefs) {
    if (!prefs) {
        log_message(LOG_ERROR, "NULL preferences pointer\n");
        return;
    }

    print_header("Amiga Preferences", C_HEADER, NULL, HDR_STYLE_DOUBLE);

    print_preferences_header("Font Settings");
    print_font_height(prefs->font_height);

    print_preferences_header("Printer Settings");
    print_printer_port(prefs->printer_port);
    print_baud_rate(prefs->baud_rate);
    print_printer_type(prefs->printer_type);
    {
        char value[FILENAME_SIZE + 3];
        snprintf(value, sizeof(value), "'%.30s'", prefs->printer_filename);
        print_preferences_field("Printer Filename", value);
        snprintf(value, sizeof(value), "'%.30s'", prefs->prt_dev_name);
        print_preferences_field("Printer Device", value);
    }

    print_preferences_header("Print Format");
    print_print_pitch(prefs->print_pitch);
    print_print_quality(prefs->print_quality);
    print_print_spacing(prefs->print_spacing);
    print_preferences_number("Left Margin (characters)", prefs->print_left_margin);
    print_preferences_number("Right Margin (characters)", prefs->print_right_margin);
    print_print_image(prefs->print_image);
    print_print_aspect(prefs->print_aspect);
    print_print_shade(prefs->print_shade);
    print_preferences_signed("Print Threshold", prefs->print_threshold);
    print_print_flags(prefs->print_flags);
    print_preferences_number("Max Width (10ths/inch)", prefs->print_max_width);
    print_preferences_number("Max Height (10ths/inch)", prefs->print_max_height);
    print_preferences_number("Print Density", prefs->print_density);
    print_preferences_number("X Offset (10ths/inch)", prefs->print_x_offset);

    print_preferences_header("Paper Settings");
    print_paper_size(prefs->paper_size);
    print_paper_type(prefs->paper_type);
    print_preferences_number("Paper Length (lines)", prefs->paper_length);

    print_preferences_header("Serial Settings");
    print_serial_settings(prefs->ser_rw_bits, prefs->ser_stop_buf, prefs->ser_par_shk);

    print_preferences_header("Timing Settings");
    print_timeval("Key Repeat Speed", &prefs->key_repeat_speed);
    print_timeval("Key Repeat Delay", &prefs->key_repeat_delay);
    print_timeval("Double Click", &prefs->double_click);
    print_preferences_number("Pointer Ticks (sensitivity)", prefs->pointer_ticks);

    print_preferences_header("Colors");
    print_color_value("Workbench Color 0", prefs->color0);
    print_color_value("Workbench Color 1", prefs->color1);
    print_color_value("Workbench Color 2", prefs->color2);
    print_color_value("Workbench Color 3", prefs->color3);
    print_color_value("Pointer Color 17", prefs->color17);
    print_color_value("Pointer Color 18", prefs->color18);
    print_color_value("Pointer Color 19", prefs->color19);

    print_preferences_header("Pointer Settings");
    print_preferences_signed("Pointer Offset X", prefs->pointer_x_offset);
    print_preferences_signed("Pointer Offset Y", prefs->pointer_y_offset);

    print_preferences_header("View Settings");
    print_preferences_signed("View Offset X", prefs->view_x_offset);
    print_preferences_signed("View Offset Y", prefs->view_y_offset);
    print_preferences_signed("View Initial X", prefs->view_init_x);
    print_preferences_signed("View Initial Y", prefs->view_init_y);

    print_preferences_header("System Settings");
    print_enable_cli(prefs->enable_cli);
    print_workbench_interlace(prefs->lace_wb);
    print_preferences_signed("Row Size Change", prefs->row_size_change);
    print_preferences_signed("Column Size Change", prefs->column_size_change);

    print_preferences_header("Workbench Override");
    print_preferences_number("Width (pixels)", prefs->wb_width);
    print_preferences_number("Height (pixels)", prefs->wb_height);
    print_preferences_number("Depth (planes)", prefs->wb_depth);

    print_preferences_header("Extension");
    print_preferences_number("Extension Size (64-byte blocks)", prefs->ext_size);
}
