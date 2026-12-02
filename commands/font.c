#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../utils/adf_file_matching.h"
#include "../utils/adf_operations.h"
#include "../utils/color.h"
#include "../utils/common.h"
#include "../utils/constants.h"
#include "../utils/font.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/print.h"
#include "../utils/utils-file.h"
#include "../utils/utils-gfx.h"
#include "show_format.h"

#define CMD_FONT "font"
#ifdef __linux__
#define FONT_INPUT "<font-file> [text] | <adf>"
#define FONT_INPUT_HELP "  font-file = local .font file or TextFont descriptor\n  adf = raw .adf image\n"
#define FONT_IMAGE_EXAMPLE "  show font disk.adf 'Fonts/*.font' = show matching fonts in the image\n"
#else
#define FONT_INPUT "<font-file-pattern> [text] | <image-pattern>"
#define FONT_INPUT_HELP                                                                     \
    "  font-file-pattern = local .font file, TextFont descriptor, directory, or wildcard\n" \
    "  image-pattern = ADF/EADF/DMS/IPF file, directory, or wildcard\n"
#define FONT_IMAGE_EXAMPLE "  show font disks/*.adf Fonts/*.font = show matching fonts in every image\n"
#endif
#define CMD_FONT_PARAMS FONT_INPUT " <amiga_file_pattern> [text] [--verbose] [--hi-res] [--inverse] [--save-as-pbm]"
#define CMD_FONT_PARAMS_VALUES                                              \
    FONT_INPUT_HELP                                                         \
    "  " PARAM_AMIGA_FILE_PATTERN                                           \
    "  text = text to render (default: Abc)\n"                              \
    "  --verbose, -v = show font metadata and the graphical preview\n"      \
    "  --hi-res = show only the preview with doubled vertical resolution\n" \
    "  --inverse = invert preview colors in the console and PBM files\n"    \
    "  --save-as-pbm = save each font-size preview as a PBM file\n"
#define CMD_FONT_DESC "Display an Amiga bitmap font from a .font file, TextFont descriptor, or ADF image"
#define CMD_FONT_EXAMPLE                                                                              \
    "  show font Helvetica.font --verbose = show font details and a preview\n"                        \
    "  show font Helvetica/18 --hi-res = show a single TextFont descriptor\n"                         \
    "  show font Helvetica.font Hello --hi-res = render text in high resolution\n" FONT_IMAGE_EXAMPLE \
    "  show font disk.adf Fonts/Helvetica.font --save-as-pbm = export previews as PBM\n"

typedef struct
{
    int         hi_res;
    int         inverse;
    int         save_as_pbm;
    const char* text;
} FontOptions;

static const uint8_t font_palette[] = {
  0, 0, 0,
  255, 255, 255};
static const uint8_t font_palette_inverse[] = {
  255, 255, 255,
  0, 0, 0};

static void append_flag(char* out, size_t out_size, int* first, const char* name) {
    size_t len = strlen(out);
    if (len >= out_size) return;
    snprintf(out + len, out_size - len, "%s%s", *first ? "" : " | ", name);
    *first = 0;
}

static void format_style_flags(uint8_t style, char* out, size_t out_size) {
    int first = 1;
    out[0] = '\0';
    if (style == 0) {
        snprintf(out, out_size, "Normal");
        return;
    }
    if (style & 0x01) append_flag(out, out_size, &first, "Underlined");
    if (style & 0x02) append_flag(out, out_size, &first, "Bold");
    if (style & 0x04) append_flag(out, out_size, &first, "Italic");
    if (style & 0x08) append_flag(out, out_size, &first, "Extended");
    if (style & 0x40) append_flag(out, out_size, &first, "ColorFont");
    if (style & 0x80) append_flag(out, out_size, &first, "Tagged");
}

static void format_font_flags(uint8_t flags, char* out, size_t out_size) {
    int first = 1;
    out[0] = '\0';
    if (flags == 0) {
        snprintf(out, out_size, "None");
        return;
    }
    if (flags & 0x01) append_flag(out, out_size, &first, "RomFont");
    if (flags & 0x02) append_flag(out, out_size, &first, "DiskFont");
    if (flags & 0x04) append_flag(out, out_size, &first, "RevPath");
    if (flags & 0x08) append_flag(out, out_size, &first, "TallDot");
    if (flags & 0x10) append_flag(out, out_size, &first, "WideDot");
    if (flags & 0x20) append_flag(out, out_size, &first, "Proportional");
    if (flags & 0x40) append_flag(out, out_size, &first, "Designed");
    if (flags & 0x80) append_flag(out, out_size, &first, "Removed");
}

