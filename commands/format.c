#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_FORMAT "format"
#ifdef __linux__
#define CMD_FORMAT_PARAMS "<adf> [--out=<new.adf>] [--fs=ofs|ffs] [--bootable]"
#define CMD_FORMAT_EXAMPLE "  image format disk.adf --out=formatted.adf"
#else
#define CMD_FORMAT_PARAMS "<adf> [--fs=ofs|ffs] [--bootable]"
#define CMD_FORMAT_EXAMPLE "  image format disk.adf     - format disk.adf"
#endif
#define CMD_FORMAT_PARAMS_VALUES                                      \
    "  " PARAM_ADF                                                    \
    "  --fs        = filesystem: ofs (DOS0, default) or ffs (DOS1)\n" \
    "  --bootable  = create a minimal bootable bootblock\n"
#define CMD_FORMAT_DESC "Format disk (wipe all sectors, create minimal Bootblock, Rootblock and BAM)"

static int execute(int params_count, char* params[]) {
    int errorlevel = EXIT_SUCCESS;

    char*     adf_file_name = NULL;
    ADF_File* adf = NULL;
    char*     fs_string = NULL;
    uint8_t   fs = 0x00;

#ifdef __linux__
    if (params_count < 3 || !is_raw_adf_path(params[2]) || (out && !is_raw_adf_path(out))) {
        print_command_usage(params[0], CMD_FORMAT, CMD_FORMAT_PARAMS);
        return ERRORLEVEL_BAD_PARAMS;
    }
    bool bootable = false;
    for (int i = 3; i < params_count; ++i) {
        if (!bootable && !strcmp(params[i], "--bootable"))
            bootable = true;
        else if (!fs_string && !strncmp(params[i], "--fs=", 5))
            fs_string = params[i] + 5;
        else {
            print_command_usage(params[0], CMD_FORMAT, CMD_FORMAT_PARAMS);
            return ERRORLEVEL_BAD_PARAMS;
        }
    }
    if (fs_string) {
#else
    bool bootable = check_param(&params_count, params, "--bootable");

    if (parse_string_argument(params, &params_count, "--fs", &fs_string)) {
#endif
        if (strcmp(fs_string, "ofs") == 0) {
            fs = 0x00;
        } else if (strcmp(fs_string, "ffs") == 0) {
            fs = 0x01;
        } else {
            log_message(LOG_ERROR, "Unknown filesystem: %s", fs_string);
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
    }

#ifndef __linux__
    remove_dashed_arguments(&params_count, params);
#endif

    // validate params count
    errorlevel = validate_param_count_full(params_count, 3, CMD_FORMAT, CMD_FORMAT_PARAMS, CMD_FORMAT_PARAMS_VALUES, CMD_FORMAT_DESC, CMD_FORMAT_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    adf_file_name = params[2];
    adf = image_read(adf_file_name);
    errorlevel = validate_adf(adf, adf_file_name);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    errorlevel = adf_format(adf, fs, bootable);
    if (errorlevel == FN_OK && adf_write(adf) != FN_OK) errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
#ifndef __linux__
    if (errorlevel == FN_OK) {
        printf("Disk formatted successfully.\n");
    }
#endif

cleanup:
    if (adf) adf_free(adf);
#ifndef __linux__
    if (fs_string != NULL) {
        free(fs_string);
    }
#endif

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(format, FORMAT, 2, false, "image", "format");
