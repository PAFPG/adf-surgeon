#include <stdio.h>
#include <string.h>

#include "../utils/adf_file_matching.h"
#include "../utils/adf_operations.h"
#include "../utils/color.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/print.h"
#include "../utils/utils.h"
#include "command.h"
#include "commands.h"

#define CMD_TYPE "type"
#define CMD_TYPE_PARAMS "<adf> <amiga_file_pattern> [--text] [--hex]"
#define CMD_TYPE_DESC "Print given file in terminal"
#define CMD_TYPE_PARAMS_VALUES                                                  \
    "  " PARAM_ADF                                                              \
    "  " PARAM_AMIGA_FILE_PATTERN                                               \
    "  --text = assume file is text (override automatic file type detection)\n" \
    "  --hex = assume file is binary (override automatic file type detection)"
#define CMD_TYPE_EXAMPLE                                                          \
    "  " CMD_TYPE                                                                 \
    " disk.adf c/Assign = print executable file as hex (auto)\n"                  \
    "  " CMD_TYPE                                                                 \
    " disk.adf s/startup-sequence = print startup-sequence file as text (auto)\n" \
    "  " CMD_TYPE " disk.adf dict --hex = print dict file as hex (override)\n"

int adf_type_file(const ADF_File* adf, char* file_path, int as_text, int as_hex) {
    mem_buffer_t file = adf_read_file_to_mem_buffer(adf, file_path);

    if (file.data != NULL) {
        print_buffer_data(file, as_text, as_hex, 0);
    } else {
        log_message(LOG_ERROR, "File not found or does not have data blocks!\n");
    }
    mem_buffer_free(&file);
    return EXIT_SUCCESS;
}

typedef struct
{
    int as_text;
    int as_hex;
} TypeOptions;

static int type_matching_file(const ADF_File* adf, const DirectoryEntry* entry,
                              const mem_buffer_t* file, size_t match_index,
                              size_t match_count, void* context) {
    const TypeOptions* options = (const TypeOptions*)context;

    (void)adf;
    (void)match_index;
    if (match_count > 1 && show_messages) {
        print_header(entry->path, C_HEADER, NULL, HDR_STYLE_WAVY);
    }
    print_buffer_data(*file, options->as_text, options->as_hex, 0);
    return FN_OK;
}

static int execute(int params_count, char* params[]) {
    int errorlevel = EXIT_SUCCESS;

    ADF_File* adf = NULL;
    char*     amiga_file_pattern = NULL;
    size_t    matched_files = 0;

    int         as_text = check_param(&params_count, params, "--text");
    int         as_hex = check_param(&params_count, params, "--hex");
    TypeOptions options = {as_text, as_hex};

    errorlevel = open_adf_arg(params_count, params, 4, &command_type, 2, &adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    amiga_file_pattern = params[3];
    errorlevel = validate_string(amiga_file_pattern, "amiga_file_pattern");
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    replace_backslash_with_slash(amiga_file_pattern);

    errorlevel = adf_for_each_matching_file(adf, amiga_file_pattern, type_matching_file,
                                            &options, &matched_files);
    if (errorlevel == FN_FAIL) {
        log_message(LOG_ERROR, "Unable to read a matching file.\n");
        errorlevel = ERRORLEVEL_READ_ERROR;
    } else if (matched_files == 0) {
        log_message(LOG_ERROR, "File not found or does not have data blocks!\n");
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
    }

cleanup:
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(type, TYPE, 2, true, "fs");
