// command.h
#ifndef COMMAND_H
#define COMMAND_H

#include <stdio.h>

#include "../utils/adf_operations.h"
#include "../utils/constants.h"
#include "../utils/search_token.h"
#include "../entities/vector.h"

#define ERRORLEVEL_OK 0
#define ERRORLEVEL_BAD_PARAMS 9000
#define ERRORLEVEL_FILE_ACCESS_ERROR 9001
#define ERRORLEVEL_NO_DOS 9002
#define ERRORLEVEL_BAD_COMMAND 9003
#define ERRORLEVEL_NO_PARAMS 9004
#define ERRORLEVEL_PARAM_ERROR 9005
#define ERRORLEVEL_COMMAND_ERROR 9006
#define ERRORLEVEL_EXTRACT_ERROR 9007
#define ERRORLEVEL_READ_ERROR 9008

static inline int exit_code_from_count(size_t count) {
#ifndef _WIN32
    if (count > 255) return 255;
#endif
    return (int)count;
}

typedef enum
{
    /* Host-filesystem expansion is performed centrally by main.c. */
    COMMAND_PATH_EXPANSION_NONE,
    COMMAND_PATH_EXPANSION_IMAGES,
    COMMAND_PATH_EXPANSION_FILES_AND_IMAGES
} CommandPathExpansion;

typedef bool (*CommandGroupMatch)(int params_count, char* params[]);
typedef int (*CommandGroupNormalize)(int* params_count, char* params[]);

typedef struct
{
    const char*           name;
    const char*           group;
    const char*           group_operation;
    CommandGroupMatch     group_match;
    CommandGroupNormalize group_normalize;
    int (*execute)(int params_count, char* params[]);
    int (*get_adf_param_index)();
    void* (*validate_params)(int params_count, char* params[], int* errorlevel);
    const char*                params;
    const char*                params_values;
    const char*                desc;
    const char*                example;
    const CommandPathExpansion path_expansion;
    const char*                local_extensions;
    const int                  max_local_trailing_args;
} Command;

void print_usage_text_with_switches(FILE* output, const char* text);
void print_command_usage(const char* program, const char* command, const char* params);

#define DEFINE_COMMAND_WITH_GROUP_OPERATION_MATCH_NORMALIZE(id, ID, group_name, operation_name, group_match_fn, group_normalize_fn) \
    Command command_##id = {                                                                                                        \
      .name = CMD_##ID,                                                                                                             \
      .group = (group_name),                                                                                                        \
      .group_operation = (operation_name),                                                                                          \
      .group_match = (group_match_fn),                                                                                              \
      .group_normalize = (group_normalize_fn),                                                                                      \
      .execute = execute,                                                                                                           \
      .get_adf_param_index = NULL,                                                                                                  \
      .validate_params = NULL,                                                                                                      \
      .params = CMD_##ID##_PARAMS,                                                                                                  \
      .params_values = CMD_##ID##_PARAMS_VALUES,                                                                                    \
      .desc = CMD_##ID##_DESC,                                                                                                      \
      .example = CMD_##ID##_EXAMPLE,                                                                                                \
      .path_expansion = COMMAND_PATH_EXPANSION_NONE,                                                                                \
      .local_extensions = NULL,                                                                                                     \
      .max_local_trailing_args = 0}

#define DEFINE_COMMAND_WITH_GROUP_OPERATION_MATCH(id, ID, group_name, operation_name, group_match_fn) \
    DEFINE_COMMAND_WITH_GROUP_OPERATION_MATCH_NORMALIZE(id, ID, group_name, operation_name, group_match_fn, NULL)

#define DEFINE_COMMAND_WITH_GROUP_OPERATION(id, ID, group_name, operation_name) \
    DEFINE_COMMAND_WITH_GROUP_OPERATION_MATCH(id, ID, group_name, operation_name, NULL)

#define DEFINE_COMMAND_WITH_GROUP(id, ID, group_name) \
    DEFINE_COMMAND_WITH_GROUP_OPERATION(id, ID, group_name, NULL)

#define DEFINE_COMMAND(id, ID) DEFINE_COMMAND_WITH_GROUP(id, ID, NULL)
#define DEFINE_COMMAND_GROUP(id, ID, group_name) DEFINE_COMMAND_WITH_GROUP(id, ID, group_name)
#define DEFINE_COMMAND_GROUP_OPERATION(id, ID, group_name, operation_name) \
    DEFINE_COMMAND_WITH_GROUP_OPERATION(id, ID, group_name, operation_name)
