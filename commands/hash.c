#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_HASH "hash"
#define CMD_HASH_PARAMS "<hex|string> <name to hash as hex|string> [--intl]"
#define CMD_HASH_DESC "Calculate hash for directory entry (Rootblock, FileHeader and DirHeader hash tables)"
#define CMD_HASH_PARAMS_VALUES \
    "  " PARAM_STRING_HEX_TYPE \
    "  " PARAM_STRING_HEX      \
    "  --intl = use International Mode when calculating hash\n"
#define CMD_HASH_EXAMPLE                                                              \
    "  dev name-hash string asl.library = show hash value for name \"asl.library\"\n" \
    "  dev name-hash hex \"4B 52 5A 59 DE D3 57 4B 49\" --intl = show hash value for name \"KRZYŻÓWKI\" (written as hex values) in International Mode"

static int execute(int params_count, char* params[]) {
    int errorlevel = EXIT_SUCCESS;

    uint8_t* string_data = NULL;
    size_t   string_size = 0;

    // parse switches first (if any)
    int use_intl = check_param(&params_count, params, "--intl");
    remove_dashed_arguments(&params_count, params);

    errorlevel = validate_param_count_full(params_count, 4, CMD_HASH, CMD_HASH_PARAMS, CMD_HASH_PARAMS_VALUES, CMD_HASH_DESC, CMD_HASH_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (strcmp(params[2], "hex") == 0) {
        hex_string_to_binary(params[3], &string_data, &string_size);
        if (!string_data || !string_size) {
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
    } else {
        string_size = strlen(params[3]);
        string_data = params[3];
    }

    uint32_t hash = adf_hash_name(string_data, use_intl);

    if (raw || raw2) {
        printf("%d\n", hash);
    } else if (!quiet) {
        printf("Hash for %s is %d\n", string_data, hash);
    }

cleanup:
    if (params_count > 2 && strcmp(params[2], "hex") == 0 && string_data != NULL) {
        free(string_data);
    }
#ifdef _WIN32
    return EXIT_SUCCESS;  // Preserve the legacy Windows help status.
#else
    return errorlevel;
#endif
}

DEFINE_COMMAND_WITH_GROUP_OPERATION(hash, HASH, "dev", "name-hash");
