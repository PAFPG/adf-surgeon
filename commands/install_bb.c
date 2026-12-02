#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/bootblocks.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_INSTALL_BB "install-bb"
#define CMD_INSTALL_BB_PARAMS "<adf> [--fs=ofs1|ofs2|ffs]"
#define CMD_INSTALL_BB_DESC "Install standard bootblock (useful for removing bootblock viruses)"
#define CMD_INSTALL_BB_PARAMS_VALUES                             \
    "  " PARAM_ADF                                               \
    "  --fs        = bootblock filesystem: ofs1, ofs2, or ffs\n" \
    "              defaults to detected filesystem; OFS selects ofs1\n"
#define CMD_INSTALL_BB_EXAMPLE                                                    \
    "  block install-bb disk.adf --fs=ofs1 = install Old File System bootblock\n" \
    "  block install-bb disk.adf = detect filesystem and install matching bootblock"

static int execute(int params_count, char* params[]) {
    int         errorlevel = EXIT_SUCCESS;
    char*       filesystem = NULL;
    const char* filesystem_type = NULL;
    char*       dest_file = NULL;
    ADF_File*   dest_adf = NULL;

    parse_string_argument(params, &params_count, "--fs", &filesystem);

    if (params_count > 3) {
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    errorlevel = validate_param_count_full(params_count, 3, CMD_INSTALL_BB, CMD_INSTALL_BB_PARAMS, CMD_INSTALL_BB_PARAMS_VALUES, CMD_INSTALL_BB_DESC, CMD_INSTALL_BB_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    dest_file = params[2];
    dest_adf = image_read(dest_file);
    errorlevel = validate_adf(dest_adf, dest_file);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (!filesystem && (dest_adf->is_nodos || dest_adf->data[3] > 1)) {
        log_message(LOG_ERROR, "Cannot install a plain OFS/FFS bootblock automatically on this filesystem.\n");
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    filesystem_type = filesystem != NULL ? filesystem : (dest_adf->is_ffs ? "ffs" : "ofs1");
    if (strcmpi(filesystem_type, "ofs1") != 0 && strcmpi(filesystem_type, "ofs2") != 0 && strcmpi(filesystem_type, "ffs") != 0) {
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    vector_t sectors;
    vector_init(&sectors);
    vector_push_distinct(&sectors, 0);
    vector_push_distinct(&sectors, 1);
    adf_wipe_sectors_dt(dest_adf, &sectors);
    vector_cleanup(&sectors);

    if (strcmpi(filesystem_type, "ofs1") == 0) {
        const uint8_t* bootblock_data = OFS1;
        size_t         bootblock_size = sizeof(OFS1);
        adf_install_bootblock(dest_adf, bootblock_data, bootblock_size);
    } else if (strcmpi(filesystem_type, "ofs2") == 0) {
        const uint8_t* bootblock_data = OFS2;
        size_t         bootblock_size = sizeof(OFS2);
        adf_install_bootblock(dest_adf, bootblock_data, bootblock_size);
    } else if (strcmpi(filesystem_type, "ffs") == 0) {
        const uint8_t* bootblock_data = FFS;
        size_t         bootblock_size = sizeof(FFS);
        adf_install_bootblock(dest_adf, bootblock_data, bootblock_size);
    } else {
        log_message(LOG_ERROR, "Unknown filesystem: %s\n", filesystem_type);
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    if (adf_write(dest_adf) != FN_OK) {
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }
    if (show_messages) {
        printf("Bootblock installed.\n");
    }

cleanup:
    if (dest_adf) adf_free(dest_adf);
    if (filesystem) free(filesystem);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(install_bb, INSTALL_BB, 2, false, "block", "install-bb");
