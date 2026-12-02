#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../utils/adf_file_matching.h"
#include "../utils/common.h"
#include "../utils/adf_operations.h"
#include "../utils/color.h"
#include "../utils/constants.h"
#include "../utils/globals.h"
#include "../utils/icon.h"
#include "../utils/logs.h"
#include "../entities/icon_newicon.h"
#include "../entities/icon_os35.h"
#include "../entities/icon_standard.h"
#include "../utils/print.h"
#include "../utils/utils-gfx.h"
#include "../utils/utils-ppm.h"
#include "../utils/utils-file.h"
#include "show_format.h"

#define CMD_ICON "icon"
#ifdef __linux__
#define ICON_INPUT "<info-file|adf>"
#define ICON_INPUT_HELP "  info-file = local .info file\n  adf = raw .adf image\n"
#define ICON_IMAGE_EXAMPLE "  show icon disk.adf '*.info' = show every root icon in the image\n"
#else
#define ICON_INPUT "<info-file-pattern|image-pattern>"
#define ICON_INPUT_HELP                                                \
    "  info-file-pattern = local .info file, directory, or wildcard\n" \
    "  image-pattern = ADF/EADF/DMS/IPF file, directory, or wildcard\n"
#define ICON_IMAGE_EXAMPLE "  show icon disks/*.adf *.info = show every root icon from every image\n"
#endif
#define CMD_ICON_PARAMS ICON_INPUT " [amiga_file_pattern] [--verbose] [--hi-res] [--save-as-ppm] [--wb13|--wb20|--mwb]"
#define CMD_ICON_PARAMS_VALUES                                                 \
    ICON_INPUT_HELP                                                            \
    "  " PARAM_AMIGA_FILE_PATTERN                                              \
    "  --verbose, -v = show condensed icon information and the RGB image\n"    \
    "  --hi-res = show only the RGB image with doubled vertical resolution\n"  \
    "  --save-as-ppm = save images as PPM files without displaying previews\n" \
    "  --wb13 = use the Workbench 1.3 standard icon palette\n"                 \
    "  --wb20 = use the Workbench 2.0 standard icon palette\n"                 \
    "  --mwb = use the MagicWB standard icon palette\n"
#define CMD_ICON_DESC "Display an Amiga icon from a .info file or an ADF image"
#define CMD_ICON_EXAMPLE                                                                              \
    "  show icon Disk.info --verbose = show icon details and an RGB preview\n"                        \
    "  show icon Disk.info --hi-res = show only the high-resolution RGB preview\n" ICON_IMAGE_EXAMPLE \
    "  show icon disk.adf Disk.info --save-as-ppm = save the icon image as PPM\n"

typedef struct
{
    int           hi_res;
    int           save_as_ppm;
    gfx_palette_t palette;
} IconOptions;

typedef struct
{
    const IconOptions* options;
    int                errorlevel;
} IconMatchContext;