static void print_font_field(const char* label, const char* value) {
    print_field_label(label);
    print_field_string(value ? value : "", FIELD_LEN, C_DEF, SD_NL);
}

static void print_font_field_fmt(const char* label, const char* format, ...) {
    char    value[128];
    va_list args;
    va_start(args, format);
    vsnprintf(value, sizeof(value), format, args);
    va_end(args);
    print_font_field(label, value);
}

static void font_output_base(const char* path, char* output, size_t output_size) {
    const char* name = path;
    const char* slash = strrchr(path, '/');
    const char* backslash = strrchr(path, '\\');
    char*       dot;

    if (slash && slash + 1 > name) name = slash + 1;
    if (backslash && backslash + 1 > name) name = backslash + 1;
    snprintf(output, output_size, "%s", name);
    dot = strrchr(output, '.');
    if (dot) *dot = '\0';
}

static int get_descriptor_path(const char* font_path, uint16_t y_size,
                               char* descriptor_path, size_t descriptor_path_size) {
    char  font_directory[512];
    char* extension;
    int   written;

    if (strlen(font_path) >= sizeof(font_directory)) {
        log_message(LOG_ERROR, "font path is too long\n");
        return ERRORLEVEL_BAD_PARAMS;
    }
    snprintf(font_directory, sizeof(font_directory), "%s", font_path);
    extension = strrchr(font_directory, '.');
    if (!extension || _stricmp(extension, ".font") != 0) {
        log_message(LOG_ERROR, "font file must use the .font extension: %s\n", font_path);
        return ERRORLEVEL_BAD_PARAMS;
    }
    *extension = '\0';
    written = snprintf(descriptor_path, descriptor_path_size, "%s/%u", font_directory, y_size);
    if (written < 0 || (size_t)written >= descriptor_path_size) {
        log_message(LOG_ERROR, "font descriptor path is too long\n");
        return ERRORLEVEL_BAD_PARAMS;
    }
    return ERRORLEVEL_OK;
}

static int load_font_file(const ADF_File* adf, const char* path, mem_buffer_t* buffer) {
    if (adf) {
        if (get_file_to_mem_buffer(adf, (char*)path, buffer) != FN_OK || !buffer->data) {
            log_message(LOG_ERROR, "font file not found in ADF %s\n", path);
            return ERRORLEVEL_READ_ERROR;
        }
    } else {
        *buffer = file_read_binary(path);
        if (!buffer->data || buffer->size == 0) {
            log_message(LOG_ERROR, "unable to read font file %s\n", path);
            return ERRORLEVEL_FILE_ACCESS_ERROR;
        }
    }
    return ERRORLEVEL_OK;
}

static int save_font_as_pbm(const char* base, uint16_t y_size, const uint8_t* image,
                            int width, int height, int inverse) {
    char  filename[512];
    FILE* file;
    int   row;
    int   written;

    written = snprintf(filename, sizeof(filename), "%s_%u.pbm", base, y_size);
    if (written < 0 || (size_t)written >= sizeof(filename)) {
        log_message(LOG_ERROR, "PBM output filename is too long\n");
        return ERRORLEVEL_FILE_ACCESS_ERROR;
    }
    if (test_run) return ERRORLEVEL_OK;
#ifdef __linux__
    file = fopen(filename, "wbx");
#else
    file = fopen(filename, "wb");
#endif
    if (!file) {
        log_message(LOG_ERROR, "unable to save PBM file %s\n", filename);
        return ERRORLEVEL_FILE_ACCESS_ERROR;
    }
    if (fprintf(file, "P4\n%d %d\n", width, height) < 0) {
        log_message(LOG_ERROR, "unable to write PBM header %s\n", filename);
        goto write_error;
    }
    for (row = 0; row < height; row++) {
        int     column;
        uint8_t byte = 0;
        for (column = 0; column < width; column++) {
            int black = image[(size_t)row * width + column] != 0;
            if (!inverse) black = !black;
            if (black) byte |= (uint8_t)(1u << (7 - (column % 8)));
            if (column % 8 == 7 || column == width - 1) {
                if (fputc(byte, file) == EOF) {
                    log_message(LOG_ERROR, "unable to write PBM image %s\n", filename);
                    goto write_error;
                }
                byte = 0;
            }
        }
    }
    if (fclose(file) != 0) {
        log_message(LOG_ERROR, "unable to finish PBM file %s\n", filename);
        goto incomplete_file;
    }
    if (show_messages) printf("PBM saved to \"%s%s%s\".\n", C_FIL, filename, C_RST);
    return ERRORLEVEL_OK;

write_error:
    fclose(file);
incomplete_file:
#ifdef __linux__
    remove(filename);
#endif
    return ERRORLEVEL_FILE_ACCESS_ERROR;
}

