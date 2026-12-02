#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_COPY "copy"
#define CMD_COPY_PARAMS "<source_adf> <dest_adf> <sectors>"
#define CMD_COPY_PARAMS_VALUES \
    "  " PARAM_SOURCE_ADF      \
    "  " PARAM_DEST_ADF        \
    "  " PARAM_SECTORS
#define CMD_COPY_DESC "Copy given sectors from source ADF to destination ADF"
#define CMD_COPY_EXAMPLE                                                                            \
    "  " CMD_COPY                                                                                   \
    " disk1.adf disk2.adf 0,1         - copy sectors 0,1 (bootblock) from disk1.adf to disk2.adf\n" \
    "  " CMD_COPY                                                                                   \
    " disk1.adf disk2.adf T41.0-T49.1 - copy tracks 40-49 from disk1.adf to disk2.adf"

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    char*     source_file = NULL;
    char*     dest_file = NULL;
    ADF_File* source_adf = NULL;
    ADF_File* dest_adf = NULL;
    vector_t* sectors = malloc(sizeof(vector_t));
    vector_init(sectors);

    errorlevel = validate_param_count_full(params_count, 5, CMD_COPY, CMD_COPY_PARAMS, CMD_COPY_PARAMS_VALUES, CMD_COPY_DESC, CMD_COPY_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    source_file = params[2];
    source_adf = image_read(source_file);
    errorlevel = validate_adf(source_adf, source_file);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    dest_file = params[3];
    dest_adf = image_read(dest_file);
    errorlevel = validate_adf(dest_adf, dest_file);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    parse_sectors_string_dt(params[4], sectors);
    errorlevel = validate_sectors_adf(source_adf, sectors);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    errorlevel = validate_sectors_adf(dest_adf, sectors);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (adf_copy_sectors(source_adf, dest_adf, sectors) != FN_OK) {
        if (show_messages) printf("Error while copying some sectors.\n");
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }
    if (adf_write(dest_adf) != FN_OK) {
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }
    if (show_messages) printf("Sector(s) copied successfully.\n");

cleanup:
    vector_cleanup(sectors);
    free(sectors);
    if (source_adf) adf_free(source_adf);
    if (dest_adf) adf_free(dest_adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(copy, COPY, 2, false, "sector");
