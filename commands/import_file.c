#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/adf_root_dates.h"
#include "../utils/common.h"
#include "../utils/globals.h"
#include "../utils/import_file.h"
#include "../utils/logs.h"
#include "../utils/utils-file.h"
#include "command.h"

#define CMD_IMPORT_FILE "import-file"
#define CMD_IMPORT_FILE_PARAMS "<adf> <input_file> [amiga_file_path] [--update-rootblock]"
#define CMD_IMPORT_FILE_PARAMS_VALUES \
    "  " PARAM_ADF                    \
    "  " PARAM_INPUT_FILE             \
    "  " PARAM_AMIGA_FILE_PATH \
    "  --update-rootblock = advance rootblock dates to the imported entry date\n"
#define CMD_IMPORT_FILE_DESC "Import a local file into an ADF"
#define CMD_IMPORT_FILE_EXAMPLE                                                                  \
    "  " CMD_IMPORT_FILE                                                                         \
    " disk.adf startup-sequence s/ - import startup-sequence into the s directory in disk.adf\n" \
    "  " CMD_IMPORT_FILE " disk.adf readme.txt s/startup-sequence - import readme.txt as s/startup-sequence"

static int set_import_target(const ADF_File* adf, const char* input_file, const char* requested_path, char* amiga_file_path, size_t amiga_file_path_size, uint32_t* parent) {
    const char* input_name = get_last_path_component(input_file);
    char        destination_path[MAX_PATH_LENGTH] = {0};

    size_t max_name_length = adf->is_lnfs ? MAX_LFN_NAME_LENGTH : MAX_NAME_LENGTH;
    if (!input_name || input_name[0] == '\0' || strlen(input_name) > max_name_length) {
        log_message(LOG_ERROR, "Input filename must contain at most %d characters.\n", max_name_length);
        return ERRORLEVEL_PARAM_ERROR;
    }

    *parent = adf->rootblock_sector;
    if (!requested_path || requested_path[0] == '\0' || strcmp(requested_path, "/") == 0 || strcmp(requested_path, ".") == 0) {
        snprintf(amiga_file_path, amiga_file_path_size, "%s", input_name);
        return ERRORLEVEL_OK;
    }

    if (strlen(requested_path) >= sizeof(destination_path)) {
        log_message(LOG_ERROR, "Destination path is too long.\n");
        return ERRORLEVEL_PARAM_ERROR;
    }
    snprintf(destination_path, sizeof(destination_path), "%s", requested_path);
    replace_backslash_with_slash(destination_path);

    char* relative_path = destination_path;
    while (*relative_path == '/') {
        relative_path++;
    }
    if (*relative_path == '\0') {
        snprintf(amiga_file_path, amiga_file_path_size, "%s", input_name);
        return ERRORLEVEL_OK;
    }

    size_t path_length = strlen(relative_path);
    if (relative_path[path_length - 1] == '/') {
        relative_path[path_length - 1] = '\0';
        int parent_sector = adf_find_file_or_dir_header_block(adf, relative_path);
        if (adf_categorize_sector(adf, parent_sector) != SECTOR_IS_DIR_HEADER) {
            log_message(LOG_ERROR, "Destination directory not found: %s\n", relative_path);
            return ERRORLEVEL_PARAM_ERROR;
        }
        if (snprintf(amiga_file_path, amiga_file_path_size, "%s/%s", relative_path, input_name) >= amiga_file_path_size) {
            log_message(LOG_ERROR, "Destination path is too long.\n");
            return ERRORLEVEL_PARAM_ERROR;
        }
        *parent = parent_sector;
        return ERRORLEVEL_OK;
    }

    int existing_sector = adf_find_file_or_dir_header_block(adf, relative_path);
    if (existing_sector != FN_FAIL && adf_categorize_sector(adf, existing_sector) == SECTOR_IS_DIR_HEADER) {
        if (snprintf(amiga_file_path, amiga_file_path_size, "%s/%s", relative_path, input_name) >= amiga_file_path_size) {
            log_message(LOG_ERROR, "Destination path is too long.\n");
            return ERRORLEVEL_PARAM_ERROR;
        }
        *parent = existing_sector;
        return ERRORLEVEL_OK;
    }

    char* last_slash = strrchr(relative_path, '/');
    if (last_slash) {
        *last_slash = '\0';
        int parent_sector = adf_find_file_or_dir_header_block(adf, relative_path);
        if (adf_categorize_sector(adf, parent_sector) != SECTOR_IS_DIR_HEADER) {
            log_message(LOG_ERROR, "Destination directory not found: %s\n", relative_path);
            return ERRORLEVEL_PARAM_ERROR;
        }
        *last_slash = '/';
        *parent = parent_sector;
    }

    if (snprintf(amiga_file_path, amiga_file_path_size, "%s", relative_path) >= amiga_file_path_size) {
        log_message(LOG_ERROR, "Destination path is too long.\n");
        return ERRORLEVEL_PARAM_ERROR;
    }

    return ERRORLEVEL_OK;
}

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    ADF_File* adf = NULL;
    char      amiga_file_path[MAX_PATH_LENGTH] = {0};
    uint32_t  parent = 0;
    bool update_rootblock = check_param(&params_count, params, "--update-rootblock");

    errorlevel = validate_param_count_full(params_count, 4, CMD_IMPORT_FILE, CMD_IMPORT_FILE_PARAMS, CMD_IMPORT_FILE_PARAMS_VALUES, CMD_IMPORT_FILE_DESC, CMD_IMPORT_FILE_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (params_count > 5) return ERRORLEVEL_BAD_PARAMS;

    adf = image_read(params[2]);
    errorlevel = validate_dos_adf(adf, params[2], false);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    errorlevel = set_import_target(adf, params[3], params_count > 4 ? params[4] : NULL, amiga_file_path, sizeof(amiga_file_path), &parent);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (import_file_to_adf(adf, params[3], amiga_file_path, parent) == FN_OK) {
        if (update_rootblock && adf_update_rootblock_dates(adf, adf_find_file_header_block(adf, amiga_file_path)) != FN_OK) {
            errorlevel = ERRORLEVEL_COMMAND_ERROR;
            goto cleanup;
        }
        if (adf_write(adf) != FN_OK) {
            errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
            goto cleanup;
        }
        if (show_messages) {
            printf("File imported successfully.\n");
        }
    } else {
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        if (show_messages) {
            printf("Error while importing file.\n");
        }
    }

cleanup:
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(import_file, IMPORT_FILE, 2, false, "fs", "import");
