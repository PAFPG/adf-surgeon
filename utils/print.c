#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif
#include "print.h"
#include "color.h"
#include "constants.h"
#include "globals.h"
#include "utils.h"

// Unicode characters for various statuses
#define UTF_OK "✔️ "        // Heavy check mark
#define UTF_ERR "✖️ "       // Heavy multiplication X
#define UTF_INFO "ℹ️ "      // Info symbol
#define UTF_WARN "⚠️ "      // Warning triangle
#define UTF_CRIT "⛔ "     // No entry
#define UTF_VIRUS "☠️ "     // Microbe emoji (needs full UTF-8 font support)
#define UTF_BUG "🐞 "      // Lady beetle (bug) emoji
#define UTF_CRITICAL "☠ "  // Skull and crossbones
#define UTF_FLOPPY "💾 "   // Floppy disk emoji

// ANSI characters for various statuses
#define ANSI_OK "[OK] "
#define ANSI_ERR "[ERR] "
#define ANSI_INFO "[INFO] "
#define ANSI_WARN "[WARN] "
#define ANSI_CRIT "[CRIT] "
#define ANSI_VIRUS "[VIRUS] "
#define ANSI_BUG "[BUG] "
#define ANSI_CRITICAL "[CRIT] "
#define ANSI_FLOPPY "[FLOPPY] "

// Define empty strings
#define C_OFF ""
#define CP_UTF8 65001

// Declare and define the global variables
const char* ICON_OK = C_OFF;        // OK icon
const char* ICON_ERR = C_OFF;       // ERROR icon
const char* ICON_INFO = C_OFF;      // INFO icon
const char* ICON_WARN = C_OFF;      // WARNING icon
const char* ICON_CRIT = C_OFF;      // CRITICAL icon
const char* ICON_VIRUS = C_OFF;     // VIRUS icon
const char* ICON_BUG = C_OFF;       // BUG icon
const char* ICON_CRITICAL = C_OFF;  // CRITICAL icon

/* Unlike the icons above, these always render something: the Unicode glyph
 * with --utf8, a plain "[OK] "/"[ERR] " marker otherwise. Use them where the
 * status marker itself carries the meaning and must not vanish. */
const char* MARKER_OK = ANSI_OK;
const char* MARKER_ERR = ANSI_ERR;
const char* MARKER_WARN = ANSI_WARN;

void enable_utf8(void) {
    if (utf8) {
#ifdef _WIN32
        SetConsoleOutputCP(CP_UTF8);
        SetConsoleCP(CP_UTF8);
#endif
        ICON_OK = UTF_OK;
        ICON_ERR = UTF_ERR;
        ICON_INFO = UTF_INFO;
        ICON_WARN = UTF_WARN;
        ICON_CRIT = UTF_CRIT;
        ICON_VIRUS = UTF_VIRUS;
        ICON_BUG = UTF_BUG;
        ICON_CRITICAL = UTF_CRITICAL;
        MARKER_OK = UTF_OK;
        MARKER_ERR = UTF_ERR;
        MARKER_WARN = UTF_WARN;
    } else {
        // ICON_OK = ANSI_OK;
        // ICON_ERR = ANSI_ERR;
        // ICON_INFO = ANSI_INFO;
        // ICON_WARN = ANSI_WARN;
        // ICON_CRIT = ANSI_CRIT;
        // ICON_VIRUS = ANSI_VIRUS;
        // ICON_BUG = ANSI_BUG;
        // ICON_CRITICAL = ANSI_CRITICAL;
    }
}

#define BOX_DBL "==============================================================================="
#define BOX_SNG "-------------------------------------------------------------------------------"
#define BOX_WAVY "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~"

void print_header(const char*    title,
                  const char*    color,
                  const char*    icon,
                  header_style_t style) {
    int term_width = 80;
    int line_len = (int)strlen(BOX_DBL);

    // Build the visible "label" = [icon + space + title] or just title
    char label[256];
    if (icon && *icon && utf8)
        snprintf(label, sizeof(label), "%s%s", icon, title);
    else
        snprintf(label, sizeof(label), "> %s <", title);

    int label_len = (int)strlen(label);
    printf("\n");

    // Clamp filler line length to console width
    if (line_len > term_width)
        line_len = term_width;

    if (label_len >= line_len - 2) {
        printf("%s%s%s\n", color ? color : "", label, color ? C_RST : "");
        return;
    }

    int pad = (line_len - label_len) / 2;
    int right = line_len - pad - label_len;

    char* style_line;
    if (style == HDR_STYLE_SINGLE) {
        style_line = BOX_SNG;
    } else if (style == HDR_STYLE_WAVY) {
        style_line = "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~";
    } else {
        style_line = BOX_DBL;
    }

    // Left dashes
    printf("%.*s", pad, style_line);

    // Title (colored if requested)
    if (color)
        printf(" %s%s%s ", color, label, C_RST);
    else
        printf(" %s ", label);

    // Right dashes
    printf("%.*s\n", right, style_line);
}

