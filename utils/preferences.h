#ifndef PREFERENCES_H
#define PREFERENCES_H

#include <stdint.h>
#include <stdbool.h>

#include "entities/mem_buffer.h"

/* Size definitions */
#define FILENAME_SIZE 30               /* Filename size */
#define DEVNAME_SIZE 16                /* Device-name size */
#define POINTERSIZE ((1 + 16 + 1) * 2) /* Size of Pointer data buffer */
#define PREFERENCES_BUFFER_SIZE 232    /* Total preferences buffer size */

/* Font size definitions */
#define TOPAZ_EIGHTY 8
#define TOPAZ_SIXTY 9

/* Workbench Interlace flags */
#define LACEWB (1 << 0)
#define LW_RESERVED 1 /* internal use only */

/* Enable_CLI flags */
#define SCREEN_DRAG (1 << 14)
#define MOUSE_ACCEL (1L << 15)

/* PrinterPort values */
#define PARALLEL_PRINTER 0x00
#define SERIAL_PRINTER 0x01

/* BaudRate values */
#define BAUD_110 0x00
#define BAUD_300 0x01
#define BAUD_1200 0x02
#define BAUD_2400 0x03
#define BAUD_4800 0x04
#define BAUD_9600 0x05
#define BAUD_19200 0x06
#define BAUD_MIDI 0x07

/* PaperType values */
#define FANFOLD 0x00
#define SINGLE 0x80

/* PrintPitch values */
#define PICA 0x000
#define ELITE 0x400
#define FINE 0x800

/* PrintQuality values */
#define DRAFT 0x000
#define LETTER 0x100

/* PrintSpacing values */
#define SIX_LPI 0x000
#define EIGHT_LPI 0x200

/* Print Image values */
#define IMAGE_POSITIVE 0x00
#define IMAGE_NEGATIVE 0x01

/* PrintAspect values */
#define ASPECT_HORIZ 0x00
#define ASPECT_VERT 0x01

/* PrintShade values */
#define SHADE_BW 0x00
#define SHADE_GREYSCALE 0x01
#define SHADE_COLOR 0x02

/* PaperSize values (all paper sizes have a zero in the lowest nybble) */
#define US_LETTER 0x00
#define US_LEGAL 0x10
#define N_TRACTOR 0x20
#define W_TRACTOR 0x30
#define CUSTOM 0x40

/* European paper sizes for V36+ */
#define EURO_A0 0x50 /* European size A0: 841 x 1189 */
#define EURO_A1 0x60 /* European size A1: 594 x 841 */
#define EURO_A2 0x70 /* European size A2: 420 x 594 */
#define EURO_A3 0x80 /* European size A3: 297 x 420 */
#define EURO_A4 0x90 /* European size A4: 210 x 297 */
#define EURO_A5 0xA0 /* European size A5: 148 x 210 */
#define EURO_A6 0xB0 /* European size A6: 105 x 148 */
#define EURO_A7 0xC0 /* European size A7: 74 x 105 */
#define EURO_A8 0xD0 /* European size A8: 52 x 74 */

/* PrinterType values */
#define CUSTOM_NAME 0x00
#define ALPHA_P_101 0x01
#define BROTHER_15XL 0x02
#define CBM_MPS1000 0x03
#define DIAB_630 0x04
#define DIAB_ADV_D25 0x05
#define DIAB_C_150 0x06
#define EPSON 0x07
#define EPSON_JX_80 0x08
#define OKIMATE_20 0x09
#define QUME_LP_20 0x0A
#define HP_LASERJET 0x0B
#define HP_LASERJET_PLUS 0x0C

/* Serial Input Buffer Sizes */
#define SBUF_512 0x00
#define SBUF_1024 0x01
#define SBUF_2048 0x02
#define SBUF_4096 0x03
#define SBUF_8000 0x04
#define SBUF_16000 0x05

/* Serial Bit Masks */
#define SREAD_BITS 0xF0 /* for SerRWBits */
#define SWRITE_BITS 0x0F

#define SSTOP_BITS 0xF0 /* for SerStopBuf */
#define SBUFSIZE_BITS 0x0F

#define SPARITY_BITS 0xF0 /* for SerParShk */
#define SHSHAKE_BITS 0x0F

/* Serial Parity values (upper nibble) */
#define SPARITY_NONE 0
#define SPARITY_EVEN 1
#define SPARITY_ODD 2
#define SPARITY_MARK 3  /* V36+ */
#define SPARITY_SPACE 4 /* V36+ */

/* Serial Handshake Mode values (lower nibble) */
#define SHSHAKE_XON 0
#define SHSHAKE_RTS 1
#define SHSHAKE_NONE 2

