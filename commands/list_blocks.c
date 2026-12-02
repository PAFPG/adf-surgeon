#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "command.h"
#include "commands.h"

#define CMD_BLOCK_INT "list-blocks"
#define CMD_BLOCK_INT_PARAMS \
    "<adf> [sectors] [--only-bad] [--only-unrecognized] [--skip-unrecognized] [--skip-ok] [--skip-checksumless] [--skip-empty] \
[--skip-used] [--only-free] [--skip-free] [--only-used] [--skip-zero] [--type=X] [--tracks]"
#define CMD_BLOCK_INT_DESC "List all blocks on disk and their types"
#define CMD_BLOCK_INT_PARAMS_VALUES                                                                         \
    "  " PARAM_ADF                                                                                          \
    "  " PARAM_SECTORS                                                                                      \
    "  " PARAM_BLOCK_TYPE                                                                                   \
    "  --only-bad = show only bad sectors and wrong checksum sectors\n"                                     \
    "  --only-unrecognized = show not recognized sectors (not AmigaDOS blocks, not empty, not bad, etc.)\n" \
    "  --skip-unrecognized = skip not recognized sectors\n"                                                 \
    "  --skip-ok = show only sectors with correct checksum\n"                                               \
    "  --skip-checksumless = skip sectors without checksum\n"                                               \
    "  --skip-empty = skip \"empty\" sectors\n"                                                             \
    "  --only-used = show sectors marked as used in BAM\n"                                                  \
    "  --skip-used = skip sectors marked as used in BAM\n"                                                  \
    "  --only-free = show sectors marked as free in BAM\n"                                                  \
    "  --skip-free = skip sectors marked as free in BAM\n"                                                  \
    "  --skip-zero = skip sectors filled with zeroes 0x00\n"                                                \
    "  " PARAM_TRACKS
#define CMD_BLOCK_INT_EXAMPLE                                                                  \
    "  block list disk.adf = list all disk sectors\n"                                          \
    "  block list disk.adf --skip-ok --skip-free = list used sectors with checksum problems\n" \
    "  block list disk.adf --only-unrecognized = list only unrecognized sectors"

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    ADF_File* source_adf = NULL;
    vector_t* sectors = malloc(sizeof(vector_t));
    vector_init(sectors);
    int              block_type = -1;
    char*            block_type_slug = NULL;
    ReturnListBlocks ret = {0};

    if (parse_string_argument(params, &params_count, "--type", &block_type_slug)) {
        block_type = get_block_type_by_slug(block_type_slug);
    }

    BlockIntegrityParams bip = {
      .only_bad = check_param(&params_count, params, "--only-bad"),
      .skip_ok = check_param(&params_count, params, "--skip-ok"),
      .skip_empty = check_param(&params_count, params, "--skip-empty"),
      .skip_checksumless = check_param(&params_count, params, "--skip-checksumless"),
      .skip_used = check_param(&params_count, params, "--skip-used") || check_param(&params_count, params, "--only-free"),
      .skip_free = check_param(&params_count, params, "--skip-free") || check_param(&params_count, params, "--only-used"),
      .only_unrecognized = check_param(&params_count, params, "--only-unrecognized"),
      .skip_unrecognized = check_param(&params_count, params, "--skip-unrecognized"),
      .skip_zero = check_param(&params_count, params, "--skip-zero"),
      .block_type = block_type,
      .show_tracks = check_param(&params_count, params, "--tracks")};

    remove_dashed_arguments(&params_count, params);

    errorlevel = open_adf_arg(params_count, params, 3, &command_list_blocks, 2, &source_adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (params_count >= 4) {
        errorlevel = parse_and_validate_sectors(params[3], sectors, source_adf);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    }

    // assert DOS disk
    // errorlevel = validate_dos(source_adf);
    // if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    ret = adf_list_blocks(source_adf, &bip, sectors);
    if (ret.allocation_failed) {
        errorlevel = EXIT_FAILURE;
        goto cleanup;
    }

    if (show_messages || raw || raw2) {
        adf_print_list_blocks(&ret, &bip);
    }

    if (show_messages) {
        printf("\nDisplayed %zu sector(s)\n", ret.displayed_count);
        if (ret.bad_sectors == 0) {
            printf("No damaged sectors found.\n");
        }
    }
    errorlevel = ret.bad_sectors;

cleanup:
    adf_free_list_blocks(&ret);
    if (source_adf) adf_free(source_adf);
    vector_cleanup(sectors);
    free(sectors);
    if (block_type_slug != NULL) {
        free(block_type_slug);
    }

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(list_blocks, BLOCK_INT, 2, true, "block", "list");