void print_disk_header(const char* adf_path) {
    print_header(adf_path, C_ADF, UTF_FLOPPY, HDR_STYLE_WAVY);
}

// ============================================================================
// Field formatting helpers (label + value rows).
// Moved here from adf_operations.c so all text output lives in print.c.
// ============================================================================

void print_field_label(const char* label) {
    printf("%s%*s%s%s", C_LBL, FIELD_LEN, label, SD_SEPARATOR, C_RST);
}

void print_field_label_nl(const char* label) {
    print_field_label(label);
    printf("\n");
}

void print_field_label_colored(const char* label, const char* color) {
    printf("%s%*s%s%s", color, FIELD_LEN, label, SD_SEPARATOR, C_RST);
}

void print_field_label_len(const char* label, size_t label_len) {
    printf("%s%*s%s%s", C_LBL, label_len, label, SD_SEPARATOR, C_RST);
}

void print_field_label_c(const char* label) {
    print_field_label_colored(label, C_LBL_C);
}

void print_field_label_len_nl(const char* label, size_t label_len) {
    print_field_label_len(label, label_len);
    printf("\n");
}

void print_field_string(const char* string, size_t string_len, const char* string_color, int mode) {
    printf("%s%-*s%s", string_color, string_len, string, C_RST);
    if (mode == SD_NL) {
        printf("\n");
    } else if (mode == SD_NOTHING) {
    } else {
        printf(SD_SEPARATOR);
    }
}

void print_field_string_preformatted(const char* string, int mode) {
    printf("%s", string);
    if (mode == SD_NL) {
        printf("\n");
    } else if (mode == SD_NOTHING) {
    } else {
        printf(SD_SEPARATOR);
    }
}

void print_sector_numbers(const uint32_t* sectors, size_t count) {
    printf("%s[", C_LBL);
    for (size_t index = 0; index < count; ++index) {
        if (index > 0) {
            printf("%s,%s", C_LBL, C_RST);
        }
        printf("%s%u%s", C_SEC, sectors[index], C_RST);
    }
    printf("%s]%s\n", C_LBL, C_RST);
}

void print_field_string_with_icon(const char* string, size_t string_len, const char* string_color, int mode, const char* icon) {
    printf("%s%s%-*s%s", string_color, icon, string_len, string, C_RST);
    if (mode == SD_NL) {
        printf("\n");
    } else if (mode == SD_NOTHING) {
    } else {
        printf(SD_SEPARATOR);
    }
}

void print_field_number(const uint32_t number, size_t field_len, const char* string_color, int mode) {
    printf("%s%-*d%s", string_color, field_len, number, C_RST);
    if (mode == SD_NL) {
        printf("\n");
    } else {
        printf(SD_SEPARATOR);
    }
}

void print_field_float(const float number, size_t field_len, const char* string_color, int mode) {
    // 2 decimal points
    printf("%s%-*.2f%s", string_color, field_len, number, C_RST);
    if (mode == SD_NL) {
        printf("\n");
    } else {
        printf(SD_SEPARATOR);
    }
}

void print_field_byte(uint8_t byte, int field_len, const char* field_color, int mode, int show_dec) {
    char   string[256];
    size_t field_size = field_len + (color * 11 * (show_dec + 1));
    snprintf(
        string,
        255,
        show_dec ? "%s%02x%s %s(%d)%s" : "%s%02x%s",
        field_color, byte, C_RST,
        field_color, byte, C_RST);
    printf("%-*s", field_size, string);
    if (mode == SD_NL) {
        printf("\n");
    } else {
        printf(SD_SEPARATOR);
    }
}

void print_field_word(const uint16_t field, size_t field_len, const char* field_color, int mode, int show_dec) {
    char hex_string[6];
    char string[256];
    // we need to compensate for ANSI color control strings
    size_t   field_size = field_len + (color * 11 * (show_dec + 1));
    uint16_t v = swap_uint16_endian(field);
    get_buffer_hex_bytes((uint8_t*)&v, 2, hex_string, sizeof(hex_string), 1, 0);

    snprintf(
        string,
        255,
        show_dec ? "%s%s%s %s(%d)%s" : "%s%s%s",
        field_color, hex_string, C_RST,
        field_color, v, C_RST);
    printf("%-*s", field_size, string);

    if (mode == SD_NL) {
        printf("\n");
    } else {
        printf(SD_SEPARATOR);
    }
}

void print_field_long(const uint32_t field, size_t field_len, const char* field_color, int mode, int show_dec) {
    char hex_string[12];
    char string[256];
    // we need to compensate for ANSI color control strings
    size_t   field_size = field_len + (color * 11 * (show_dec + 1));
    uint32_t v = swap_uint32_endian(field);
    get_long_as_hex_bytes(v, hex_string, sizeof(hex_string));
    snprintf(
        string,
        255,
        show_dec ? "%s%s%s %s(%d)%s" : "%s%s%s",
        field_color, hex_string, C_RST,
        field_color, v, C_RST);
    printf("%-*s", field_size, string);

    if (mode == SD_NL) {
        printf("\n");
    } else {
        printf(SD_SEPARATOR);
    }
}

