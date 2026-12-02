#ifndef PRINT_H
#define PRINT_H

#include <stddef.h>
#include <stdint.h>

extern const char* ICON_OK;
extern const char* ICON_ERR;
extern const char* ICON_INFO;
extern const char* ICON_WARN;
extern const char* ICON_CRIT;
extern const char* ICON_VIRUS;
extern const char* ICON_BUG;
extern const char* ICON_CRITICAL;

/* Always non-empty status markers: Unicode with --utf8, "[OK] "/"[ERR] "/"[WARN] " otherwise. */
extern const char* MARKER_OK;
extern const char* MARKER_ERR;
extern const char* MARKER_WARN;

// Header styles
typedef enum
{
    HDR_STYLE_DOUBLE,   // "========== Title =========="
    HDR_STYLE_SINGLE,   // "------------- SubTitle -------------"
    HDR_STYLE_WAVY,     // "~~~~~~~~~~~~~ Title ~~~~~~~~~~~~"
    HDR_STYLE_BRACKET,  // "[========== Title ==========]"
    HDR_STYLE_BOX       // "══════════ Title ══════════" (UTF-8)
} header_style_t;

void print_header(const char*    title,
                  const char*    color,
                  const char*    icon,
                  header_style_t style);
void enable_utf8(void);
void print_disk_header(const char* adf_path);

// Field formatting helpers (label + value rows). Definitions in print.c.
void print_field_label(const char* label);
void print_field_label_nl(const char* label);
void print_field_label_colored(const char* label, const char* color);
void print_field_label_len(const char* label, size_t label_len);
void print_field_label_c(const char* label);
void print_field_label_len_nl(const char* label, size_t label_len);

void print_field_string(const char* string, size_t string_len, const char* string_color, int mode);
/* Prints a value that already carries its own colour escapes, so it is emitted
 * verbatim without colouring or width padding. */
void print_field_string_preformatted(const char* string, int mode);
void print_field_string_with_icon(const char* string, size_t string_len, const char* string_color, int mode, const char* icon);
void print_field_number(const uint32_t number, size_t field_len, const char* string_color, int mode);
void print_field_float(const float number, size_t field_len, const char* string_color, int mode);
void print_field_byte(uint8_t byte, int field_len, const char* field_color, int mode, int show_dec);
void print_field_word(const uint16_t field, size_t field_len, const char* field_color, int mode, int show_dec);
void print_field_long(const uint32_t field, size_t field_len, const char* field_color, int mode, int show_dec);
void print_sector_numbers(const uint32_t* sectors, size_t count);

void print_field_diff_long_core(const char* label, uint32_t field1, uint32_t field2, int show_dec, int only_diff);
void print_field_diff_long_core_c(const char* label, uint32_t field1, uint32_t field2, int show_dec, int only_diff);
void print_field_diff_long(const char* label, uint32_t field1, uint32_t field2, int only_diff);
void print_field_diff_byte(const char* label, uint8_t field1, uint8_t field2, int show_dec, int only_diff);
void print_field_diff_string(const char* label, const char* string1, const char* string2, int only_diff);
void print_field_diff_string_c(const char* label, const char* string1, const char* string2, int only_diff);
void print_field_diff_number(const char* label, uint32_t field1, uint32_t field2, int only_diff);
void print_field_diff_long_hex(const char* label, uint32_t field1, uint32_t field2, int only_diff);
void print_field_diff_long_hex_c(const char* label, uint32_t field1, uint32_t field2, int only_diff);

void print_hash_table_diff(const char* label, uint32_t* table1, uint32_t* table2, size_t table_size, int only_diff);

#endif  // PRINT_H