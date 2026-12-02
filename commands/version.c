#include <stdio.h>
#include <string.h>

#include "../utils/adf_file_matching.h"
#include "../utils/adf_operations.h"
#include "../utils/color.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/print.h"
#include "../utils/utils-file.h"
#include "../utils/version_parse.h"
#include "show_format.h"

#define CMD_VERSION "version"
#define CMD_VERSION_PARAMS "<file|adf> [amiga_file_pattern]"
#ifdef __linux__
#define CMD_VERSION_PARAMS_VALUES "  file = local Amiga file\n  adf = raw .adf image\n  " PARAM_AMIGA_FILE_PATTERN
#define CMD_VERSION_EXAMPLE "  show version test.library\n  show version disk.adf 'libs/*.library'\n"
#else
#define CMD_VERSION_PARAMS_VALUES                             \
    "  file = local file, directory, or wildcard to scan\n"   \
    "  adf = ADF/EADF/DMS/IPF file, directory, or wildcard\n" \
    "  " PARAM_AMIGA_FILE_PATTERN
#define CMD_VERSION_EXAMPLE                                             \
    "  show version libs/*.library = scan matching local Amiga files\n" \
    "  show version disks/*.dms libs/*.library = scan files in disk images\n"

#endif
#define CMD_VERSION_DESC "Display Amiga version strings from a file or an ADF image"

static int scan_version_file(const ADF_File* adf, const DirectoryEntry* entry,
                             const mem_buffer_t* file_data, size_t match_index,
                             size_t match_count, void* context) {
    (void)adf;
    (void)match_index;
    (void)context;

    if (match_count > 1 && show_messages) {
        print_header(entry->path, C_HEADER, NULL, HDR_STYLE_WAVY);
    }
    scan_buffer(file_data);
    return FN_OK;
}

static int scan_adf_file_pattern(const ADF_File* adf, const char* file_pattern) {
    size_t matched_files = 0;
    int    result = adf_for_each_matching_file(adf, file_pattern, scan_version_file,
                                               NULL, &matched_files);

    if (result != FN_OK) {
        log_message(LOG_ERROR, "unable to read a matching ADF file for pattern '%s'\n",
                    file_pattern);
        return ERRORLEVEL_READ_ERROR;
    }
    if (matched_files == 0) {
        log_message(LOG_ERROR, "no files match amiga_file_pattern '%s' in ADF\n", file_pattern);
        return ERRORLEVEL_READ_ERROR;
    }

    return ERRORLEVEL_OK;
}

static int execute(int params_count, char* params[]) {
    int         errorlevel = ERRORLEVEL_OK;
    ADF_File*   adf = NULL;
    const char* source_path;

    errorlevel = validate_show_format_args(&params_count, params);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    errorlevel = validate_param_count_full(params_count, 3, CMD_VERSION, CMD_VERSION_PARAMS,
                                           CMD_VERSION_PARAMS_VALUES, CMD_VERSION_DESC,
                                           CMD_VERSION_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (params_count > 4) {
        print_command_usage(params[0], CMD_VERSION, CMD_VERSION_PARAMS " [switches]");
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    source_path = params[2];
    if (is_file_extension_handled_by_image_read(get_file_extension(source_path))) {
        if (params_count != 4) {
            print_command_usage(params[0], CMD_VERSION, "<adf> <amiga_file_pattern> [switches]");
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }

        adf = image_read(source_path);
        errorlevel = validate_adf(adf, (char*)source_path);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
        errorlevel = scan_adf_file_pattern(adf, params[3]);
    } else {
        mem_buffer_t file_data = mem_buffer_init();

        if (params_count != 3) {
            print_command_usage(params[0], CMD_VERSION, "<file> [switches]");
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        file_data = file_read_binary(source_path);
        if (!file_data.data || file_data.size == 0) {
            log_message(LOG_ERROR, "unable to read file %s\n", source_path);
            errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        } else {
            scan_buffer(&file_data);
        }
        mem_buffer_free(&file_data);
    }

cleanup:
    if (adf) adf_free(adf);
    return errorlevel;
}

DEFINE_COMMAND_FILE_OR_ADF_GROUP(version, VERSION, 2, "*", "show");
