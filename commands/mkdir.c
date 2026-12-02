#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/utils.h"
#include "metadata_args.h"

#define CMD_MKDIR "mkdir"
#define CMD_MKDIR_PARAMS "<adf> <amiga_dir_path> [--parents] [--dir-header=XXX]"
#define CMD_MKDIR_PARAMS_VALUES                         \
    "  " PARAM_ADF                                      \
    "  " PARAM_AMIGA_DIR_PATH                           \
    "  --parents = create missing parent directories\n" \
    "  --dir-header = use given sector for DirectoryHeaderBlock instead of first free"
#define CMD_MKDIR_DESC "Create new directory at given path"
#define CMD_MKDIR_EXAMPLE "  " CMD_MKDIR " disk.adf fonts    - create fonts directory in disk root directory"

static bool is_valid_directory_path(const char* directory_path, size_t max_name_length) {
    size_t component_length = 0;

    for (const char* character = directory_path;; ++character) {
        if (*character == '/' || *character == '\0') {
            if (component_length == 0 || component_length > max_name_length) {
                return false;
            }
            if (*character == '\0') {
                return true;
            }
            component_length = 0;
        } else {
            ++component_length;
        }
    }
}

static int execute(int params_count, char* params[]) {
    int errorlevel = EXIT_SUCCESS;

    char*     adf_file_name = NULL;
    char*     amiga_dir_path = NULL;
    ADF_File* adf = NULL;

    int  dir_header = -1;
    bool has_dir_header;
    errorlevel = parse_metadata_sector(params, &params_count, "--dir-header", &dir_header, &has_dir_header);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    bool create_parents = check_param(&params_count, params, "--parents");

    if (params_count > 4) return ERRORLEVEL_BAD_PARAMS;

    // validate params count
    errorlevel = validate_param_count_full(params_count, 4, CMD_MKDIR, CMD_MKDIR_PARAMS, CMD_MKDIR_PARAMS_VALUES, CMD_MKDIR_DESC, CMD_MKDIR_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    adf_file_name = params[2];
    adf = image_read(adf_file_name);
    errorlevel = validate_metadata_image(adf, adf_file_name, true);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (has_dir_header) {
        errorlevel = validate_sector_adf(adf, dir_header);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    }

    amiga_dir_path = params[3];
    errorlevel = validate_string(amiga_dir_path, "amiga_dir_path");
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (strlen(amiga_dir_path) >= MAX_PATH_LENGTH) {
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    replace_backslash_with_slash(amiga_dir_path);
    size_t max_name_length = adf->is_lnfs ? MAX_LFN_NAME_LENGTH : MAX_NAME_LENGTH;
    if (!is_valid_directory_path(amiga_dir_path, max_name_length)) {
        log_message(LOG_ERROR, "Each directory name must contain 1 to %d characters.\n", max_name_length);
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    errorlevel = create_parents
                     ? adf_mkdir_parents(adf, amiga_dir_path, dir_header)
                     : adf_mkdir(adf, amiga_dir_path, dir_header);
    if (errorlevel == FN_OK) {
        if (adf_write(adf) != FN_OK) {
            errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
            goto cleanup;
        }
        printf(create_parents ? "Directory tree created successfully.\n" : "Directory created successfully.\n");
    } else {
        log_message(LOG_ERROR, "Directory not created.\n");
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
    }

cleanup:
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(mkdir, MKDIR, 2, false, "fs");