/* PrintFlags bit definitions */
#define CORRECT_RED 0x0001   /* color correct red shades */
#define CORRECT_GREEN 0x0002 /* color correct green shades */
#define CORRECT_BLUE 0x0004  /* color correct blue shades */
#define CENTER_IMAGE 0x0008  /* center image on paper */

#define IGNORE_DIMENSIONS 0x0000   /* ignore max width/height settings */
#define BOUNDED_DIMENSIONS 0x0010  /* use max width/height as boundaries */
#define ABSOLUTE_DIMENSIONS 0x0020 /* use max width/height as absolutes */
#define PIXEL_DIMENSIONS 0x0040    /* use max width/height as prt pixels */
#define MULTIPLY_DIMENSIONS 0x0080 /* use max width/height as multipliers */

#define INTEGER_SCALING 0x0100 /* force integer scaling */

#define ORDERED_DITHERING 0x0000  /* ordered dithering */
#define HALFTONE_DITHERING 0x0200 /* halftone dithering */
#define FLOYD_DITHERING 0x0400    /* Floyd-Steinberg dithering */

#define ANTI_ALIAS 0x0800  /* anti-alias image */
#define GREY_SCALE2 0x1000 /* for use with hi-res monitor */

/* Masks for checking bits */
#define CORRECT_RGB_MASK (CORRECT_RED | CORRECT_GREEN | CORRECT_BLUE)
#define DIMENSIONS_MASK (BOUNDED_DIMENSIONS | ABSOLUTE_DIMENSIONS | PIXEL_DIMENSIONS | MULTIPLY_DIMENSIONS)
#define DITHERING_MASK (HALFTONE_DITHERING | FLOYD_DITHERING)

/* Amiga timeval structure for timing values */
typedef struct
{
    uint32_t tv_sec;   /* seconds */
    uint32_t tv_micro; /* microseconds */
} amiga_timeval;

/* Preferences structure with standard types - packed to match Amiga layout */
#pragma pack(push, 1)
typedef struct
{
    /* Basic system settings (0-3) */
    uint8_t  font_height;  /* 0 (0x00) - height for system default font */
    uint8_t  printer_port; /* 1 (0x01) - printer port connection */
    uint16_t baud_rate;    /* 2-3 (0x02-0x03) - baud rate for the serial port */

    /* Timing settings (4-27) */
    amiga_timeval key_repeat_speed; /* 4-11 (0x04-0x0B) - repeat speed for keyboard */
    amiga_timeval key_repeat_delay; /* 12-19 (0x0C-0x13) - delay before keys repeat */
    amiga_timeval double_click;     /* 20-27 (0x14-0x1B) - interval allowed between clicks */

    /* Pointer matrix data (28-99) - 72 bytes */
    uint16_t pointer_matrix[POINTERSIZE]; /* 28-99 (0x1C-0x63) - definition of pointer sprite */

    int8_t   pointer_x_offset; /* 100 (0x64) - X-Offset for active 'bit' */
    int8_t   pointer_y_offset; /* 101 (0x65) - Y-Offset for active 'bit' */
    uint16_t color17;          /* 102-103 (0x66-0x67) - pointer color 17 */
    uint16_t color18;          /* 104-105 (0x68-0x69) - pointer color 18 */
    uint16_t color19;          /* 106-107 (0x6A-0x6B) - pointer color 19 */
    uint16_t pointer_ticks;    /* 108-109 (0x6C-0x6D) - sensitivity of the pointer */

    /* Colors and settings (110-127) - 18 bytes */
    uint16_t color0; /* 110-111 (0x6E-0x6F) - workbench color 0 */
    uint16_t color1; /* 112-113 (0x70-0x71) - workbench color 1 */
    uint16_t color2; /* 114-115 (0x72-0x73) - workbench color 2 */
    uint16_t color3; /* 116-117 (0x74-0x75) - workbench color 3 */

    int8_t   view_x_offset; /* 118 (0x76) - offset for top lefthand corner */
    int8_t   view_y_offset; /* 119 (0x77) - Y dimension offset */
    int16_t  view_init_x;   /* 120-121 (0x78-0x79) - view initial X offset value */
    int16_t  view_init_y;   /* 122-123 (0x7A-0x7B) - view initial Y offset value */
    uint16_t enable_cli;    /* 124-125 (0x7C-0x7D) - CLI availability switch */

    uint16_t printer_type; /* 126-127 (0x7E-0x7F) - printer type */
    /* Printer filename (128-157) - 30 bytes */
    char printer_filename[FILENAME_SIZE]; /* 128-157 (0x80-0x9D) - file for printer */

    uint16_t print_pitch;   /* 158-159 (0x9E-0x9F) - print pitch */
    uint16_t print_quality; /* 160-161 (0xA0-0xA1) - print quality */
    uint16_t print_spacing; /* 162-163 (0xA2-0xA3) - number of lines per inch */

    /* Print settings and dimensions (164-191) - 28 bytes */
    uint16_t print_left_margin;  /* 164-165 (0xA4-0xA5) - left margin in characters */
    uint16_t print_right_margin; /* 166-167 (0xA6-0xA7) - right margin in characters */
    uint16_t print_image;        /* 168-169 (0xA8-0xA9) - positive or negative */
    uint16_t print_aspect;       /* 170-171 (0xAA-0xAB) - horizontal or vertical */
    uint16_t print_shade;        /* 172-173 (0xAC-0xAD) - b&w, half-tone, or color */
    int16_t  print_threshold;    /* 174-175 (0xAE-0xAF) - darkness ctrl for b/w dumps */
    uint16_t paper_size;         /* 176-177 (0xB0-0xB1) - paper size */
    uint16_t paper_length;       /* 178-179 (0xB2-0xB3) - paper length in number of lines */
    uint16_t paper_type;         /* 180-181 (0xB4-0xB5) - continuous or single sheet */

    uint8_t ser_rw_bits;  /* 182 (0xB6) - read/write bits configuration */
    uint8_t ser_stop_buf; /* 183 (0xB7) - stop bits and buffer size */
    uint8_t ser_par_shk;  /* 184 (0xB8) - parity and handshake */

    uint8_t lace_wb; /* 185 (0xB9) - workbench interlace setting */

    /* Device name (186-215) - 30 bytes */
    char prt_dev_name[FILENAME_SIZE]; /* 186-215 (0xBA-0xD7) - printer device name */

    /* Pointer and view settings (216-231) - 16 bytes */
    int8_t row_size_change;    /* 216 (0xD8) - affect NormalDisplayRows */
    int8_t column_size_change; /* 217 (0xD9) - affect NormalDisplayColumns */

    uint16_t print_flags;      /* 218-219 (0xDA-0xDB) - user preference flags */
    uint16_t print_max_width;  /* 220-221 (0xDC-0xDD) - max width in 10ths/inch */
    uint16_t print_max_height; /* 222-223 (0xDE-0xDF) - max height in 10ths/inch */
    uint8_t  print_density;    /* 224 (0xE0) - print density */
    uint8_t  print_x_offset;   /* 225 (0xE1) - X offset in 10ths/inch */

    uint16_t wb_width;  /* 226-227 (0xE2-0xE3) - override default workbench width */
    uint16_t wb_height; /* 228-229 (0xE4-0xE5) - override default workbench height */
    uint8_t  wb_depth;  /* 230 (0xE6) - override default workbench depth */
    uint8_t  ext_size;  /* 231 (0xE7) - extension size in 64-byte blocks */

} preferences_t;
#pragma pack(pop)

