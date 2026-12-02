#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/adf_root_dates.h"
#include "../utils/globals.h"
#include "../utils/import_file.h"
#include "../utils/utils.h"
#include "../utils/utils-file.h"
#include "command.h"

#define CMD_REPLACE "replace-file"
#define CMD_REPLACE_PARAMS "<adf> <amiga_file_path> <input_file> [--file-header=XXXX] [--parent=XXX] [--exclude-sectors=XXX] [--prefer-sectors=XXX] [--force-sectors=XXX] [--update-rootblock]"
#define CMD_REPLACE_PARAMS_VALUES                                                                  \
    "  " PARAM_ADF                                                                                 \
    "  " PARAM_AMIGA_FILE_PATH                                                                     \
    "  " PARAM_INPUT_FILE                                                                          \
    "  " PARAM_FILEHEADER                                                                          \
    "  --parent=XXX          = parent dir sector\n"                                                \
    "  --exclude-sectors=XXX = exclude given sectors when allocating new blocks\n"                 \
    "  --prefer-sectors=XXX  = try to use these sectors first (exclusive with --force-sectors)\n"  \
    "  --force-sectors=XXX   = force the use of these sectors (exclusive with --prefer-sectors)\n" \
    "  --update-rootblock   = advance rootblock dates to the replaced entry date\n"
#define CMD_REPLACE_DESC "Replace file in ADF with input file. Input file does not need to be exact size as file in ADF."
#define CMD_REPLACE_EXAMPLE \
    "  " CMD_REPLACE        \
    " disk.adf s/startup-sequence startup-sequence - replace startup-sequence in s directory in ADF with startup-sequence file from current directory"

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    char*     adf_file_name = NULL;
    char*     exclude_sectors_string = NULL;
    char*     prefer_sectors_string = NULL;
    ADF_File* adf = NULL;
    FILE*     input_file = NULL;
    vector_t* exclude_sectors = malloc(sizeof(vector_t));
    vector_init(exclude_sectors);
    vector_t* prefer_sectors = malloc(sizeof(vector_t));
    vector_init(prefer_sectors);
    int  force_sectors = 0;
    bool update_rootblock = check_param(&params_count, params, "--update-rootblock");

    int  file_header = -1;
    bool has_file_header = parse_number_argument(params, &params_count, "--file-header", &file_header);

    int  parent = -1;
    bool has_parent = parse_number_argument(params, &params_count, "--parent", &parent);

    if (parse_string_argument(params, &params_count, "--exclude-sectors", &exclude_sectors_string)) {
        errorlevel = parse_and_validate_sectors(exclude_sectors_string, exclude_sectors, NULL);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    }

    if (parse_string_argument(params, &params_count, "--prefer-sectors", &prefer_sectors_string)) {
        errorlevel = parse_and_validate_sectors(prefer_sectors_string, prefer_sectors, NULL);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    }

    char* force_sectors_string = NULL;
    if (parse_string_argument(params, &params_count, "--force-sectors", &force_sectors_string)) {
        if (prefer_sectors_string) {
            free(force_sectors_string);
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        prefer_sectors_string = force_sectors_string;
        errorlevel = parse_and_validate_sectors(prefer_sectors_string, prefer_sectors, NULL);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
        force_sectors = 1;
    }

    errorlevel = validate_param_count_full(params_count, 5, CMD_REPLACE, CMD_REPLACE_PARAMS, CMD_REPLACE_PARAMS_VALUES, CMD_REPLACE_DESC, CMD_REPLACE_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (params_count > 5) {
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    adf_file_name = params[2];
    adf = image_read(adf_file_name);
    errorlevel = validate_dos_adf(adf, adf_file_name, false);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (!adf->bitmap_block) {
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }

    if (has_file_header) {
        errorlevel = validate_sector_adf(adf, file_header);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    }
    if (has_parent) {
        errorlevel = validate_sector_adf(adf, parent);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
        int type = adf_categorize_sector(adf, parent);
        if (type != SECTOR_IS_ROOTBLOCK && type != SECTOR_IS_DIR_HEADER) {
            errorlevel = ERRORLEVEL_PARAM_ERROR;
            goto cleanup;
        }
    }

    if (exclude_sectors->size > 0) {
        errorlevel = validate_sectors_adf(adf, exclude_sectors);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    }
    if (prefer_sectors->size > 0) {
        errorlevel = validate_sectors_adf(adf, prefer_sectors);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
        for (size_t i = 0; i < prefer_sectors->size; ++i) {
            if (prefer_sectors->data[i] < 2) {
                errorlevel = ERRORLEVEL_PARAM_ERROR;
                goto cleanup;
            }
        }
    }

    char* amiga_file = params[3];
    replace_backslash_with_slash(amiga_file);
    char* source_file = params[4];

    input_file = open_import_file(source_file, adf, NULL);
    errorlevel = validate_file(input_file, source_file);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    int result = adf_write_file(adf, amiga_file, input_file, NULL, file_header, parent, exclude_sectors, prefer_sectors, force_sectors);

    if (result == FN_OK && update_rootblock &&
        adf_update_rootblock_dates(adf, has_file_header ? file_header : adf_find_file_header_block(adf, amiga_file)) != FN_OK) {
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }

    if (result != FN_OK) {
        if (show_messages) printf("Error while overwriting file/dir.\n");
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }
#ifdef _WIN32
    if (show_messages) printf("File/dir successfully overwritten.\n");
#endif
    if (adf_write(adf) != FN_OK) {
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }
#ifndef _WIN32
    if (show_messages) printf("File/dir successfully overwritten.\n");
#endif

cleanup:
    if (adf) adf_free(adf);
    if (input_file) fclose(input_file);
    vector_cleanup(exclude_sectors);
    free(exclude_sectors);
    if (exclude_sectors_string != NULL) {
        free(exclude_sectors_string);
    }
    vector_cleanup(prefer_sectors);
    free(prefer_sectors);
    if (prefer_sectors_string != NULL) {
        free(prefer_sectors_string);
    }

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(replace_file, REPLACE, 2, false, "fs", "replace");