#define DEFINE_COMMAND_GROUP_OPERATION_MATCH(id, ID, group_name, operation_name, group_match_fn) \
    DEFINE_COMMAND_WITH_GROUP_OPERATION_MATCH(id, ID, group_name, operation_name, group_match_fn)
#define DEFINE_COMMAND_GROUP_OPERATION_MATCH_NORMALIZE(id, ID, group_name, operation_name, group_match_fn, group_normalize_fn) \
    DEFINE_COMMAND_WITH_GROUP_OPERATION_MATCH_NORMALIZE(id, ID, group_name, operation_name, group_match_fn, group_normalize_fn)

#define DEFINE_COMMAND_ADF_WITH_GROUP_OPERATION_MATCH_NORMALIZE(id, ID, adf_idx, wildcard, group_name, operation_name, group_match_fn, group_normalize_fn) \
    static int command_##id##_get_adf_param_index(void) {                                                                                                  \
        return (adf_idx);                                                                                                                                  \
    }                                                                                                                                                      \
    Command command_##id = {                                                                                                                               \
      .name = CMD_##ID,                                                                                                                                    \
      .group = (group_name),                                                                                                                               \
      .group_operation = (operation_name),                                                                                                                 \
      .group_match = (group_match_fn),                                                                                                                     \
      .group_normalize = (group_normalize_fn),                                                                                                             \
      .execute = execute,                                                                                                                                  \
      .get_adf_param_index = command_##id##_get_adf_param_index,                                                                                           \
      .validate_params = NULL,                                                                                                                             \
      .params = CMD_##ID##_PARAMS,                                                                                                                         \
      .params_values = CMD_##ID##_PARAMS_VALUES,                                                                                                           \
      .desc = CMD_##ID##_DESC,                                                                                                                             \
      .example = CMD_##ID##_EXAMPLE,                                                                                                                       \
      .path_expansion = (wildcard) ? COMMAND_PATH_EXPANSION_IMAGES : COMMAND_PATH_EXPANSION_NONE,                                                          \
      .local_extensions = NULL,                                                                                                                            \
      .max_local_trailing_args = 0}

#define DEFINE_COMMAND_ADF_WITH_GROUP_OPERATION_MATCH(id, ID, adf_idx, wildcard, group_name, operation_name, group_match_fn) \
    DEFINE_COMMAND_ADF_WITH_GROUP_OPERATION_MATCH_NORMALIZE(id, ID, adf_idx, wildcard, group_name, operation_name, group_match_fn, NULL)

#define DEFINE_COMMAND_ADF_WITH_GROUP_OPERATION(id, ID, adf_idx, wildcard, group_name, operation_name) \
    DEFINE_COMMAND_ADF_WITH_GROUP_OPERATION_MATCH(id, ID, adf_idx, wildcard, group_name, operation_name, NULL)

#define DEFINE_COMMAND_ADF_WITH_GROUP(id, ID, adf_idx, wildcard, group_name) \
    DEFINE_COMMAND_ADF_WITH_GROUP_OPERATION(id, ID, adf_idx, wildcard, group_name, NULL)

#define DEFINE_COMMAND_NOADF(id, ID) DEFINE_COMMAND_WITH_GROUP(id, ID, NULL)
#define DEFINE_COMMAND_NOADF_GROUP(id, ID, group_name) DEFINE_COMMAND_WITH_GROUP(id, ID, group_name)
#define DEFINE_COMMAND_NOADF_GROUP_OPERATION_MATCH_NORMALIZE(id, ID, group_name, operation_name, group_match_fn, group_normalize_fn) \
    DEFINE_COMMAND_WITH_GROUP_OPERATION_MATCH_NORMALIZE(id, ID, group_name, operation_name, group_match_fn, group_normalize_fn)

#define DEFINE_COMMAND_ADF(id, ID, adf_idx, wildcard) \
    DEFINE_COMMAND_ADF_WITH_GROUP(id, ID, adf_idx, wildcard, NULL)
#define DEFINE_COMMAND_ADF_GROUP(id, ID, adf_idx, wildcard, group_name) \
    DEFINE_COMMAND_ADF_WITH_GROUP(id, ID, adf_idx, wildcard, group_name)
