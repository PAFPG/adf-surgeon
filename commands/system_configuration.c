#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/color.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "show_format.h"
#include "../utils/preferences.h"
#include "../utils/print.h"
#include "../utils/utils-file.h"

#define CMD_SYSTEM_CONFIGURATION "system-configuration"
#define CMD_SYSTEM_CONFIGURATION_PARAMS "<system-configuration-file|adf> [--verbose] [--hi-res] [--save-as-ppm] [--wb13|--wb20]"
#define CMD_SYSTEM_CONFIGURATION_PARAMS_VALUES                                              \
    "  system-configuration-file = path to an Amiga system-configuration file\n"            \
    "  adf = path to an ADF containing devs/system-configuration or system-configuration\n" \
    "  --verbose, -v = show system configuration details and the pointer\n"                 \
    "  --hi-res = show the pointer with doubled vertical resolution\n"                      \
    "  --wb13 = display the AmigaDOS CLI preview in Workbench 1.3 style\n"                  \
    "  --wb20 = display the AmigaDOS CLI preview in Workbench 2.0 style (default)\n"        \
    "  --save-as-ppm = save the pointer as a PPM file without displaying the preview\n"
#define CMD_SYSTEM_CONFIGURATION_DESC "Show details of system configuration file (directly or from ADF image)"
#define CMD_SYSTEM_CONFIGURATION_EXAMPLE                                                              \
    "  show system-configuration system-configuration = display the CLI colors and pointer\n"         \
    "  show system-configuration system-configuration --verbose = display details and previews\n"     \
    "  show system-configuration system-configuration --wb13 = display a Workbench 1.3 CLI preview\n" \
    "  show system-configuration disk.adf --save-as-ppm = save the pointer as PPM\n"

typedef struct
{
    int hi_res;
    int save_as_ppm;
    int workbench_13;
} SystemConfigurationOptions;

static void system_configuration_output_base(const char* path, char* output, size_t output_size) {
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

static int process_preferences(const char* source_path, const mem_buffer_t* buffer,
                               const SystemConfigurationOptions* options) {
    preferences_t prefs;

    if (!parse_preferences_buffer(buffer, &prefs)) {
        log_message(LOG_ERROR, "invalid system-configuration file %s\n", source_path);
        return ERRORLEVEL_READ_ERROR;
    }

    if (options->save_as_ppm) {
        char base[512];
        char filename[sizeof(base) + sizeof("_pointer.ppm") - 1];
        if (test_run) return ERRORLEVEL_OK;
        system_configuration_output_base(source_path, base, sizeof(base));
        snprintf(filename, sizeof(filename), "%s_pointer.ppm", base);
        if (!save_amiga_sprite_as_ppm(filename, &prefs)) {
            log_message(LOG_ERROR, "unable to save pointer image %s\n", filename);
            return ERRORLEVEL_FILE_ACCESS_ERROR;
        }
        if (show_messages) printf("PPM saved to \"%s%s%s\".\n", C_FIL, filename, C_RST);
    } else {
        char cli_header[64];

        if (verbose) print_preferences(&prefs);
        snprintf(cli_header, sizeof(cli_header), "AmigaDOS colors (Workbench %s)",
                 options->workbench_13 ? "1.3" : "2.0");
        print_header(cli_header, C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
        display_amigados_cli(&prefs, options->workbench_13);
        print_header("Pointer", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
        display_amiga_sprite(&prefs, options->hi_res);
    }

    return ERRORLEVEL_OK;
}

static int execute(int params_count, char* params[]) {
    int                        errorlevel = ERRORLEVEL_OK;
    int                        hi_res = check_param(&params_count, params, "--hi-res");
    int                        save_as_ppm = check_param(&params_count, params, "--save-as-ppm");
    int                        wb13 = check_param(&params_count, params, "--wb13");
    int                        wb20 = check_param(&params_count, params, "--wb20");
    SystemConfigurationOptions options = {hi_res, save_as_ppm, wb13};

    ADF_File*    adf = NULL;
    mem_buffer_t archive_buffer = mem_buffer_init();

    if (wb13 && wb20) {
        log_message(LOG_ERROR, "--wb13 and --wb20 cannot be used together\n");
        return ERRORLEVEL_BAD_PARAMS;
    }

    errorlevel = validate_show_format_args(&params_count, params);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    errorlevel = validate_param_count_full(params_count, 3, CMD_SYSTEM_CONFIGURATION, CMD_SYSTEM_CONFIGURATION_PARAMS, CMD_SYSTEM_CONFIGURATION_PARAMS_VALUES, CMD_SYSTEM_CONFIGURATION_DESC, CMD_SYSTEM_CONFIGURATION_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
#ifdef __linux__
    if (params_count != 3) {
        print_command_usage(params[0], CMD_SYSTEM_CONFIGURATION, CMD_SYSTEM_CONFIGURATION_PARAMS);
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
#endif

    if (is_file_extension_handled_by_image_read(get_file_extension(params[2]))) {
        adf = image_read(params[2]);
        errorlevel = validate_adf(adf, params[2]);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;

        if (get_file_to_mem_buffer(adf, "devs/system-configuration", &archive_buffer) != FN_OK &&
            get_file_to_mem_buffer(adf, "system-configuration", &archive_buffer) != FN_OK) {
            log_message(LOG_ERROR, "system-configuration not found in ADF %s\n", params[2]);
            errorlevel = ERRORLEVEL_READ_ERROR;
            goto cleanup;
        }
    } else {
        archive_buffer = file_read_binary(params[2]);
        if (!archive_buffer.data) {
            log_message(LOG_ERROR, "Unable to read file %s\n", params[2]);
            errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
            goto cleanup;
        }
    }

    errorlevel = process_preferences(params[2], &archive_buffer, &options);

cleanup:
    mem_buffer_free(&archive_buffer);
    if (adf) {
        adf_free(adf);
    }

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(system_configuration, SYSTEM_CONFIGURATION, 2, true, "show");
