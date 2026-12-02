#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_LABEL "label"
#define CMD_LABEL_PARAMS "<adf> [new_label [--out=<new.adf>]]"
#define CMD_LABEL_EXAMPLE                                                           \
    "  image label"                                                                 \
    " disk.adf = show current disk label\n"                                         \
    "  image label disk.adf MyNewLabel = change disk.adf label to \"MyNewLabel\"\n" \
    "  image label disk.adf MyNewLabel --out=relabeled.adf = save a relabeled copy"
#define CMD_LABEL_DESC "Get or set DOS disk label"
#define CMD_LABEL_PARAMS_VALUES \
    "  " PARAM_ADF              \
    "  new_label = new disk label to set"

static int execute(int params_count, char* params[]) {
    int errorlevel = EXIT_SUCCESS;

    char*     adf_file_name = NULL;
    ADF_File* adf = NULL;

    errorlevel = validate_param_count_full(params_count, 3, CMD_LABEL, CMD_LABEL_PARAMS, CMD_LABEL_PARAMS_VALUES, CMD_LABEL_DESC, CMD_LABEL_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

#ifdef __linux__
    if (out && !is_raw_adf_path(out)) {
        print_command_usage(params[0], CMD_LABEL, CMD_LABEL_PARAMS);
        return ERRORLEVEL_BAD_PARAMS;
    }
#endif
    if (params_count > 4 || (params_count == 3 && out) ||
        (params_count == 4 && (!params[3][0] || params[3][0] == '-'))) {
        print_command_usage(params[0], CMD_LABEL, CMD_LABEL_PARAMS);
        return ERRORLEVEL_BAD_PARAMS;
    }
    adf_file_name = params[2];
    adf = image_read(adf_file_name);
    errorlevel = validate_dos_adf(adf, adf_file_name, false);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (params_count == 4 && strlen(params[3]) > 0) {
        if (strlen(params[3]) > MAX_NAME_LENGTH) {
            log_message(LOG_ERROR, "Label too long, limit: %d\n", MAX_NAME_LENGTH);
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        } else {
            adf_set_label(adf, params[3]);
            if (adf_write(adf) != FN_OK) {
                errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
                goto cleanup;
            }
#ifndef __linux__
            if (show_messages) {
                // Print the disk label
                printf(test_run ? "Dry run: disk label \"%s\" would be set.\n"
                                : "New disk label: \"%s\" has been set.\n",
                       params[3]);
            }
#endif
        }
    } else {
#ifdef __linux__
        DiskLabels disk_labels = adf_get_disk_labels(adf, 0);
#else
        DiskLabels disk_labels = adf_get_disk_labels(adf, 1);
#endif

        if (show_messages) {
            // Print the disk label
            printf("%s\n", disk_labels.label);
        }
    }

cleanup:
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(label, LABEL, 2, false, "image", "label");
