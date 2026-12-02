#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_BAM "bam"
#define CMD_BAM_PARAMS "<subcommand> <adf> [sectors] [--verbose]"
#define CMD_BAM_PARAMS_VALUES                                   \
    "  subcommand = show, get, mark-used, mark-free, rebuild\n" \
    "  " PARAM_ADF                                              \
    "  " PARAM_SECTORS                                          \
    "  --verbose - show additional ruler/guide with numbers"
#define CMD_BAM_DESC "Show, get, mark sectors used or free in BAM, or rebuild BAM"
#define CMD_BAM_EXAMPLE                                                 \
    "  " CMD_BAM                                                        \
    " show disk.adf           - show BAM in graphical form\n"           \
    "  " CMD_BAM                                                        \
    " show disk.adf --verbose - show BAM with block types\n"            \
    "  " CMD_BAM                                                        \
    " get disk.adf 20         - show status of sector 20 (used/free)\n" \
    "  " CMD_BAM                                                        \
    " mark-used disk.adf 20   - mark sector 20 as used\n"               \
    "  " CMD_BAM                                                        \
    " mark-free disk.adf 20   - mark sector 20 as free\n"               \
    "  " CMD_BAM " rebuild disk.adf        - rebuild Block Allocation Map (validate disk)"

static int execute(int params_count, char* params[]) {
    int errorlevel = EXIT_SUCCESS;

    char*     source_file = NULL;
    char*     subcommand = params[2];
    ADF_File* source_adf = NULL;
    vector_t  sectors;
    vector_init(&sectors);

    errorlevel = validate_param_count_full(params_count, 4, CMD_BAM, CMD_BAM_PARAMS, CMD_BAM_PARAMS_VALUES, CMD_BAM_DESC, CMD_BAM_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    source_file = params[3];
    source_adf = image_read(source_file);
    errorlevel = validate_adf(source_adf, source_file);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (strcmp(subcommand, "rebuild") == 0 && params_count == 5 && strcmp(params[4], "-c") == 0) {
        --params_count; /* Legacy rebuild spelling. */
    }
    bool needs_sectors = strcmp(subcommand, "get") == 0 || strcmp(subcommand, "mark-used") == 0 || strcmp(subcommand, "mark-free") == 0;
    if ((needs_sectors && params_count != 5) ||
        (!needs_sectors && (strcmp(subcommand, "show") == 0 || strcmp(subcommand, "rebuild") == 0) && params_count != 4)) {
        print_command_usage(params[0], CMD_BAM, CMD_BAM_PARAMS);
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    if (out && (strcmp(subcommand, "get") == 0 || strcmp(subcommand, "show") == 0)) {
        log_message(LOG_ERROR, "BAM show/get does not write an image.\n");
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    if (needs_sectors) {
        errorlevel = parse_and_validate_sectors(params[4], &sectors, source_adf);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
        for (size_t i = 0; i < sectors.size; ++i) {
            if (sectors.data[i] < 2) {
                log_message(LOG_ERROR, "Boot sectors have no BAM entry.\n");
                errorlevel = ERRORLEVEL_PARAM_ERROR;
                goto cleanup;
            }
        }
    }

    errorlevel = validate_dos_adf(source_adf, source_file, false);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (!source_adf->bitmap_block) {
        log_message(LOG_ERROR, "BAM not found.\n");
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }

    if (strcmp(subcommand, "show") == 0) {
        adf_show_bam(source_adf);
    } else if (strcmp(subcommand, "mark-used") == 0 || strcmp(subcommand, "mark-free") == 0) {
        bool used = strcmp(subcommand, "mark-used") == 0;
        adf_set_bam_dt(source_adf, &sectors, used);
        if (adf_write(source_adf) != FN_OK)
            errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        else if (show_messages)
            printf("BAM sectors marked as %s.\n", used ? "used" : "free");
    } else if (strcmp(subcommand, "rebuild") == 0) {
        errorlevel = adf_rebuild_bam(source_adf);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
        if (!is_adf_dirty(source_adf)) {
            if (show_messages) log_message(LOG_INFO, "BAM is already valid; no rebuild needed.\n");
            goto cleanup;
        }
        if (adf_write(source_adf) != FN_OK) {
            errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
            goto cleanup;
        }
        if (show_messages) {
            log_message(LOG_INFO, test_run ? "BAM rebuild needed (test run; no changes saved).\n" : "BAM rebuilt.\n");
        }
    } else if (strcmp(subcommand, "get") == 0) {
        errorlevel = exit_code_from_count(adf_print_bam_sectors(source_adf, &sectors));
    } else {
        log_message(LOG_ERROR, "Unknown subcommand: %s\n", subcommand);
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

cleanup:
    vector_cleanup(&sectors);
    if (source_adf) adf_free(source_adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(bam, BAM, 3, true, "fs");
