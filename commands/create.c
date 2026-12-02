#include <ctype.h>
#include <stdio.h>
#include <string.h>
#ifndef __linux__
#include <windows.h>
#endif
#include "../utils/import_file.h"

#include "../utils/adf_operations.h"
#include "../utils/common.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/utils.h"
#include "../utils/utils-file.h"
#include "command.h"

#define CMD_CREATE "create"
#define CMD_CREATE_DESC "Create ADF image"
#define CMD_CREATE_PARAMS "<adf> [--blank|--hd] [--from-dir=<directory>] [--from-file=<file>] [--ss[=<content>]] [--fs=ofs|ffs] [--bootable]"
#define CMD_CREATE_PARAMS_VALUES                                                       \
    "  " PARAM_ADF                                                                     \
    "  --blank = create an empty image (the default)\n"                                \
    "  --hd = create HD ADF image (3760 sectors, 1.71MB)\n"                            \
    "  --from-dir = import a local directory tree recursively\n"                       \
    "  --from-file = import one local file into the root directory\n"                  \
    "  --ss = create s/startup-sequence; without a value, use the imported filename\n" \
    "  --fs = filesystem: ofs (default) or ffs\n"                                      \
    "  --bootable = create a minimal bootable bootblock"
#define CMD_CREATE_EXAMPLE                                                                                    \
    "  image create disk.adf - created new empty disk.adf ADF file\n"                                         \
    "  image create disk.adf --from-file=Startup --ss - import Startup and use its name as startup content\n" \
    "  image create disk.adf --ss=\"echo hello<NL>echo world\" - create a startup-sequence with two lines"

static size_t get_startup_newline_token_length(const char* source, size_t source_length, size_t source_index) {
    static const char* angle_tokens[] = {"<NL>", "<CR>", "<ENTER>", "<LF>"};

    for (size_t token_index = 0; token_index < sizeof(angle_tokens) / sizeof(angle_tokens[0]); ++token_index) {
        size_t token_length = strlen(angle_tokens[token_index]);
        if (source_index + token_length <= source_length &&
            strncmp(source + source_index, angle_tokens[token_index], token_length) == 0) {
            return token_length;
        }
    }

    return 0;
}

static char* normalize_startup_sequence(const char* source) {
    size_t source_length = strlen(source);
    char*  normalized = (char*)malloc(source_length + 1);
    size_t source_index = 0;
    size_t normalized_index = 0;

    if (!normalized) return NULL;

    while (source_index < source_length) {
        size_t token_length = get_startup_newline_token_length(source, source_length, source_index);
        if (source[source_index] == '\r') {
            normalized[normalized_index++] = '\n';
            source_index += source_index + 1 < source_length && source[source_index + 1] == '\n' ? 2 : 1;
        } else if (source[source_index] == '\n') {
            normalized[normalized_index++] = '\n';
            source_index++;
        } else if (token_length > 0) {
            normalized[normalized_index++] = '\n';
            source_index += token_length;
        } else {
            normalized[normalized_index++] = source[source_index++];
        }
    }

    normalized[normalized_index] = '\0';
    return normalized;
}

static int write_generated_file(ADF_File* adf, const char* amiga_file_path, const char* content, const LocalFileMetadata* metadata, uint32_t parent) {
#ifdef __linux__
    // fmemopen("rb") exposes exactly the requested bytes, including an empty sequence.
    FILE* file = fmemopen((void*)content, strlen(content), "rb");
    if (!file) return FN_FAIL;
    int result = import_stream_to_adf(adf, file, amiga_file_path, metadata, parent);
    fclose(file);
    return result;
#else
    char  temporary_directory[MAX_PATH_LENGTH];
    char  temporary_file[MAX_PATH_LENGTH];
    DWORD directory_length = GetTempPathA(sizeof(temporary_directory), temporary_directory);
    FILE* file = NULL;
    int   result;

    if (directory_length == 0 || directory_length >= sizeof(temporary_directory) ||
        GetTempFileNameA(temporary_directory, "as", 0, temporary_file) == 0) {
        log_message(LOG_ERROR, "Unable to create temporary startup-sequence file.\n");
        return FN_FAIL;
    }

    file = fopen(temporary_file, "w+b");
    if (!file) {
        log_message(LOG_ERROR, "Unable to open temporary startup-sequence file.\n");
        DeleteFileA(temporary_file);
        return FN_FAIL;
    }
    if (fputs(content, file) == EOF) {
        fclose(file);
        DeleteFileA(temporary_file);
        return FN_FAIL;
    }

    result = import_stream_to_adf(adf, file, amiga_file_path, metadata, parent);
    fclose(file);
    DeleteFileA(temporary_file);
    return result;
#endif
}

