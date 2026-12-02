#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_DISK_TIME "disk-time"
#define CMD_DISK_TIME_PARAMS "<adf> <created|modified|root-modified> <new_date>"
#define CMD_DISK_TIME_PARAMS_VALUES                   \
    "  " PARAM_ADF                                    \
    "  field = created, modified, or root-modified\n" \
    "  " PARAM_DATE
#define CMD_DISK_TIME_DESC "Change a date stored in the ADF rootblock"
#define CMD_DISK_TIME_EXAMPLE "  image date disk.adf modified \"20.02.2024 12:34:56.78\""

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    ADF_File* adf = NULL;
    uint32_t  days = 0, mins = 0, ticks = 0;

    errorlevel = validate_param_count_full(params_count, 5, CMD_DISK_TIME, CMD_DISK_TIME_PARAMS, CMD_DISK_TIME_PARAMS_VALUES, CMD_DISK_TIME_DESC, CMD_DISK_TIME_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (params_count != 5) return ERRORLEVEL_BAD_PARAMS;
    if ((strcmp(params[3], "created") != 0 && strcmp(params[3], "modified") != 0 && strcmp(params[3], "root-modified") != 0) ||
        !string_to_datetime(params[4], &days, &mins, &ticks)) {
        log_message(LOG_ERROR, "Invalid disk-time field or date.\n");
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    adf = image_read(params[2]);
    errorlevel = validate_dos_adf(adf, params[2], false);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    AmigaTime timestamp = {days, mins, ticks};
    errorlevel = adf_set_disk_time(adf, params[3], &timestamp);
    if (errorlevel == FN_OK) {
        if (adf_write(adf) != FN_OK) {
            errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
            goto cleanup;
        }
        if (show_messages) {
            printf("Disk %s date changed to %s.\n", params[3], params[4]);
        }
    }

cleanup:
    if (adf) adf_free(adf);
    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(disk_time, DISK_TIME, 2, false, "image", "date");