static void icon_output_base(const char* path, char* output, size_t output_size) {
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

static int save_standard_image(const char* base, int image_number, const uint8_t* data,
                               const Image* image, const IconOptions* options) {
    char filename[512];
    snprintf(filename, sizeof(filename), "%s_image%d.ppm", base, image_number);
    int result = save_standard_as_ppm(filename, data, image->width, image->height,
                                      image->plane_pick, image->plane_on_off, options->palette)
                     ? ERRORLEVEL_OK
                     : ERRORLEVEL_FILE_ACCESS_ERROR;
    if (result == ERRORLEVEL_OK && show_messages) printf("PPM saved to \"%s%s%s\".\n", C_FIL, filename, C_RST);
    return result;
}

static int save_newicon_image(const char* base, int image_number, const NewIconImage* image) {
    char filename[512];
    snprintf(filename, sizeof(filename), "%s_newicon%d.ppm", base, image_number);
    int result = save_indexed_as_ppm(filename, image->image_data, image->width, image->height,
                                     image->palette, image->num_colors, -1)
                     ? ERRORLEVEL_OK
                     : ERRORLEVEL_FILE_ACCESS_ERROR;
    if (result == ERRORLEVEL_OK && show_messages) printf("PPM saved to \"%s%s%s\".\n", C_FIL, filename, C_RST);
    return result;
}

static int save_os35_image(const char* base, int image_number, const OS35Image* image) {
    char filename[512];
    int  transparent_color = (image->flags & 0x01) ? image->transparent_color : -1;
    snprintf(filename, sizeof(filename), "%s_os35_%d.ppm", base, image_number);
    int result = save_indexed_as_ppm(filename, image->image_data, image->width, image->height,
                                     image->palette, image->num_colors, transparent_color)
                     ? ERRORLEVEL_OK
                     : ERRORLEVEL_FILE_ACCESS_ERROR;
    if (result == ERRORLEVEL_OK && show_messages) printf("PPM saved to \"%s%s%s\".\n", C_FIL, filename, C_RST);
    return result;
}

static void print_icon_field(const char* label, const char* value) {
    print_field_label(label);
    print_field_string(value ? value : "", FIELD_LEN, C_DEF, SD_NL);
}

static void print_icon_field_fmt(const char* label, const char* format, ...) {
    char    value[128];
    va_list args;
    va_start(args, format);
    vsnprintf(value, sizeof(value), format, args);
    va_end(args);
    print_icon_field(label, value);
}

static void print_icon_type(uint8_t type) {
    static const char* names[] = {
      "UNKNOWN", "DISK", "DRAWER", "TOOL", "PROJECT", "GARBAGE", "DEVICE", "KICK", "APPICON"};
    const char* name = type <= 8 ? names[type] : names[0];
    print_icon_field_fmt("Type", "%s (%u)", name, type);
}

static void print_gadget_information(const Gadget* gadget) {
    print_header("Gadget", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
    print_icon_field_fmt("Dimensions", "%dx%d", gadget->width, gadget->height);
    print_icon_field_fmt("Flags", "0x%04X", gadget->flags);
    print_icon_field("  Image mode", (gadget->flags & 0x04) ? "yes" : "no");
    print_icon_field("  Two-image mode", (gadget->flags & 0x02) ? "yes" : "no");
    print_icon_field("  Backfill mode", (gadget->flags & 0x01) ? "yes" : "no");
    print_icon_field("Selected image", gadget->select_render ? "yes" : "no");
}

static void print_icon_information(const IconHeader* header, const Gadget* gadget, const IconData* icon) {
    print_header("Amiga Icon", C_HEADER, NULL, HDR_STYLE_DOUBLE);
    print_icon_field_fmt("Magic", "0x%04X", header->magic);
    print_icon_field_fmt("Version", "%u", header->version);
    print_gadget_information(gadget);
    print_header("Icon data", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
    print_icon_type(icon->type);
    print_icon_field_fmt("Position", "(%ld, %ld)", (long)icon->current_x, (long)icon->current_y);
    print_icon_field_fmt("Stack size", "%ld", (long)(icon->stack_size < 4096 ? 4096 : icon->stack_size));
    print_icon_field("Default tool", icon->default_tool ? "yes" : "no");
    print_icon_field("ToolTypes", icon->tool_types ? "yes" : "no");
    print_icon_field("Drawer data", icon->drawer_data ? "yes" : "no");
}

static void print_image_information(const Image* image, int image_number) {
    print_header(image_number == 1 ? "Image 1" : "Image 2", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
    print_icon_field_fmt("Dimensions", "%dx%d", image->width, image->height);
    print_icon_field_fmt("Depth", "%d bit(s)", image->depth);
    print_icon_field_fmt("Plane pick", "0x%02X", image->plane_pick);
    print_icon_field_fmt("Plane on/off", "0x%02X", image->plane_on_off);
}

static int render_standard_image(const char* base, const uint8_t* chunky_data,
                                 const Image* image,
                                 int image_number, const IconOptions* options) {
    int result = ERRORLEVEL_OK;

    if (options->save_as_ppm) {
        result = save_standard_image(base, image_number, chunky_data, image, options);
    } else {
        display_standard_rgb(chunky_data, image->width, image->height,
                             image->plane_pick, image->plane_on_off,
                             options->palette, options->hi_res);
    }
    return result;
}

static int render_newicon_image(const char* base, NewIconImage* image, int image_number,
                                const IconOptions* options) {
    if (options->save_as_ppm) return save_newicon_image(base, image_number, image);
    display_indexed_rgb(image->image_data, image->width, image->height,
                        image->palette, image->num_colors, -1, options->hi_res);
    return ERRORLEVEL_OK;
}

static int render_os35_image(const char* base, OS35Image* image, int image_number,
                             const IconOptions* options) {
    int transparent_color = (image->flags & 0x01) ? image->transparent_color : -1;
    if (options->save_as_ppm) return save_os35_image(base, image_number, image);
    display_indexed_rgb(image->image_data, image->width, image->height,
                        image->palette, image->num_colors, transparent_color, options->hi_res);
    return ERRORLEVEL_OK;
}

static int render_icon_document(const IconDocument* document, const char* icon_path,
                                const IconOptions* options) {
    char base[512];
    int  result;
    int  image_number;

    if (test_run && options->save_as_ppm) return ERRORLEVEL_OK;
    icon_output_base(icon_path, base, sizeof(base));
    if (options->save_as_ppm == 0 && verbose) {
        print_icon_information(&document->header, &document->gadget, &document->icon);
    }

    if (document->has_drawer) {
        if (!options->save_as_ppm && verbose) {
            print_header("Drawer", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
            print_icon_field_fmt("Window", "(%d, %d), %dx%d", document->drawer.window.left_edge,
                                 document->drawer.window.top_edge, document->drawer.window.width,
                                 document->drawer.window.height);
            print_icon_field_fmt("Scroll", "(%ld, %ld)", (long)document->drawer.current_x,
                                 (long)document->drawer.current_y);
        }
    }

    for (image_number = 1; image_number <= document->standard_count; image_number++) {
        const Image* image = &document->standard_images[image_number - 1];
        if (!options->save_as_ppm && verbose) print_image_information(image, image_number);
        result = render_standard_image(base, document->standard_data[image_number - 1],
                                       image, image_number, options);
        if (result != ERRORLEVEL_OK) return result;
    }

    if (document->icon.default_tool) {
        if (!options->save_as_ppm && verbose && document->default_tool) {
            print_header("Default tool", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
            printf("%s\n", document->default_tool);
        }
    }

    if (document->icon.tool_types) {
        if (!options->save_as_ppm && verbose) {
            print_header("ToolTypes", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
            print_icon_field_fmt("Entries", "%d", document->tool_type_count);
        }
        for (image_number = 1; image_number <= 2; image_number++) {
            NewIconImage* image = document->newicon_images[image_number - 1];
            if (!image) continue;
            if (!options->save_as_ppm && verbose) {
                print_header(image_number == 1 ? "NewIcon 1" : "NewIcon 2",
                             C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
                print_icon_field_fmt("Dimensions", "%dx%d", image->width, image->height);
                print_icon_field_fmt("Colors", "%u", image->num_colors);
                print_icon_field_fmt("Transparency", "%c", image->transparency);
            }
            result = render_newicon_image(base, image, image_number, options);
            if (result != ERRORLEVEL_OK) return result;
        }
    }

    if (document->icon.tool_window) {
        if (!options->save_as_ppm && verbose && document->tool_window) {
            print_header("Tool window", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
            printf("%s\n", document->tool_window);
        }
    }

    if (document->os35_count > 0) {
        int os35_number;
        if (!options->save_as_ppm && verbose) {
            print_header("OS3.5 extension", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
            print_icon_field_fmt("Images", "%d", document->os35_count);
        }
        for (os35_number = 0; os35_number < document->os35_count; os35_number++) {
            if (!options->save_as_ppm && verbose) {
                char label[32];
                snprintf(label, sizeof(label), "Image %d", os35_number + 1);
                print_icon_field_fmt(label, "%dx%d, %u colors",
                                     document->os35_images[os35_number]->width,
                                     document->os35_images[os35_number]->height,
                                     document->os35_images[os35_number]->num_colors);
            }
            result = render_os35_image(base, document->os35_images[os35_number],
                                       os35_number + 1, options);
            if (result != ERRORLEVEL_OK) return result;
        }
    }
    return ERRORLEVEL_OK;
}

static int process_icon_data(const mem_buffer_t* icon_data, const char* icon_path,
                             const IconOptions* options) {
    IconDocument document = {0};
    int          result = icon_parse_document(icon_data, &document);

    if (result == ICON_PARSE_OK) {
        result = render_icon_document(&document, icon_path, options);
    } else if (result == ICON_PARSE_ALLOCATION) {
        result = ERRORLEVEL_COMMAND_ERROR;
    } else {
        result = ERRORLEVEL_READ_ERROR;
    }

    icon_document_free(&document);
    return result;
}

static int process_matching_icon(const ADF_File* adf, const DirectoryEntry* entry,
                                 const mem_buffer_t* icon_data, size_t match_index,
                                 size_t match_count, void* context) {
    IconMatchContext* match_context = (IconMatchContext*)context;
    int               result;

    (void)adf;
    (void)match_index;
    if (match_count > 1 && show_messages) {
        print_header(entry->path, C_HEADER, NULL, HDR_STYLE_WAVY);
    }
    result = process_icon_data(icon_data, entry->path, match_context->options);
    if (result != ERRORLEVEL_OK) match_context->errorlevel = result;
    return FN_OK;
}

static int execute(int params_count, char* params[]) {
    int              errorlevel = ERRORLEVEL_OK;
    int              hi_res = check_param(&params_count, params, "--hi-res");
    int              save_as_ppm = check_param(&params_count, params, "--save-as-ppm");
    int              wb13 = check_param(&params_count, params, "--wb13");
    int              wb20 = check_param(&params_count, params, "--wb20");
    int              mwb = check_param(&params_count, params, "--mwb");
    ADF_File*        adf = NULL;
    mem_buffer_t     icon_data = mem_buffer_init();
    IconOptions      options = {hi_res, save_as_ppm, GFX_PALETTE_WB20};
    IconMatchContext match_context = {&options, ERRORLEVEL_OK};
    const char*      source_path;
    const char*      icon_pattern;
    size_t           matched_icons = 0;

    if (wb13) options.palette = GFX_PALETTE_WB13;
    if (mwb) options.palette = GFX_PALETTE_MAGICWB;
    if (wb20) options.palette = GFX_PALETTE_WB20;
    errorlevel = validate_show_format_args(&params_count, params);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    errorlevel = validate_param_count_full(params_count, 3, CMD_ICON, CMD_ICON_PARAMS,
                                           CMD_ICON_PARAMS_VALUES, CMD_ICON_DESC,
                                           CMD_ICON_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    source_path = params[2];
    if (is_file_extension_handled_by_image_read(get_file_extension(source_path))) {
        if (params_count != 4) {
            print_command_usage_full(params[0], CMD_ICON, CMD_ICON_PARAMS, CMD_ICON_PARAMS_VALUES,
                                     CMD_ICON_DESC, CMD_ICON_EXAMPLE);
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        icon_pattern = params[3];
        adf = image_read(source_path);
        errorlevel = validate_adf(adf, (char*)source_path);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
        errorlevel = adf_for_each_matching_file(adf, icon_pattern, process_matching_icon,
                                                &match_context, &matched_icons);
        if (errorlevel == FN_FAIL) {
            log_message(LOG_ERROR, "unable to read an icon matching %s in ADF %s\n",
                        icon_pattern, source_path);
            errorlevel = ERRORLEVEL_READ_ERROR;
            goto cleanup;
        }
        if (matched_icons == 0) {
            log_message(LOG_ERROR, "icon not found in ADF %s: %s\n", source_path,
                        icon_pattern);
            errorlevel = ERRORLEVEL_READ_ERROR;
            goto cleanup;
        }
        errorlevel = match_context.errorlevel;
    } else {
        if (params_count != 3) {
            print_command_usage_full(params[0], CMD_ICON, CMD_ICON_PARAMS, CMD_ICON_PARAMS_VALUES,
                                     CMD_ICON_DESC, CMD_ICON_EXAMPLE);
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        icon_pattern = source_path;
        icon_data = file_read_binary(icon_pattern);
        if (!icon_data.data || icon_data.size == 0) {
            log_message(LOG_ERROR, "unable to read icon file %s\n", icon_pattern);
            errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
            goto cleanup;
        }
        errorlevel = process_icon_data(&icon_data, icon_pattern, &options);
    }

cleanup:
    mem_buffer_free(&icon_data);
    if (adf) adf_free(adf);
    return errorlevel;
}

DEFINE_COMMAND_FILE_OR_ADF_GROUP(icon, ICON, 2, ".info", "show");