static int execute(int params_count, char* params[]) {
    int               errorlevel = EXIT_SUCCESS;
    char*             adf_file_name = NULL;
    ADF_File*         adf = NULL;
    char*             source_file = NULL;
    char*             startup_content = NULL;
    char*             normalized_content = NULL;
    char*             fs_string = NULL;
    LocalFileMetadata startup_metadata;
    AmigaTime         timestamp;
    uint8_t           filesystem = 0x00;
    bool              create_hd = check_param(&params_count, params, "--hd");
    bool              bootable = check_param(&params_count, params, "--bootable");
    bool              startup_requested = check_param(&params_count, params, "--ss");
    bool              has_startup_content = parse_string_argument(params, &params_count, "--ss", &startup_content);
    bool              has_source_file = parse_string_argument(params, &params_count, "--from-file", &source_file);
    bool              has_filesystem = parse_string_argument(params, &params_count, "--fs", &fs_string);

    if (has_filesystem) {
        if (strcmp(fs_string, "ofs") == 0) {
            filesystem = 0x00;
        } else if (strcmp(fs_string, "ffs") == 0) {
            filesystem = 0x01;
        } else {
            log_message(LOG_ERROR, "Unknown filesystem: %s\n", fs_string);
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
    }

#ifdef __linux__
    check_param(&params_count, params, "--blank");
    if (out || params_count != 3 || !is_raw_adf_path(params[2])) {
        print_command_usage(params[0], CMD_CREATE, CMD_CREATE_PARAMS);
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
#else
    remove_dashed_arguments(&params_count, params);
#endif

    errorlevel = validate_param_count_full(params_count, 3, CMD_CREATE, CMD_CREATE_PARAMS, CMD_CREATE_PARAMS_VALUES, CMD_CREATE_DESC, CMD_CREATE_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (has_source_file && (!source_file || source_file[0] == '\0')) {
        log_message(LOG_ERROR, "--from-file requires a local file path.\n");
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    adf_file_name = params[2];
    adf = adf_create(adf_file_name, create_hd);
    errorlevel = validate_adf(adf, adf_file_name);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    adf->filesize = adf->num_sectors * SECTOR_SIZE;

    if (has_source_file || startup_requested || has_startup_content || has_filesystem || bootable) {
        adf->is_hd = create_hd;
        adf->is_ffs = filesystem != 0;
        adf->is_nodos = false;
        adf->rootblock_sector = create_hd ? ROOT_BLOCK_SECTOR_HD : ROOT_BLOCK_SECTOR;
        timestamp = get_current_amiga_time();

        if (adf_format(adf, filesystem, bootable) != FN_OK || adf_set_root_metadata(adf, "Empty", &timestamp) != FN_OK) {
            errorlevel = ERRORLEVEL_COMMAND_ERROR;
            goto cleanup;
        }

        if (has_source_file && import_file_to_adf(adf, source_file, get_last_path_component(source_file), adf->rootblock_sector) != FN_OK) {
            errorlevel = ERRORLEVEL_COMMAND_ERROR;
            goto cleanup;
        }

        if (startup_requested || has_startup_content) {
            if (!startup_content) {
                startup_content = strdup(has_source_file ? get_last_path_component(source_file) : "");
            }
            if (!startup_content) {
                errorlevel = ERRORLEVEL_COMMAND_ERROR;
                goto cleanup;
            }
            normalized_content = normalize_startup_sequence(startup_content);
            if (!normalized_content || adf_mkdir(adf, "s", -1) != FN_OK) {
                errorlevel = ERRORLEVEL_COMMAND_ERROR;
                goto cleanup;
            }

            startup_metadata.modification_time = timestamp;
            startup_metadata.protection.is_deletable = true;
            startup_metadata.protection.is_executable = true;
            startup_metadata.protection.is_writable = true;
            startup_metadata.protection.is_readable = true;
            startup_metadata.protection.is_archived = false;
            startup_metadata.protection.is_pure = false;
            startup_metadata.protection.is_script = true;
            startup_metadata.protection.is_hold = false;
            if (write_generated_file(adf, "s/startup-sequence", normalized_content, &startup_metadata,
                                     adf_find_file_or_dir_header_block(adf, "s")) != FN_OK) {
                errorlevel = ERRORLEVEL_COMMAND_ERROR;
                goto cleanup;
            }
        }
    }

    if (!test_run && adf_write_extracted_image(adf) != FN_OK) {
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }

#ifndef __linux__
    if (errorlevel == FN_OK && show_messages) {
        printf("Disk created successfully.\n");
    }
#endif

cleanup:
    if (adf) adf_free(adf);
    if (source_file) free(source_file);
    if (startup_content) free(startup_content);
    if (normalized_content) free(normalized_content);
    if (fs_string) free(fs_string);

    return errorlevel;
}

static bool create_group_match(int params_count, char* params[]) {
    for (int i = 3; i < params_count; ++i) {
        if (strcmp(params[i], "--from-dir") == 0 || strncmp(params[i], "--from-dir=", 11) == 0) {
            return false;
        }
    }
    return true;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION_MATCH(create, CREATE, 2, false, "image", "create", create_group_match);