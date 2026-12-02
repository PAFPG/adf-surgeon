#ifndef SHOW_FORMAT_H
#define SHOW_FORMAT_H

#include "command.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/utils-file.h"

/* Called after the handler has consumed its format-specific switches. */
static inline int validate_show_format_args(int* count, char* params[]) {
    if (out) {
        log_message(LOG_ERROR, "--out is not an output option for show %s\n", params[1]);
        return ERRORLEVEL_BAD_PARAMS;
    }
#ifdef __linux__
    for (int i = 2; i < *count; i++) {
        if (params[i][0] == '-') {
            log_message(LOG_ERROR, "unsupported show %s option: %s\n", params[1], params[i]);
            return ERRORLEVEL_BAD_PARAMS;
        }
    }
    if (*count > 2) {
        const char* ext = get_file_extension(params[2]);
        if (ext && (!_stricmp(ext, ".dms") || !_stricmp(ext, ".eadf") || !_stricmp(ext, ".ipf"))) {
            log_message(LOG_ERROR, "only raw .adf disk images are supported: %s\n", params[2]);
            return ERRORLEVEL_BAD_PARAMS;
        }
        if (is_file_or_directory(params[2]) != IS_PATH_FILE) {
            log_message(LOG_ERROR, "expected one regular input file: %s\n", params[2]);
            return ERRORLEVEL_FILE_ACCESS_ERROR;
        }
    }
#else
    remove_dashed_arguments(count, params);
#endif
    return ERRORLEVEL_OK;
}

#endif