#define DEFINE_COMMAND_ADF_GROUP_OPERATION(id, ID, adf_idx, wildcard, group_name, operation_name) \
    DEFINE_COMMAND_ADF_WITH_GROUP_OPERATION(id, ID, adf_idx, wildcard, group_name, operation_name)
#define DEFINE_COMMAND_ADF_GROUP_OPERATION_MATCH(id, ID, adf_idx, wildcard, group_name, operation_name, group_match_fn) \
    DEFINE_COMMAND_ADF_WITH_GROUP_OPERATION_MATCH(id, ID, adf_idx, wildcard, group_name, operation_name, group_match_fn)
#define DEFINE_COMMAND_ADF_GROUP_OPERATION_MATCH_NORMALIZE(id, ID, adf_idx, wildcard, group_name, operation_name, group_match_fn, group_normalize_fn) \
    DEFINE_COMMAND_ADF_WITH_GROUP_OPERATION_MATCH_NORMALIZE(id, ID, adf_idx, wildcard, group_name, operation_name, group_match_fn, group_normalize_fn)

#define DEFINE_COMMAND_FILE_OR_ADF_WITH_GROUP(id, ID, path_idx, extensions, group_name) \
    static int command_##id##_get_adf_param_index(void) {                               \
        return (path_idx);                                                              \
    }                                                                                   \
    Command command_##id = {                                                            \
      .name = CMD_##ID,                                                                 \
      .group = (group_name),                                                            \
      .group_operation = NULL,                                                          \
      .execute = execute,                                                               \
      .get_adf_param_index = command_##id##_get_adf_param_index,                        \
      .validate_params = NULL,                                                          \
      .params = CMD_##ID##_PARAMS,                                                      \
      .params_values = CMD_##ID##_PARAMS_VALUES,                                        \
      .desc = CMD_##ID##_DESC,                                                          \
      .example = CMD_##ID##_EXAMPLE,                                                    \
      .path_expansion = COMMAND_PATH_EXPANSION_FILES_AND_IMAGES,                        \
      .local_extensions = (extensions),                                                 \
      .max_local_trailing_args = 0}

#define DEFINE_COMMAND_FILE_OR_ADF(id, ID, path_idx, extensions) \
    DEFINE_COMMAND_FILE_OR_ADF_WITH_GROUP(id, ID, path_idx, extensions, NULL)
#define DEFINE_COMMAND_FILE_OR_ADF_GROUP(id, ID, path_idx, extensions, group_name) \
    DEFINE_COMMAND_FILE_OR_ADF_WITH_GROUP(id, ID, path_idx, extensions, group_name)

#define DEFINE_COMMAND_FILE_OR_ADF_WITH_LOCAL_ARGS_WITH_GROUP(id, ID, path_idx, extensions, trailing_args, group_name) \
    static int command_##id##_get_adf_param_index(void) {                                                              \
        return (path_idx);                                                                                             \
    }                                                                                                                  \
    Command command_##id = {                                                                                           \
      .name = CMD_##ID,                                                                                                \
      .group = (group_name),                                                                                           \
      .group_operation = NULL,                                                                                         \
      .execute = execute,                                                                                              \
      .get_adf_param_index = command_##id##_get_adf_param_index,                                                       \
      .validate_params = NULL,                                                                                         \
      .params = CMD_##ID##_PARAMS,                                                                                     \
      .params_values = CMD_##ID##_PARAMS_VALUES,                                                                       \
      .desc = CMD_##ID##_DESC,                                                                                         \
      .example = CMD_##ID##_EXAMPLE,                                                                                   \
      .path_expansion = COMMAND_PATH_EXPANSION_FILES_AND_IMAGES,                                                       \
      .local_extensions = (extensions),                                                                                \
      .max_local_trailing_args = (trailing_args)}

#define DEFINE_COMMAND_FILE_OR_ADF_WITH_LOCAL_ARGS(id, ID, path_idx, extensions, trailing_args) \
    DEFINE_COMMAND_FILE_OR_ADF_WITH_LOCAL_ARGS_WITH_GROUP(id, ID, path_idx, extensions, trailing_args, NULL)
#define DEFINE_COMMAND_FILE_OR_ADF_WITH_LOCAL_ARGS_GROUP(id, ID, path_idx, extensions, trailing_args, group_name) \
    DEFINE_COMMAND_FILE_OR_ADF_WITH_LOCAL_ARGS_WITH_GROUP(id, ID, path_idx, extensions, trailing_args, group_name)

