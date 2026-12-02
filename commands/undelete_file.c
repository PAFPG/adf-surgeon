#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/adf_links.h"
#include "../utils/constants.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_UNDELETE "undelete"
#define CMD_UNDELETE_PARAMS "<adf> [amiga_path_pattern] [--header=XXX] [--dir-name=NAME] [--dir-header=XXX]"
#define CMD_UNDELETE_DESC "Undelete file/dir in ADF, if possible"
#define CMD_UNDELETE_PARAMS_VALUES                                                                      \
    "  " PARAM_ADF                                                                                      \
    "  " PARAM_AMIGA_FILEDIR_PATTERN                                                                    \
    "  --header=XXX = file or directory header sector, used when a wiped parent prevents path lookup\n" \
    "  --dir-name=NAME = name of recreated lost-dir@sector directory (default: lost-dir-XXX)\n"         \
    "  --dir-header=XXX = directory header or rootblock sector number (where the file will be restored, needed if original parent is lost)"
#define CMD_UNDELETE_EXAMPLE                                                              \
    "  " CMD_UNDELETE                                                                     \
    " disk.adf s/startup-sequence - undeletes s/startup-sequence\n"                       \
    "  " CMD_UNDELETE                                                                     \
    " disk.adf fonts - undeletes fonts directory\n"                                       \
    "  " CMD_UNDELETE                                                                     \
    " disk.adf --header=884 --dir-header=880 - recovers header 884 under rootblock 880\n" \
    "  " CMD_UNDELETE                                                                     \
    " disk.adf lost-dir@883 --dir-name=C --dir-header=882 - recreates directory C in sector 883 under sector 882"

static bool parse_lost_dir_path(const char* path, int* sector) {
    int parsed_length = 0;
    return sscanf(path, MARK_DELETED_DIR "@%d%n", sector, &parsed_length) == 1 &&
           path[parsed_length] == '\0';
}

static bool has_wildcard(const char* path_pattern) {
    return strchr(path_pattern, '*') != NULL || strchr(path_pattern, '?') != NULL;
}

static bool is_header_deleted(const ADF_File* adf, uint32_t header_sector) {
    vector_t headers;
    vector_init(&headers);
    adf_collect_header_keys_dt(adf, &headers);
    bool deleted = adf_is_header_key_deleted(adf, &headers, header_sector);
    vector_cleanup(&headers);
    return deleted;
}

static int undelete_path_pattern(ADF_File* adf, char* path_pattern, uint32_t preferred_parent) {
    DirectoryEntries entries;
    DirectoryEntries_init(&entries);
    DirFlags dir_flags = {.show_deleted = true};
    int      result = FN_FAIL;
    size_t   restored_count = 0;

    adf_get_dir(adf, path_pattern, &entries, NULL, NULL, &dir_flags);
    if (entries.size == 0) {
        log_message(LOG_ERROR, "No deleted entries match amiga_path_pattern '%s'.\n", path_pattern);
        goto cleanup;
    }

    for (size_t index = 0; index < entries.size; ++index) {
        DirectoryEntry* entry = &entries.array[index];
        if (!entry->is_deleted || !is_header_deleted(adf, entry->header_key)) {
            continue;
        }
        if (adf_entry_is_link(entry)) {
            log_message(LOG_WARNING, "Skipping deleted link '%s'; link recovery is not supported.\n", entry->path);
            continue;
        }
        if (adf_undelete_file(adf, entry->path, preferred_parent, entry->header_key) != 1) {
            goto cleanup;
        }
        ++restored_count;
    }

    if (restored_count == 0) {
        log_message(LOG_ERROR, "No deleted entries match amiga_path_pattern '%s'.\n", path_pattern);
        goto cleanup;
    }

    printf("Undeleted %zu entries matching %s.\n", restored_count, path_pattern);
    result = 1;

cleanup:
    DirectoryEntries_free(&entries);
    return result;
}

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    char*     adf_file_name = NULL;
    ADF_File* adf = NULL;
    int       dir_header = -1;
    int       header = -1;
    char*     dir_name = NULL;
    bool      has_dir_header = parse_number_argument(params, &params_count, "--dir-header", &dir_header);
    bool      has_header = parse_number_argument(params, &params_count, "--header", &header);
    bool      has_dir_name = parse_string_argument(params, &params_count, "--dir-name", &dir_name);

    errorlevel = validate_param_count_full(params_count, has_header ? 3 : 4, CMD_UNDELETE, CMD_UNDELETE_PARAMS, CMD_UNDELETE_PARAMS_VALUES, CMD_UNDELETE_DESC, CMD_UNDELETE_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (params_count != (has_header ? 3 : 4)) {
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    int  lost_dir_sector = -1;
    bool has_lost_dir_path = !has_header && params_count == 4 && parse_lost_dir_path(params[3], &lost_dir_sector);
    bool has_path_pattern = !has_header && params_count == 4 && has_wildcard(params[3]);
    if (has_dir_name && !has_lost_dir_path) {
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    adf_file_name = params[2];
    adf = image_read(adf_file_name);
    errorlevel = validate_dos_adf(adf, adf_file_name, false);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (!adf->bitmap_block) {
        log_message(LOG_ERROR, "BAM not found.\n");
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }

    if (has_dir_header) {
        errorlevel = validate_sector_adf(adf, dir_header);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    }
    if (has_header) {
        errorlevel = validate_sector_adf(adf, header);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    }
    if (has_lost_dir_path) {
        errorlevel = validate_sector_adf(adf, lost_dir_sector);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
        size_t max_name_length = adf->is_lnfs ? MAX_LFN_NAME_LENGTH : MAX_NAME_LENGTH;
        if (has_dir_name && (!dir_name || !dir_name[0] || strlen(dir_name) > max_name_length)) {
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }

        char default_dir_name[MAX_NAME_LENGTH + 1];
        snprintf(default_dir_name, sizeof(default_dir_name), "lost-dir-%d", lost_dir_sector);
        int result = adf_recreate_wiped_directory(adf, lost_dir_sector,
                                                  has_dir_header ? dir_header : adf->rootblock_sector,
                                                  has_dir_name ? dir_name : default_dir_name);
        if (result == FN_OK) {
            if (adf_write(adf) != FN_OK) errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
            else printf("Recreated directory %s in sector %d.\n", has_dir_name ? dir_name : default_dir_name, lost_dir_sector);
        } else {
            errorlevel = ERRORLEVEL_COMMAND_ERROR;
        }
        goto cleanup;
    }

    int result = has_path_pattern
                     ? undelete_path_pattern(adf, params[3], dir_header)
                     : adf_undelete_file(adf, has_header ? NULL : params[3], dir_header, header);

    if (result == 1) {
        errorlevel = adf_write(adf) == FN_OK ? ERRORLEVEL_OK : ERRORLEVEL_FILE_ACCESS_ERROR;
    } else {
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
    }

cleanup:
    if (dir_name) free(dir_name);
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(undelete, UNDELETE, 2, false, "fs");