/* Function prototypes */

/* Core parsing function */
bool parse_preferences_buffer(const mem_buffer_t* input, preferences_t* prefs);

/* Print functions for individual field types */
void print_font_height(uint8_t font_height);
void print_printer_port(uint8_t printer_port);
void print_baud_rate(uint16_t baud_rate);
void print_timeval(const char* name, const amiga_timeval* tv);
void print_printer_type(uint16_t printer_type);
void print_paper_size(uint16_t paper_size);
void print_paper_type(uint16_t paper_type);
void print_print_pitch(uint16_t print_pitch);
void print_print_quality(uint16_t print_quality);
void print_print_spacing(uint16_t print_spacing);
void print_print_image(uint16_t print_image);
void print_print_aspect(uint16_t print_aspect);
void print_print_shade(uint16_t print_shade);
void print_serial_settings(uint8_t ser_rw_bits, uint8_t ser_stop_buf, uint8_t ser_par_shk);
void print_workbench_interlace(uint8_t lace_wb);
void print_enable_cli(uint16_t enable_cli);
void print_print_flags(uint16_t print_flags);
void print_color_value(const char* color_name, uint16_t color_value);
void print_pointer_matrix(const uint16_t* matrix, size_t size);
void print_amiga_sprite(const preferences_t* prefs);
void display_amiga_sprite(const preferences_t* prefs, int condensed);
void display_amigados_cli(const preferences_t* prefs, int workbench_13);
int  save_amiga_sprite_as_ppm(const char* filename, const preferences_t* prefs);

/* Main print function */
void print_preferences(const preferences_t* prefs);

/* Utility functions */
const char* get_printer_type_name(uint16_t printer_type);
const char* get_baud_rate_name(uint16_t baud_rate);
const char* get_paper_size_name(uint16_t paper_size);
const char* get_serial_buffer_size_name(uint8_t buffer_size_code);
const char* get_serial_parity_name(uint8_t parity_code);
const char* get_serial_handshake_name(uint8_t handshake_code);

#endif /* PREFERENCES_H */