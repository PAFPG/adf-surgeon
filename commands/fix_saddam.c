#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/adf_repair.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "../utils/utils-file.h"
#include "../utils/color.h"
#include "../utils/print.h"
#include "command.h"

#define CMD_SADDAM "fix-saddam"
#ifdef __linux__
#define CMD_SADDAM_PARAMS "<ofs.adf> [--out=<new.adf> | --test-run]"
#define CMD_SADDAM_DESC "Restore verified Saddam-damaged OFS file data; leave bootblock and allocation metadata unchanged"
#define CMD_SADDAM_PARAMS_VALUES "  " PARAM_ADF
#define CMD_SADDAM_EXAMPLE "  fs repair-saddam disk.adf --out=repaired.adf"
#else
#define CMD_SADDAM_PARAMS "<adf_pattern>"
#define CMD_SADDAM_DESC "Repair Saddam virus damages. Decrypt encrypted sectors and correct BAM entries in rootblock"
#define CMD_SADDAM_PARAMS_VALUES \
    "  " PARAM_ADF_PATTERN
#define CMD_SADDAM_EXAMPLE \
    "  " CMD_SADDAM " disk.adf - repair disk.adf damaged by Saddam virus"
#endif
#define CMD_SADDAM_MIN_PARAMS_COUNT 3

static int execute(int params_count, char *params[]) {
    int       errorlevel = EXIT_SUCCESS;
    ADF_File *adf = NULL;
#ifndef __linux__
    remove_dashed_arguments(&params_count, params);
#endif

    errorlevel = validate_param_count_full(params_count, CMD_SADDAM_MIN_PARAMS_COUNT, CMD_SADDAM, CMD_SADDAM_PARAMS, CMD_SADDAM_PARAMS_VALUES, CMD_SADDAM_DESC, CMD_SADDAM_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    adf = image_read(params[2]);
    errorlevel = validate_adf(adf, params[2]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
#ifdef __linux__
    if (params_count != 3) {
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    size_t restored, rejected;
    if (adf_repair_saddam_data(adf, &restored, &rejected) != FN_OK) {
        fprintf(stderr, "Expected an OFS disk with a rootblock.\n");
        errorlevel = ERRORLEVEL_NO_DOS;
        goto cleanup;
    }
    if (adf_write(adf) != FN_OK) errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
    else if (show_messages) printf("%s %zu verified OFS data sector(s); skipped %zu unverified candidate(s).\n",
                                   test_run ? "Would restore" : "Restored", restored, rejected);
#else
    errorlevel = adf_fix_saddam(adf);
    if (errorlevel < 0) goto cleanup;
    if (adf_write(adf) != FN_OK) {
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }
    if (errorlevel > 0) {
        printf("%s%s%s: Rootblock fixed.\n", C_FIL,
               get_path_without_current_directory(params[2]), C_RST);
    }
#endif

cleanup:
    if (adf) adf_free(adf);
    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(fix_saddam, SADDAM, 2, true, "fs", "repair-saddam");
