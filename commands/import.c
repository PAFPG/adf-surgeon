#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_IMPORT "import"
#define CMD_IMPORT_PARAMS "<adf> <input_file> <starting_sector>"
#define CMD_IMPORT_DESC "Import sector(s) from file"
#define CMD_IMPORT_PARAMS_VALUES \
    "  " PARAM_ADF               \
    "  " PARAM_INPUT_FILE        \
    "  " PARAM_SECTOR
#define CMD_IMPORT_EXAMPLE                                                           \
    "  " CMD_IMPORT                                                                  \
    " disk.adf sector.dat 100 = import sector from file to sector 100 in disk.adf\n" \
    "  " CMD_IMPORT " disk.adf sectors.dat 200 = import multiple sectors from file starting at sector 200 in disk.adf"

// TODO: DEPRECATED - IMPORTS SECTORS FROM EXTERNAL FILE -------------
static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    char*     source_file = NULL;
    char*     adf_file_name = NULL;
    ADF_File* adf = NULL;
    FILE*     input_file = NULL;
    vector_t* sectors = malloc(sizeof(vector_t));
    vector_init(sectors);

    errorlevel = validate_param_count_full(params_count, 5, CMD_IMPORT, CMD_IMPORT_PARAMS, CMD_IMPORT_PARAMS_VALUES, CMD_IMPORT_DESC, CMD_IMPORT_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    adf_file_name = params[2];
    adf = image_read(adf_file_name);
    errorlevel = validate_adf(adf, adf_file_name);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    source_file = params[3];
    input_file = fopen(source_file, "rb");
    errorlevel = validate_file(input_file, source_file);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    errorlevel = parse_and_validate_sectors(params[4], sectors, adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    adf_write_data_to_sectors(input_file, adf, sectors->data[0]);
    if (ferror(input_file)) {
        errorlevel = ERRORLEVEL_READ_ERROR;
        goto cleanup;
    }
    if (adf_write(adf) != FN_OK) {
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }
    if (show_messages) printf("Sectors imported.\n");

cleanup:
    vector_cleanup(sectors);
    free(sectors);
    if (input_file) fclose(input_file);
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(import, IMPORT, 2, false, "sector");