static void print_font_descriptor(const FontDescriptor* descriptor, const char* text) {
    char style_flags[128];
    char font_flags[128];
    format_style_flags(descriptor->style, style_flags, sizeof(style_flags));
    format_font_flags(descriptor->flags, font_flags, sizeof(font_flags));

    print_header("Font descriptor", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
    print_font_field_fmt("Dimensions", "%ux%u", descriptor->x_size, descriptor->y_size);
    print_font_field_fmt("Baseline", "%u", descriptor->baseline);
    print_font_field_fmt("Bold smear", "%u", descriptor->bold_smear);
    print_font_field_fmt("Character range", "%u-%u (ASCII)", descriptor->lo_char, descriptor->hi_char);
    print_font_field_fmt("Characters", "%u", (unsigned)(descriptor->char_count - 1));
    print_font_field_fmt("Style", "0x%02X (%s)", descriptor->style, style_flags);
    print_font_field_fmt("Flags", "0x%02X (%s)", descriptor->flags, font_flags);
    print_font_field_fmt("Modulo", "%u bytes per row", descriptor->modulo);
    print_font_field("Text", text);
}

static int render_font_descriptor(const mem_buffer_t* descriptor_data, const char* output_base,
                                  uint16_t entry_y_size, const FontOptions* options) {
    FontDescriptor descriptor;
    uint8_t*       preview = NULL;
    int            preview_width;
    int            preview_height;
    int            errorlevel;

    errorlevel = font_parse_descriptor(descriptor_data, &descriptor);
    if (errorlevel != ERRORLEVEL_OK) return errorlevel;
    if (!options->save_as_pbm && verbose) print_font_descriptor(&descriptor, options->text);
    errorlevel = font_build_preview(descriptor_data, &descriptor, options->text,
                                    &preview, &preview_width, &preview_height);
    if (errorlevel != ERRORLEVEL_OK) return errorlevel;
    if (options->save_as_pbm) {
        uint16_t output_y_size = entry_y_size ? entry_y_size : descriptor.y_size;
        errorlevel = save_font_as_pbm(output_base, output_y_size, preview,
                                      preview_width, preview_height, options->inverse);
    } else {
        display_indexed_rgb(preview, preview_width, preview_height,
                            options->inverse ? font_palette_inverse : font_palette,
                            2, -1, options->hi_res);
    }
    free(preview);
    return errorlevel;
}

static int parse_font_contents(const mem_buffer_t* font_data, const ADF_File* adf,
                               const char* font_path, const FontOptions* options) {
    uint16_t           file_id = font_file_id(font_data);
    FontContentsEntry* entries = NULL;
    size_t             entry_count;
    size_t             entry_index;
    char               output_base[512];
    int                errorlevel;

    errorlevel = font_parse_contents(font_data, &entries, &entry_count);
    if (errorlevel != ERRORLEVEL_OK) return errorlevel;

    font_output_base(font_path, output_base, sizeof(output_base));
    if (!options->save_as_pbm && verbose) {
        print_header("Amiga Font", C_HEADER, NULL, HDR_STYLE_DOUBLE);
        print_font_field_fmt("File ID", "0x%04X (%s)", file_id, font_file_id_name(file_id));
        print_font_field_fmt("Entries", "%u", (unsigned)entry_count);
    }

    for (entry_index = 0; entry_index < entry_count; entry_index++) {
        const FontContentsEntry* entry = &entries[entry_index];
        char                     descriptor_path[512];
        mem_buffer_t             descriptor_data = mem_buffer_init();

        errorlevel = get_descriptor_path(font_path, entry->y_size, descriptor_path, sizeof(descriptor_path));
        if (errorlevel != ERRORLEVEL_OK) {
            mem_buffer_free(&descriptor_data);
            goto cleanup;
        }
        if (!options->save_as_pbm && verbose) {
            char style_flags[128];
            char font_flags[128];
            format_style_flags(entry->style, style_flags, sizeof(style_flags));
            format_font_flags(entry->flags, font_flags, sizeof(font_flags));

            print_header("FontContents entry", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
            print_font_field("File name", entry->name);
            print_font_field_fmt("Y size", "%u", entry->y_size);
            print_font_field_fmt("Style", "0x%02X (%s)", entry->style, style_flags);
            print_font_field_fmt("Flags", "0x%02X (%s)", entry->flags, font_flags);
        }

        errorlevel = load_font_file(adf, descriptor_path, &descriptor_data);
        if (errorlevel == ERRORLEVEL_OK) {
            errorlevel = render_font_descriptor(&descriptor_data, output_base, entry->y_size, options);
        }
        mem_buffer_free(&descriptor_data);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    }

cleanup:
    font_free_contents(entries);
    return errorlevel;
}

static int parse_font_input(const mem_buffer_t* font_data, const ADF_File* adf,
                            const char* font_path, const FontOptions* options) {
    char output_base[512];

    if (font_is_contents(font_data)) {
        return parse_font_contents(font_data, adf, font_path, options);
    }
    font_output_base(font_path, output_base, sizeof(output_base));
    return render_font_descriptor(font_data, output_base, 0, options);
}

typedef struct
{
    const FontOptions* options;
    int                errorlevel;
} FontMatchContext;

static int process_matching_font(const ADF_File* adf, const DirectoryEntry* entry,
                                 const mem_buffer_t* font_data, size_t match_index,
                                 size_t match_count, void* context) {
    FontMatchContext* match_context = (FontMatchContext*)context;
    int               result;

    (void)match_index;
    if (match_count > 1 && show_messages) {
        print_header(entry->path, C_HEADER, NULL, HDR_STYLE_WAVY);
    }
    result = parse_font_input(font_data, adf, entry->path, match_context->options);
    if (result != ERRORLEVEL_OK) match_context->errorlevel = result;
    return FN_OK;
}

static int execute(int params_count, char* params[]) {
    int              hi_res = check_param(&params_count, params, "--hi-res");
    int              inverse = check_param(&params_count, params, "--inverse");
    int              save_as_pbm = check_param(&params_count, params, "--save-as-pbm");
    ADF_File*        adf = NULL;
    mem_buffer_t     font_data = mem_buffer_init();
    FontOptions      options = {hi_res, inverse, save_as_pbm, "Abc"};
    FontMatchContext match_context = {&options, ERRORLEVEL_OK};
    const char*      source_path;
    const char*      font_pattern;
    size_t           matched_fonts = 0;
    int              errorlevel;

    errorlevel = validate_show_format_args(&params_count, params);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    errorlevel = validate_param_count_full(params_count, 3, CMD_FONT, CMD_FONT_PARAMS,
                                           CMD_FONT_PARAMS_VALUES, CMD_FONT_DESC,
                                           CMD_FONT_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    source_path = params[2];
    if (is_file_extension_handled_by_image_read(get_file_extension(source_path))) {
        if (params_count < 4 || params_count > 5) {
            print_command_usage_full(params[0], CMD_FONT, CMD_FONT_PARAMS, CMD_FONT_PARAMS_VALUES,
                                     CMD_FONT_DESC, CMD_FONT_EXAMPLE);
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        font_pattern = params[3];
        if (params_count == 5) options.text = params[4];
        adf = image_read(source_path);
        errorlevel = validate_adf(adf, (char*)source_path);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    } else {
        if (params_count > 4) {
            print_command_usage_full(params[0], CMD_FONT, CMD_FONT_PARAMS, CMD_FONT_PARAMS_VALUES,
                                     CMD_FONT_DESC, CMD_FONT_EXAMPLE);
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        font_pattern = source_path;
        if (params_count == 4) options.text = params[3];
    }

    if (adf) {
        errorlevel = adf_for_each_matching_file(adf, font_pattern, process_matching_font,
                                                &match_context, &matched_fonts);
        if (errorlevel == FN_FAIL) {
            log_message(LOG_ERROR, "unable to read a font matching %s in image %s\n",
                        font_pattern, source_path);
            errorlevel = ERRORLEVEL_READ_ERROR;
        } else if (matched_fonts == 0) {
            log_message(LOG_ERROR, "font not found in image %s: %s\n",
                        source_path, font_pattern);
            errorlevel = ERRORLEVEL_READ_ERROR;
        } else {
            errorlevel = match_context.errorlevel;
        }
    } else {
        errorlevel = load_font_file(NULL, font_pattern, &font_data);
        if (errorlevel == ERRORLEVEL_OK) {
            errorlevel = parse_font_input(&font_data, NULL, font_pattern, &options);
        }
    }

cleanup:
    mem_buffer_free(&font_data);
    if (adf) adf_free(adf);
    return errorlevel;
}

DEFINE_COMMAND_FILE_OR_ADF_WITH_LOCAL_ARGS_GROUP(font, FONT, 2, "*", 1, "show");
