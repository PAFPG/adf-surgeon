#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "../utils/adf_extract.h"
#include "../utils/color.h"
#include "../utils/logs.h"
#include "../utils/pl_enc.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "../utils/utils-file.h"
#include "command.h"

#define CMD_EXTRACT_FILE "extract-file"
#define CMD_EXTRACT_FILE_PARAMS "<adf> <amiga_file_path> [output_file_path] [--file-header=XXXX] [--use-seq [--start-data-block=XXX]]"
#define CMD_EXTRACT_FILE_PARAMS_VALUES                                                              \
    "  " PARAM_ADF                                                                                  \
    "  " PARAM_AMIGA_FILE_PATH                                                                      \
    "  " PARAM_OUTPUT_FILE_PATH                                                                     \
    "  " PARAM_FILEHEADER                                                                           \
    "  --use-seq = use sequence numbers in data block headers, instead of file header (OFS only)\n" \
    "  --start-data-block = start at given block and follow blocks sequence (OFS only, with --use-seq only)\n"
#define CMD_EXTRACT_FILE_DESC "Extract file from ADF to local file"
#define CMD_EXTRACT_FILE_EXAMPLE                                                                                             \
    "  " CMD_EXTRACT_FILE                                                                                                    \
    " disk.adf s/startup-sequence ss.txt - extract statup-sequence file to ss.txt\n"                                         \
    "  " CMD_EXTRACT_FILE                                                                                                    \
    " disk.adf does-not-matter somefile.txt --file-header=1048 - extract file with FileHeaderBlock located at sector 1048\n" \
    "  " CMD_EXTRACT_FILE                                                                                                    \
    " disk.adf game.exe game.exe --use-seq - extract file game.exe, but use OFS DataBlock sequence as a method\n"            \
    "  " CMD_EXTRACT_FILE " disk.adf does-not-matter damaged.dat --use-seq --start-data-block=450 - extract file fragment starting at block 450 and following sequence (OFS only)"

static bool read_sector_option(char** params, int* count, const char* option, int* sector) {
    char* value = NULL;
    if (!parse_string_argument(params, count, option, &value)) return true;
    if (!value) return false;
    char* end;
    errno = 0;
    long number = strtol(value, &end, 10);
    bool ok = *value >= '0' && *value <= '9' && !*end && !errno && number <= INT_MAX;
    free(value);
    if (ok) *sector = (int)number;
    return ok;
}

static int execute(int params_count, char* params[]) {
    int errorlevel = EXIT_SUCCESS;

    char*     source_file = NULL;
    char*     amiga_file_path = NULL;
    char*     exported_file_path = NULL;
    ADF_File* source_adf = NULL;
    mem_buffer_t data = mem_buffer_init();
    size_t block_count = 0;

    int file_header = -1, start_data_block = -1;
    if (!read_sector_option(params, &params_count, "--file-header", &file_header) ||
        !read_sector_option(params, &params_count, "--start-data-block", &start_data_block)) {
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    bool has_file_header = file_header >= 0;
    bool has_start_data_block = start_data_block >= 0;

    int use_seq = check_param(&params_count, params, "--use-seq");

    if (params_count > 5 || (params_count == 5 && params[4][0] == '-') || (has_start_data_block && !use_seq)) {
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    errorlevel = validate_param_count_full(params_count, 4, CMD_EXTRACT_FILE, CMD_EXTRACT_FILE_PARAMS, CMD_EXTRACT_FILE_PARAMS_VALUES, CMD_EXTRACT_FILE_DESC, CMD_EXTRACT_FILE_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    source_file = params[2];
    source_adf = image_read(source_file);
    errorlevel = validate_adf(source_adf, source_file);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (has_file_header) {
        errorlevel = validate_sector_adf(source_adf, file_header);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    }
    if (has_start_data_block) {
        errorlevel = validate_sector_adf(source_adf, start_data_block);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    }

    amiga_file_path = params[3];
    errorlevel = validate_string(amiga_file_path, "amiga_file_path");
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    replace_backslash_with_slash(amiga_file_path);

    if (params_count == 5) {
        exported_file_path = params[4];
    } else {
#ifdef __linux__
        exported_file_path = (char*)get_last_path_component(amiga_file_path);
        if (!safe_output_component(exported_file_path)) {
            log_message(LOG_ERROR, "Unsafe output filename.\n");
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
#else
        exported_file_path = sanitize_amiga_filename(get_last_path_component(amiga_file_path));
#endif
    }
    errorlevel = validate_string(exported_file_path, "exported_file_path");
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (use_seq && source_adf->is_ffs) {
        log_message(LOG_ERROR, "FFS has no data block header; remove --use-seq.\n");
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    if (!has_file_header && !has_start_data_block) {
        DirectoryEntries entries;
        DirectoryEntries_init(&entries);
        if (adf_extract_entries(source_adf, &entries) == FN_OK) {
            DirectoryEntry* entry = DirectoryEntries_find_by_path(&entries, amiga_file_path);
            if (entry && !entry->is_dir) file_header = (int)entry->sector;
        }
        DirectoryEntries_free(&entries);
    }
    if (adf_read_extract_data(source_adf, file_header, use_seq, start_data_block, &data, &block_count) != FN_OK) {
        log_message(LOG_ERROR, "Unable to read ADF file: %s\n", amiga_file_path);
        errorlevel = ERRORLEVEL_EXTRACT_ERROR;
        goto cleanup;
    }
    if (show_verbose_messages) {
        if (use_seq) printf("Found %zu OFS data block(s) in sequence\n", block_count);
        else printf("Found file header for \"%s\" in sector %d, size: %zu, data blocks: %zu\n", amiga_file_path, file_header, data.size, block_count);
    }
    if (pl_enc && data.size) translate_buffer_to_pl(&data);
    if (test_run) {
        if (show_messages) printf("Would extract %s to %s (%zu bytes).\n", amiga_file_path, exported_file_path, data.size);
    } else if (write_data_to_file(exported_file_path, data) != FN_OK) {
        errorlevel = ERRORLEVEL_EXTRACT_ERROR;
    } else if (show_messages) {
        printf("File \"%s%s%s\" saved to \"%s%s%s\" (%zu bytes).\n", C_FIL, amiga_file_path, C_RST, C_FIL, exported_file_path, C_RST, data.size);
    }

cleanup:
    mem_buffer_free(&data);
    if (source_adf) adf_free(source_adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(extract_file, EXTRACT_FILE, 2, true, "fs", "extract");