typedef struct
{
    bool mode_file_name;
    bool mode_file_size;
    bool mode_disk_name;
    bool mode_file_content;
    bool mode_file_crc32;
    bool mode_sector_data;

    char*    file_name_pattern;
    bool     file_name_regex;
    char*    disk_name_pattern;
    bool     disk_name_regex;
    bool     file_content_regex;
    char*    file_crc32_pattern;
    uint32_t file_crc32;
    size_t   file_size_min;
    size_t   file_size_max;
    bool     file_content_range_set;
    size_t   file_content_range_start;
    size_t   file_content_range_end;
    uint8_t* search_query;
    size_t   search_query_size;
    bool     case_insensitive;
    bool     first_match;    // Stop after first match
    bool     collect_adfs;   // Collect matching ADF containers
    bool     collect_files;  // Collect all matching files
    char*    collect_adfs_dir;
    char*    collect_files_dir;
} FileSearchArguments;

typedef struct
{
    size_t processable_files_found;
    size_t adf_files_found;
    size_t adf_files_processed;
    size_t adf_files_processed_size;
    size_t adf_files_skipped;

    size_t other_files_found;
    size_t other_files_processed;
    size_t other_files_skipped;

    size_t matches_found;
    size_t collected_files;
    size_t collected_adfs;
    bool   collection_requested;
    size_t result;
    double time_taken;  // in milliseconds
    // ExtensionCount* extensions_count;  // Count of file extensions found
} CommandStats;

typedef enum
{
    EXTRACTION_SKIP,
    EXTRACTION_METADATA_ONLY,
    EXTRACTION_FILE_CONTENT,
    EXTRACTION_FILE_CONTENT_NO_RECURSE
} ArchiveFileExtractionMode;

extern int  validate_param_count(int params_count, int expected_params_count, const char* command, const char* params, char* program);
extern void command_set_usage_name(const char* command_name);
extern void print_command_usage_full(const char* program, const char* command, const char* params,
                                     const char* params_values, const char* desc,
                                     const char* example);
extern int  validate_param_count_full(int params_count, int expected_params_count, const char* command, const char* params, const char* params_values, const char* desc, const char* example, char* program);

/* Common command prologue: validate that params_count >= min_params (printing
 * the command's own usage/help pulled from *cmd on failure), then image_read the
 * ADF at params[adf_param_index] and validate it. On success *out_adf holds the
 * opened ADF and ERRORLEVEL_OK is returned; on failure returns the errorlevel and
 * *out_adf is NULL. The caller still owns *out_adf and frees it with adf_free(). */
extern int open_adf_arg(int params_count, char* params[], int min_params, const Command* cmd, int adf_param_index, ADF_File** out_adf);

/* Parse a sectors string (e.g. "5,10-20") into an already-initialised vector and
 * validate it. If adf != NULL the sectors are range-checked against the ADF.
 * Returns the errorlevel. */
extern int parse_and_validate_sectors(const char* arg, vector_t* sectors, ADF_File* adf);
extern int validate_adf(ADF_File* adf, char* adf_file_name);
extern int validate_dos_adf(ADF_File* adf, char* adf_file_name, bool internal_only);
extern int validate_sectors_adf(ADF_File* adf, vector_t* sectors);
extern int validate_file(FILE* file, char* file_name);
extern int validate_sector_adf(ADF_File* adf, int sector);
extern int validate_dos(ADF_File* adf);
extern int validate_string(char* str, char* string_name);
extern int validate_param_with_set(const char* param, const char* valid_set);
typedef size_t (*ProcessFileCallback)(char* filePath, char* fileName, size_t fileSize, int depth);
typedef ArchiveFileExtractionMode (*ArchiveFileExtractionModeCallback)(char* filePath, char* fileName, size_t fileSize);

extern size_t search_files_and_dirs(
    const char*                       startPath,
    bool                              recursive,
    ProcessFileCallback               process_file_cb,
    ArchiveFileExtractionModeCallback get_extraction_mode,
    CommandStats*                     stats);
extern void display_stats(CommandStats* stats);
// Define a callback type for processing files
extern void   display_progress_line(const char* filePath, const char* fileName, CommandStats* command_stats);
extern size_t get_files_count(const char* startPath, string_vector_t* allowed_extensions);

#endif  // COMMAND_H
