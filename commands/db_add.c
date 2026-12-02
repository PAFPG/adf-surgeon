#ifdef DEBUG

#include <stdio.h>
#include <string.h>

#include "../utils/file_database.h"
#include "../utils/globals.h"
#include "../utils/color.h"
#include "../utils/logs.h"
#include "../utils/print.h"
#include "../utils/utils.h"
#include "command.h"
#include "commands.h"

#define CMD_DB_ADD "db-add"
#ifdef __linux__
#define CMD_DB_ADD_PARAMS "<adf> <amiga_file_pattern> --out=<new.xml>"
#else
#define CMD_DB_ADD_PARAMS "<adf> <amiga_file_pattern>"
#endif
#define CMD_DB_ADD_PARAMS_VALUES \
    "  " PARAM_ADF_PATTERN       \
    "  " PARAM_AMIGA_FILEDIR_PATTERN
#define CMD_DB_ADD_DESC "Add files from an ADF to the CRC32 identification database"
#define CMD_DB_ADD_EXAMPLE \
    "  dev db-add workbench.adf C/* = add all commands from C to databases/files.xml"

static int execute(int params_count, char* params[]) {
    ADF_File*             adf = NULL;
    FileDatabaseAddResult result;
    int                   errorlevel;
    char                  count[32];

    errorlevel = open_adf_arg(params_count, params, 4, &command_db_add, 2, &adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    errorlevel = validate_string(params[3], "amiga_file_pattern");
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    replace_backslash_with_slash(params[3]);
    if (file_database_add_from_adf(adf, params[3], &result) != FN_OK) {
        log_message(LOG_ERROR, "Unable to add matching files to databases/files.xml.\n");
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }
    if (result.matched == 0) {
        log_message(LOG_ERROR, "No files matched the Amiga path pattern.\n");
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }
#ifdef __linux__
    if (!test_run && (!out || !out[0])) {
        log_message(LOG_ERROR, "Specify --out=<new.xml> or --dry-run.\n");
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    if (!test_run && file_database_save(out) != FN_OK) {
#else
    if (file_database_save(NULL) != FN_OK) {
#endif
        log_message(LOG_ERROR, "Unable to write databases/files.xml.\n");
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }
    if (result.read_errors) {
        log_message(LOG_WARNING,
                    "Some matched files could not be read; readable files were added.\n");
    }
    print_field_label("Matched");
    snprintf(count, sizeof(count), "%zu", result.matched);
    print_field_string(count, FIELD_LEN, C_DEF, SD_NL);
    print_field_label("Added");
    snprintf(count, sizeof(count), "%zu", result.added);
    print_field_string(count, FIELD_LEN, C_DEF, SD_NL);
    print_field_label("Duplicates");
    snprintf(count, sizeof(count), "%zu", result.duplicates);
    print_field_string(count, FIELD_LEN, C_DEF, SD_NL);
    errorlevel = ERRORLEVEL_OK;

cleanup:
    if (adf) adf_free(adf);
    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(db_add, DB_ADD, 2, false, "dev", "db-add");

#endif