void print_field_diff_long_core(const char* label, uint32_t field1, uint32_t field2, int show_dec, int only_diff) {
    const char* c;
    size_t      field_len = 22;
    int         diff = field1 != field2;
    if (!diff && only_diff) {
        return;
    }
    print_field_label(label);
    c = diff ? C_DIFF : C_DEF;
    print_field_long(field1, field_len, c, SD_SEP, show_dec);
    print_field_long(field2, field_len, c, SD_NL, show_dec);
}

void print_field_diff_long_core_c(const char* label, uint32_t field1, uint32_t field2, int show_dec, int only_diff) {
    const char* c;
    size_t      field_len = 22;
    int         diff = field1 != field2;
    if (!diff && only_diff) {
        return;
    }
    print_field_label_colored(label, C_LBL_C);
    c = diff ? C_DIFF : C_DEF;
    print_field_long(field1, field_len, c, SD_SEP, show_dec);
    print_field_long(field2, field_len, c, SD_NL, show_dec);
}

void print_field_diff_long(const char* label, uint32_t field1, uint32_t field2, int only_diff) {
    print_field_diff_long_core(label, field1, field2, 1, only_diff);
}

void print_field_diff_byte(const char* label, uint8_t field1, uint8_t field2, int show_dec, int only_diff) {
    const char* c;
    size_t      label_len = 22;
    size_t      field_len = 22;
    int         diff = field1 != field2;
    if (!diff && only_diff) {
        return;
    }
    print_field_label(label);
    c = diff ? C_DIFF : C_DEF;
    print_field_byte(field1, field_len, c, SD_SEP, show_dec);
    print_field_byte(field2, field_len, c, SD_NL, show_dec);
}

void print_field_diff_string(const char* label, const char* string1, const char* string2, int only_diff) {
    const char* c;
    size_t      label_len = 22;
    size_t      field_len = 22;
    int         diff = strcmp(string1, string2) != 0;
    if (!diff && only_diff) {
        return;
    }
    print_field_label(label);
    c = diff ? C_DIFF : C_DEF;
    print_field_string(string1, field_len, c, SD_SEP);
    print_field_string(string2, field_len, c, SD_NL);
}

void print_field_diff_string_c(const char* label, const char* string1, const char* string2, int only_diff) {
    const char* c;
    size_t      label_len = 22;
    size_t      field_len = 22;
    int         diff = strcmp(string1, string2) != 0;
    if (!diff && only_diff) {
        return;
    }
    print_field_label_colored(label, C_LBL_C);
    c = diff ? C_DIFF : C_DEF;
    print_field_string(string1, field_len, c, SD_SEP);
    print_field_string(string2, field_len, c, SD_NL);
}

void print_field_diff_number(const char* label, uint32_t field1, uint32_t field2, int only_diff) {
    const char* c;
    size_t      field_len = 22;
    int         diff = field1 != field2;
    if (!diff && only_diff) {
        return;
    }
    print_field_label(label);
    c = diff ? C_DIFF : C_DEF;
    print_field_number(field1, field_len, c, SD_SEP);
    print_field_number(field2, field_len, c, SD_NL);
}

void print_field_diff_long_hex(const char* label, uint32_t field1, uint32_t field2, int only_diff) {
    print_field_diff_long_core(label, field1, field2, 0, only_diff);
}

void print_field_diff_long_hex_c(const char* label, uint32_t field1, uint32_t field2, int only_diff) {
    print_field_diff_long_core_c(label, field1, field2, 0, only_diff);
}

void print_hash_table_diff(const char* label, uint32_t* table1, uint32_t* table2, size_t table_size, int only_diff) {
    size_t field_len = 22;
    int    diff = 0;
    for (size_t i = 0; i < table_size; i++) {
        if (table1[i] != table2[i]) {
            diff = 1;
            break;
        }
    }
    if (!diff && only_diff) {
        return;
    }

    print_field_label(label);
    printf("%s[", C_LBL);
    for (size_t i = 0; i < table_size; i++) {
        if (i > 0) {
            printf("%s,%s", C_LBL, C_RST);
        }
        printf("%s%d%s", table1[i] != table2[i] ? C_DIFF : C_UN, swap_uint32_endian(table1[i]), C_RST);
    }
    printf("%s]%s\n", C_LBL, C_RST);

    printf("%*s: [", field_len + 8, C_LBL);
    for (size_t i = 0; i < table_size; i++) {
        if (i > 0) {
            printf("%s,%s", C_LBL, C_RST);
        }
        printf("%s%d%s", table1[i] != table2[i] ? C_DIFF : C_UN, swap_uint32_endian(table2[i]), C_RST);
    }
    printf("%s]%s\n", C_LBL, C_RST);
}
