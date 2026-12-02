// command_dir.c
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/utils.h"
#include "../utils/utils-file.h"
#include "../utils/color.h"
#include "../utils/print.h"
#include "command.h"

#define CMD_DIR "dir"
#define CMD_DIR_DESC "List directory of ADF file"
#define CMD_DIR_PARAMS                                                  \
    "<adf_pattern> [amiga_path_pattern] "                               \
    "[--sectors] [--crc32] [--id] [--entropy] [--date] [--protection] " \
    "[--version] [--comment] [--integrity] [--header] [--parent] [--first-data] [--chain] [--deleted] [--orphans] [--ranges] [--path] [--all] [--from-rootblock] [--amiga-path-regex=<regex>]"
#define CMD_DIR_PARAMS_VALUES                                                                                            \
    "  " PARAM_ADF_PATTERN                                                                                               \
    "  " PARAM_AMIGA_FILEDIR_PATTERN                                                                                     \
    "  --sectors = show occupied sectors\n"                                                                              \
    "  --crc32 = show crc32 checksum of files\n"                                                                         \
    "  --id = identify files by crc32 using databases/files.xml\n"                                                       \
    "  --entropy = show entropy of files (0..8, data randomness, low for repeating bytes, high for compressed/random)\n" \
    "  --date = show dates\n"                                                                                            \
    "  --protection = show protection bits\n"                                                                            \
    "  --version = show detected Amiga executable/library version\n"                                                     \
    "  --comment = show comments\n"                                                                                      \
    "  --integrity = show file and directory integrity status\n"                                                         \
    "  --header = show file/dir header sector number\n"                                                                  \
    "  --parent = show file/dir parent sector number\n"                                                                  \
    "  --first-data = show file's first data sector number\n"                                                            \
    "  --chain = show next chain sector number (file/dir with same hash in chain)\n"                                     \
    "  --all = show all above\n"                                                                                         \
    "  --path = show full amiga path\n"                                                                                  \
    "  --deleted = show deleted entries (entries not present in hash tables)\n"                                          \
    "  --orphans = show orphaned sectors (data sectors with missing file header)\n"                                      \
    "  --ranges = used together with --sectors, displays sectors as ranges, e.g. 100-103 instead of 100,101,102,103\n"   \
    "  --from-rootblock = use OS standard method for getting directory (rootblock) instead of sweeping all sectors\n"    \
    "  --amiga-path-regex=<regex> = filter full Amiga paths using a regular expression (mutually exclusive with amiga_path_pattern)"
#define CMD_DIR_EXAMPLE                                                                               \
    "  " CMD_DIR                                                                                      \
    " disk1.adf --date --crc32 = show directory of disk1.adf wit additional date and crc32 columns\n" \
    "  " CMD_DIR                                                                                      \
    " disk1.adf data* = show directory entries starting with \"data\"\n"                              \
    "  " CMD_DIR " disk1.adf --deleted --orphans = show directory entries including deleted + list of orphans"
#define CMD_DIR_MIN_PARAMS_COUNT 3

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    ADF_File* adf = NULL;

    if (out) {
        log_message(LOG_ERROR, "Directory listing does not write an image.\n");
        return ERRORLEVEL_BAD_PARAMS;
    }
#ifdef __linux__
    bool paths_only = params_count == CMD_DIR_MIN_PARAMS_COUNT && !raw && !raw2 && !quiet;
#endif
    char*                path = NULL;
    char*                path_match_pattern = NULL;
    char*                path_regex = NULL;
    SearchPattern        path_matcher;
    const SearchPattern* path_matcher_ptr = NULL;

    int      use_light_dir = check_param(&params_count, params, "--from-rootblock");
    int      all = check_param(&params_count, params, "--all");
    int      comment_requested = check_param(&params_count, params, "--comment");
    DirFlags dir_flags = {
      .show_comment = comment_requested || all,
      .keep_empty_comment = comment_requested,
      .show_crc = check_param(&params_count, params, "--crc32") || all,
      .show_id = check_param(&params_count, params, "--id") || all,
      .show_date = check_param(&params_count, params, "--date") || all,
      .show_entropy = check_param(&params_count, params, "--entropy") || all,
      .show_flags = check_param(&params_count, params, "--protection") || all,
      .show_version = check_param(&params_count, params, "--version"),
      .show_sectors = check_param(&params_count, params, "--sectors") || all,
      .show_deleted = check_param(&params_count, params, "--deleted"),
      .show_orphans = check_param(&params_count, params, "--orphans"),
      .show_path = check_param(&params_count, params, "--path"),
      .show_integrity = check_param(&params_count, params, "--integrity") || all,
      .show_chain = check_param(&params_count, params, "--chain") || all,
      .show_first_data = check_param(&params_count, params, "--first-data") || all,
      .show_header = check_param(&params_count, params, "--header") || all,
      .show_parent = check_param(&params_count, params, "--parent") || all,
    };

    if (use_light_dir) {
        dir_flags.show_comment = 0;
        dir_flags.show_crc = 0;
        dir_flags.show_id = 0;
        dir_flags.show_entropy = 0;
        dir_flags.show_orphans = 0;
    }
    PrintDirOptions dir_options = {
      .show_ranges = check_param(&params_count, params, "--ranges"),
      .show_disk_info = true};

    bool has_path_regex = parse_string_argument(params, &params_count, "--amiga-path-regex", &path_regex);

    remove_dashed_arguments(&params_count, params);

    errorlevel = validate_param_count_full(params_count, CMD_DIR_MIN_PARAMS_COUNT, CMD_DIR, CMD_DIR_PARAMS, CMD_DIR_PARAMS_VALUES, CMD_DIR_DESC, CMD_DIR_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    path = params[2];
    errorlevel = validate_string(path, "path");
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (params_count == 4) {
        path_match_pattern = params[3];
        errorlevel = validate_string(path_match_pattern, "path_match_pattern");
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    }

    if (has_path_regex && path_match_pattern) {
        log_message(LOG_ERROR, "amiga_path_pattern and --amiga-path-regex are mutually exclusive.\n");
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    if (has_path_regex) {
        if (!search_pattern_init(&path_matcher, path_regex, true, false)) {
            log_message(LOG_ERROR, "Invalid regular expression in --amiga-path-regex.\n");
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        path_matcher_ptr = &path_matcher;
    } else if (path_match_pattern) {
        if (!search_pattern_init(&path_matcher, path_match_pattern, false, false)) {
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        path_matcher_ptr = &path_matcher;
    }

    adf = image_read(path);
#ifdef __linux__
    errorlevel = validate_dos_adf(adf, path, false);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (paths_only) {
        DirectoryEntries entries;
        DirFlags         flags = {0};
        DirectoryEntries_init(&entries);
        adf_get_dir_light(adf, NULL, &entries, &flags);
        for (size_t i = 0; i < entries.size; ++i) puts(entries.array[i].path);
        if (!entries.size) puts("Directory empty.");
        DirectoryEntries_free(&entries);
        goto cleanup;
    }
#else
    errorlevel = validate_adf(adf, path);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
#endif
    if (use_light_dir) {
        adf_print_dir_light_with_matcher(adf, path_matcher_ptr, &dir_flags, &dir_options);
    } else {
        adf_print_dir_with_matcher(adf, path_matcher_ptr, &dir_flags, &dir_options);
    }

cleanup:
    if (adf) adf_free(adf);
    if (path_regex) {
        free(path_regex);
    }
    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(dir, DIR, 2, true, "fs");
