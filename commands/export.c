#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_EXPORT "export"
#define CMD_EXPORT_PARAMS "<adf> <output_file_path> <sectors>"
#define CMD_EXPORT_PARAMS_VALUES \
    "  " PARAM_ADF               \
    "  " PARAM_OUTPUT_FILE_PATH  \
    "  " PARAM_SECTORS
#define CMD_EXPORT_DESC "Save specified sectors to local file"
#define CMD_EXPORT_EXAMPLE \
    "  " CMD_EXPORT " disk.adf sector_20.dat 20 - save sector 20 to file sector_20.dat"

static int execute(int params_count, char* params[]) {
    int errorlevel = EXIT_SUCCESS;

    char*     source_file = NULL;
    char*     output_file = NULL;
    ADF_File* source_adf = NULL;
    vector_t* sectors = malloc(sizeof(vector_t));
    vector_init(sectors);

    errorlevel = validate_param_count_full(params_count, 5, CMD_EXPORT, CMD_EXPORT_PARAMS, CMD_EXPORT_PARAMS_VALUES, CMD_EXPORT_DESC, CMD_EXPORT_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    source_file = params[2];
    source_adf = image_read(source_file);
    errorlevel = validate_adf(source_adf, source_file);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    errorlevel = parse_and_validate_sectors(params[4], sectors, source_adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    output_file = params[3];
    errorlevel = validate_string(output_file, "output_file");
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (!test_run && adf_read_data_from_sectors(source_adf, output_file, sectors) != FN_OK) {
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
    }

cleanup:
    vector_cleanup(sectors);
    free(sectors);
    if (source_adf) adf_free(source_adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(export, EXPORT, 2, true, "sector");
