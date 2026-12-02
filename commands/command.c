#include "command.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "../utils/adf_operations.h"
#include "../utils/common.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#if defined(_WIN32) || defined(__linux__)
#include "../utils/dir_traversal.h"
#endif
#ifdef _WIN32
#include "../archives/7z.h"
#endif
#include "../utils/color.h"
#include "../utils/utils.h"
#include "../utils/utils-file.h"
#include "../utils/search_token.h"

static char command_usage_name[128];

void command_set_usage_name(const char* command_name) {
    if (command_name == NULL) {
        command_usage_name[0] = '\0';
        return;
    }

    snprintf(command_usage_name, sizeof(command_usage_name), "%s", command_name);
}

static const char* get_command_usage_name(const char* command_name) {
    return command_usage_name[0] != '\0' ? command_usage_name : command_name;
}

static void print_usage_command_name(FILE* output, const char* command_name);
static void print_usage_text_n(FILE* output, const char* text, size_t length);

static size_t find_usage_value_end(const char* text, size_t index, size_t length, bool switch_value) {
    size_t end = index;
    size_t brackets = 0;
    char quote = '\0';
    while (end < length) {
        char value = text[end];
        if (quote != '\0') {
            if (value == '\\' && end + 1 < length && text[end + 1] == quote) {
                end += 2;
                continue;
            }
            if (value == quote) quote = '\0';
        } else if (value == '"' || value == '\'') {
            quote = value;
        } else if (value == '\r' || value == '\n' ||
                   ((value == ' ' || value == '\t') && brackets == 0)) {
            break;
        } else if (switch_value) {
            if (value == '[') {
                ++brackets;
            } else if (value == ']') {
                if (brackets == 0) break;
                --brackets;
            } else if (brackets == 0 && end + 1 < length &&
                       ((value == '|' && text[end + 1] == '-') ||
                        (value == ',' && (text[end + 1] == ' ' || text[end + 1] == '\t' ||
                                          text[end + 1] == '-')))) {
                break;
            }
        }
        ++end;
    }
    return end;
}

static void print_usage_values_n(FILE* output, const char* text, size_t length) {
    size_t index = 0;
    while (index < length) {
        if (text[index] == ' ' || text[index] == '\t' || text[index] == '\r') {
            fputc(text[index++], output);
            continue;
        }
        if ((text[index] == '=' || text[index] == '-') &&
            (index + 1 == length || text[index + 1] == ' ' || text[index + 1] == '\t')) {
            print_usage_text_n(output, text + index, length - index);
            break;
        }

        size_t end = find_usage_value_end(text, index, length, false);

        bool is_switch = text[index] == '-' && index + 1 < end &&
                         (text[index + 1] < '0' || text[index + 1] > '9');
        if (is_switch) {
            print_usage_text_n(output, text + index, end - index);
        } else if (index < end) {
            fprintf(output, "%s", C_ENTRY2);
            fwrite(text + index, 1, end - index, output);
            fprintf(output, "%s", C_RST);
        }
        index = end;
    }
}

static void print_command_examples(const char* example, const char* command_name, const char* usage_name) {
    const char* operation_name = strrchr(command_name, ' ');
    if (operation_name != NULL) {
        ++operation_name;
    } else {
        operation_name = command_name;
    }

    size_t      operation_length = strlen(operation_name);
    size_t      command_length = strlen(command_name);
    size_t      usage_length = strlen(usage_name);
    const char* line = example;
    while (line != NULL && *line != '\0') {
        const char* line_end = strchr(line, '\n');
        size_t      line_length = line_end != NULL ? (size_t)(line_end - line) : strlen(line);
        size_t      prefix_length = 0;
        if (line_length >= 2 && line[0] == ' ' && line[1] == ' ') {
            if (line_length >= usage_length + 2 &&
                strncmp(line + 2, usage_name, usage_length) == 0 &&
                (line_length == usage_length + 2 || line[usage_length + 2] == ' ')) {
                prefix_length = usage_length + 2;
            } else if (line_length >= command_length + 2 &&
                strncmp(line + 2, command_name, command_length) == 0 &&
                (line_length == command_length + 2 || line[command_length + 2] == ' ')) {
                prefix_length = command_length + 2;
            } else if (line_length >= operation_length + 2 &&
                       strncmp(line + 2, operation_name, operation_length) == 0 &&
                       (line_length == operation_length + 2 || line[operation_length + 2] == ' ')) {
                prefix_length = operation_length + 2;
            }
        }

        if (prefix_length != 0) {
            fprintf(stderr, "  ");
            print_usage_command_name(stderr, usage_name);
            print_usage_values_n(stderr, line + prefix_length, line_length - prefix_length);
        } else {
            print_usage_text_n(stderr, line, line_length);
        }

        if (line_end == NULL) {
            break;
        }
        fputc('\n', stderr);
        line = line_end + 1;
    }
}

static void print_usage_command_name(FILE* output, const char* command_name) {
    fprintf(output, "%s%s%s", C_ENTRY1, command_name, C_RST);
}

static bool is_usage_switch_delimiter(char value) {
    return value == ' ' || value == '\t' || value == '\r' || value == '\n' ||
           value == ',' || value == '|' || value == ']' || value == '=';
}

static bool is_usage_switch_start(const char* text, size_t index, size_t length) {
    if (index + 1 >= length || text[index] != '-') return false;
    if (index > 0) {
        char previous = text[index - 1];
        if (previous != ' ' && previous != '\t' && previous != '[' &&
            previous != '|' && previous != ',') {
            return false;
        }
    }
    return text[index + 1] == '-' || text[index + 1] != ' ';
}

static void print_usage_text_n(FILE* output, const char* text, size_t length) {
    size_t index = 0;

    while (index < length) {
        if (text[index] == '<' || (text[index] == '[' && index + 1 < length && text[index + 1] != '-')) {
            char closing = text[index] == '<' ? '>' : ']';
            size_t end = index + 1;
            while (end < length && text[end] != closing && text[end] != '\r' && text[end] != '\n') ++end;
            if (end < length && text[end] == closing) {
                fprintf(output, "%s", C_ENTRY2);
                fwrite(text + index, 1, end - index + 1, output);
                fprintf(output, "%s", C_RST);
                index = end + 1;
                continue;
            }
        }
        if (is_usage_switch_start(text, index, length)) {
            size_t end = index + 1;
            while (end < length && !is_usage_switch_delimiter(text[end])) ++end;
            fprintf(output, "%s", C_SEC);
            fwrite(text + index, 1, end - index, output);
            fprintf(output, "%s", C_RST);
            index = end;
            if (index < length && text[index] == '=') {
                fputc(text[index++], output);
                end = find_usage_value_end(text, index, length, true);
                if (end > index) {
                    fprintf(output, "%s", C_SEC);
                    fwrite(text + index, 1, end - index, output);
                    fprintf(output, "%s", C_RST);
                    index = end;
                }
            }
        } else {
            fputc(text[index], output);
            ++index;
        }
    }
}

void print_usage_text_with_switches(FILE* output, const char* text) {
    if (text != NULL) {
        print_usage_text_n(output, text, strlen(text));
    }
}

void print_command_usage(const char* program, const char* command, const char* params) {
    fprintf(stderr, "Usage: %s ", program);
    print_usage_command_name(stderr, get_command_usage_name(command));
    fprintf(stderr, " ");
    print_usage_text_with_switches(stderr, params);
    fprintf(stderr, "\n");
}

// params_count includes command name
int validate_param_count(int params_count, int expected_params_count, const char* command, const char* params, char* program) {
    if (params_count < expected_params_count) {
        print_command_usage(program, command, params);
        return ERRORLEVEL_BAD_PARAMS;
    }
    return ERRORLEVEL_OK;
}

void print_command_usage_full(const char* program, const char* command, const char* params,
                              const char* params_values, const char* desc, const char* example) {
    const char* usage_name = get_command_usage_name(command);
    fprintf(stderr, "Usage:\n  %s ", program);
    print_usage_command_name(stderr, usage_name);
    fprintf(stderr, " ");
    print_usage_text_with_switches(stderr, params);
    fprintf(stderr, "\n\n");
    fprintf(stderr, "Description:\n  %s\n\n", desc);
    fprintf(stderr, "Params:\n");
    const char* line = params_values;
    while (line != NULL && *line != '\0') {
        const char* line_end = strchr(line, '\n');
        size_t length = line_end != NULL ? (size_t)(line_end - line) : strlen(line);
        size_t name_end = 0;
        while (name_end < length && (line[name_end] == ' ' || line[name_end] == '\t')) ++name_end;
        while (name_end < length && line[name_end] != ' ' && line[name_end] != '\t' &&
               line[name_end] != '\r') ++name_end;
        print_usage_values_n(stderr, line, name_end);
        print_usage_text_n(stderr, line + name_end, length - name_end);
        if (line_end == NULL) break;
        fputc('\n', stderr);
        line = line_end + 1;
    }
    fprintf(stderr, "\n");
    fprintf(stderr, "Examples:\n");
    print_command_examples(example, command, usage_name);
    fprintf(stderr, "\n");
}

int validate_param_count_full(int params_count, int expected_params_count, const char* command, const char* params,
                              const char* params_values, const char* desc, const char* example, char* program) {
    if (params_count < expected_params_count) {
        print_command_usage_full(program, command, params, params_values, desc, example);

        return ERRORLEVEL_BAD_PARAMS;
    }
    return ERRORLEVEL_OK;
}

int open_adf_arg(int params_count, char* params[], int min_params, const Command* cmd, int adf_param_index, ADF_File** out_adf) {
    *out_adf = NULL;

    int errorlevel = validate_param_count_full(params_count, min_params, cmd->name, cmd->params, cmd->params_values, cmd->desc, cmd->example, params[0]);
    if (errorlevel != ERRORLEVEL_OK) {
        return errorlevel;
    }

    char*     adf_file_name = params[adf_param_index];
    ADF_File* adf = image_read(adf_file_name);
    errorlevel = validate_adf(adf, adf_file_name);
    if (errorlevel != ERRORLEVEL_OK) {
        if (adf) adf_free(adf);
        return errorlevel;
    }

    *out_adf = adf;
    return ERRORLEVEL_OK;
}

int parse_and_validate_sectors(const char* arg, vector_t* sectors, ADF_File* adf) {
    vector_t parsed;
    vector_init(&parsed);
    parse_sectors_string_dt(arg, &parsed);

    for (size_t i = 0; i < parsed.size; i++) {
        if (vector_push(sectors, parsed.data[i]) != 0) {
            vector_cleanup(&parsed);
            return ERRORLEVEL_COMMAND_ERROR;
        }
    }
    vector_cleanup(&parsed);

    if (sectors->size == 0) {
        log_message(LOG_ERROR, "Sectors param is not correct or in wrong format!\n");
        return ERRORLEVEL_BAD_PARAMS;
    }

    if (adf) {
        for (size_t i = 0; i < sectors->size; i++) {
            if (!adf_is_sector_num_valid(adf, sectors->data[i], 0)) {
                return ERRORLEVEL_PARAM_ERROR;
            }
        }
    }

    return ERRORLEVEL_OK;
}

int validate_adf(ADF_File* adf, char* adf_file_name) {
    if (!adf) {
        log_message(LOG_ERROR, "Failed to read ADF file: %s\n", adf_file_name);
        return ERRORLEVEL_FILE_ACCESS_ERROR;
    }

    return ERRORLEVEL_OK;
}

int validate_dos_adf(ADF_File* adf, char* adf_file_name, bool internal_only) {
    if (!adf) {
        if (show_messages && !internal_only) {
            log_message(LOG_ERROR, "Failed to read ADF file: %s\n", adf_file_name);
        }
        return ERRORLEVEL_FILE_ACCESS_ERROR;
    }
    if (adf->is_nodos || adf->rootblock_sector == -1) {
        if (show_messages && !internal_only) {
            log_message(LOG_ERROR, "Command expected DOS disk: %s\n", adf_file_name);
        }
        return ERRORLEVEL_NO_DOS;
    }

    return ERRORLEVEL_OK;
}

int validate_dos(ADF_File* adf) {
    if (adf->is_nodos) {
        log_message(LOG_ERROR, "Command needs DOS disk\n");
        return ERRORLEVEL_NO_DOS;
    }

    return ERRORLEVEL_OK;
}

int validate_file(FILE* file, char* file_name) {
    if (!file) {
        log_message(LOG_ERROR, "Failed to read data file: %s\n", file_name);
        return ERRORLEVEL_FILE_ACCESS_ERROR;
    }

    return ERRORLEVEL_OK;
}

int validate_string(char* str, char* string_name) {
    if (!str || strlen(str) == 0) {
        log_message(LOG_ERROR, "Param %s is empty/not correct\n", string_name);
        return ERRORLEVEL_PARAM_ERROR;
    }

    return ERRORLEVEL_OK;
}

int validate_sector_adf(ADF_File* adf, int sector) {
    if (sector >= 0 && adf && adf_is_sector_num_valid(adf, (uint32_t)sector, 0)) {
        return ERRORLEVEL_OK;
    }
    log_message(LOG_ERROR, "Invalid sector number: %d.\n", sector);
    return sector < 0 ? ERRORLEVEL_BAD_PARAMS : ERRORLEVEL_PARAM_ERROR;
}

int validate_sectors_adf(ADF_File* adf, vector_t* sectors) {
    if (sectors->size == 0) {
        log_message(LOG_ERROR, "Sectors param is not correct or in wrong format!\n");
        return ERRORLEVEL_BAD_PARAMS;
    }

    for (size_t i = 0; i < sectors->size; i++) {
        if (!adf_is_sector_num_valid(adf, sectors->data[i], 0)) {
            log_message(LOG_ERROR, "Invalid sector number: %u.\n", sectors->data[i]);
            return ERRORLEVEL_PARAM_ERROR;
        }
    }

    return ERRORLEVEL_OK;
}

int validate_param_with_set(const char* param, const char* valid_set) {
    if (!param || !valid_set) return ERRORLEVEL_BAD_PARAMS;

    // Check if the param is in the valid set
    char* valid_set_dup = strdup(valid_set);
    if (!valid_set_dup) return ERRORLEVEL_COMMAND_ERROR;
    char* token = strtok(valid_set_dup, "|");
    while (token) {
        if (strcmp(param, token) == 0) {
            free(valid_set_dup);
            return ERRORLEVEL_OK;
        }
        token = strtok(NULL, "|");
    }
    free(valid_set_dup);
    log_message(LOG_ERROR, "Invalid subcommand '%s'. Expected one of: %s.\n", param, valid_set);
    return ERRORLEVEL_BAD_PARAMS;
}

void display_progress_line(const char* filePath, const char* fileName, CommandStats* command_stats) {
    static time_t last_update_time = 0;
    time_t        current_time = time(NULL);
    if (last_update_time == 0) {
        last_update_time = current_time;
        if (command_stats->processable_files_found > 1) {
            fprintf(stderr, "%sSearching...%s\n", C_LBL_C, C_RST);
        }
        return;
    }

    if (current_time - last_update_time >= 3) {  // Update every 3 seconds
        last_update_time = current_time;

        if (command_stats->adf_files_found != -1) {
            fprintf(stderr, "%sSearching...%s ADFs processed: (%d of %d, skipped: %d), current file: %s\\%s%s\n", C_LBL_C, C_UN, command_stats->adf_files_processed, command_stats->adf_files_found, command_stats->adf_files_skipped, filePath, fileName, C_RST);
        }
        fflush(stdout);
    }
}

#if defined(_WIN32) || defined(__linux__)
int ProcessAnyArchiveFile(char* file_path, char* file_name, CommandStats* command_stats, ProcessFileCallback process_file_cb, ArchiveFileExtractionModeCallback get_extraction_mode, int depth) {
    char* ext = strrchr(file_name, '.');
#ifdef _WIN32
    ext = strrchr(file_path, '.');
    if (ext) tolowercase(ext);
#endif

    // ExtensionCount_increment(command_stats->extensions_count, !ext ? "unknown" : ext);

    if (ext && is_extension_denied(ext)) {
        if (search_debug) {
            printf("%*sSkipped: %s (extension %s is denied)\n", depth * 2, "", file_path, ext);
        }
        command_stats->other_files_skipped++;
        return -1;
    }

    if (!ext && !scan_all_files) {
        if (search_debug) {
            printf("%*sSkipped: %s (no extension; --scan-all-files is disabled)\n", depth * 2, "", file_path);
        }
        command_stats->other_files_skipped++;
        return -1;
    }
    if (ext) ext++;

    // Every container type -- ADF/DMS and all archive formats -- is handed to
    // the single per-file callback. The callback (search.c) opens the file with
    // the VFS adapter layer, which probes the concrete format and recurses into
    // nested containers itself. This keeps one recursion owner instead of the
    // old per-extension dispatch that split ADF vs archive handling here.
    (void)get_extraction_mode;
    uint64_t file_size = get_file_size(file_path);
    if (!scan_all_files && is_small_optical_image_file(file_path, (size_t)file_size)) {
        if (search_debug) {
            printf("%*sSkipped: %s (potential CD image is smaller than 1 MiB)\n",
                   depth * 2, "", file_path);
        }
        command_stats->other_files_skipped++;
        return -1;
    }
    if (scan_all_files || (ext && is_container_extension_allowed(ext))) {
        if (search_debug) {
            printf("%*sScanning: %s\n", depth * 2, "", file_path);
        }
        size_t matches = process_file_cb(file_path, file_name, file_size, depth);
        if (search_debug) {
            printf("%*sScanned: %s (%zu match(es))\n", depth * 2, "", file_path, matches);
        }
        return (int)matches;
    }

    if (search_debug) {
        printf("%*sSkipped: %s (extension %s is not in the archive whitelist)\n",
               depth * 2, "", file_path, ext ? ext - 1 : "(none)");
    }
    command_stats->other_files_skipped++;

    return -1;
}

size_t get_files_count(const char* startPath, string_vector_t* allowed_extensions) {
    size_t total_items = 0;
    // First, precalculate total items to be processed
    FileIterator iter_count;
    if (!init_iterator(&iter_count, startPath, recursive, allowed_extensions)) {
        free_iterator(&iter_count);
        return (size_t)-1;  // Indicate error
    }
    char filePathCount[_MAX_PATH], fileNameCount[_MAX_PATH];
    while (!interrupt_requested() && get_next_file(&iter_count, filePathCount, fileNameCount)) {
        total_items++;
    }
#ifdef __linux__
    if (iter_count.error) total_items = (size_t)-1;
#endif
    free_iterator(&iter_count);
    return total_items;
}

// Reusable function for searching files/directories
size_t search_files_and_dirs(
    const char*                       startPath,
    bool                              recursive,
    ProcessFileCallback               process_file_cb,
    ArchiveFileExtractionModeCallback get_extraction_mode,
    CommandStats*                     command_stats) {
    size_t          matches_found = 0;
    ExecutionTimer* timer = timer_start();
    int             path_type = is_file_or_directory(startPath);
    uint64_t        file_size = get_file_size(startPath);

    if (path_type == IS_PATH_FILE) {
        const char* dot = strrchr(startPath, '.');
        if (is_extension_denied(dot)) return 0;
        // With no extraction-mode callback the caller (VFS-engine based search)
        // decides internally what is a container, so process any non-empty file.
        ArchiveFileExtractionMode extraction_mode =
            get_extraction_mode ? get_extraction_mode((char*)startPath, (char*)startPath, file_size)
                                : (file_size > 0 ? EXTRACTION_FILE_CONTENT : EXTRACTION_SKIP);
#ifdef __linux__
        if (!get_extraction_mode && file_size == 0) {
            log_message(LOG_ERROR, "Empty or unreadable input: %s\n", startPath);
            matches_found = (size_t)-1;
            goto cleanup;
        }
#endif
        if (!interrupt_requested() && extraction_mode != EXTRACTION_SKIP) {
            matches_found = process_file_cb((char*)startPath, (char*)startPath, file_size, 0);
        }
    } else {
        /* Zero-init: string_vector_init inspects ->data to decide malloc vs
         * realloc, so an uninitialised stack struct (garbage ->data) leads to a
         * realloc on a non-heap pointer. */
        string_vector_t allowed_extensions = {0};
#ifdef __linux__
        initialize_allowed_archive_extensions(&allowed_extensions);
        if (!is_extension_denied(".adf")) string_vector_push(&allowed_extensions, ".adf");
#else
        string_vector_init_with_values(&allowed_extensions, (char* const[]){"*"}, 1);
#endif
        size_t total_items = get_files_count(startPath, &allowed_extensions);
        command_stats->processable_files_found = total_items;

        if (interrupt_requested()) {
            string_vector_cleanup(&allowed_extensions);
            goto cleanup;
        }

        // Now process files with progress info
        FileIterator iter;
        if (!init_iterator(&iter, startPath, recursive, &allowed_extensions)) {
            free_iterator(&iter);
            string_vector_cleanup(&allowed_extensions);
            return (size_t)-1;  // Indicate error
        }

        char filePath[_MAX_PATH], fileName[_MAX_PATH];
        while (!interrupt_requested() && get_next_file(&iter, filePath, fileName)) {
            int matches = 0;
            // display progress with total
            if (show_messages) {
                display_progress_line(filePath, fileName, command_stats);
            }
            matches = ProcessAnyArchiveFile(filePath, fileName, command_stats, process_file_cb, get_extraction_mode, 0);
            if (matches != -1) {
                matches_found += matches;
            }

            // if (show_messages && matches > 0) {
            //     printf("%s  File : %s  %s\n", C_ADF, filePath, C_RST);
            // }
        }
#ifdef __linux__
        if (iter.error || total_items == (size_t)-1 || total_items == 0) {
            log_message(LOG_ERROR, "No readable input or failed directory traversal: %s\n", startPath);
            matches_found = (size_t)-1;
        }
#endif
        if (stats) {
            display_progress_line("", "", command_stats);
        }
        free_iterator(&iter);
        string_vector_cleanup(&allowed_extensions);
    }

cleanup:
    if (command_stats) {
        command_stats->result = matches_found;
        command_stats->time_taken = timer_stop(timer);
    }

    return matches_found;
}

#endif

void display_stats(CommandStats* command_stats) {
    if (stats) {
        // Display comprehensive statistics
        printf("\n=== Statistics ===\n");
        printf("Matches: %zu\n", command_stats->matches_found);

        printf("ADFs: found: %zu | ", command_stats->adf_files_found);
        printf("checked: %zu (%s) | ", command_stats->adf_files_processed, format_size(command_stats->adf_files_processed_size));
        printf("skipped: %zu\n", command_stats->adf_files_skipped);

        printf("Other files: found: %zu | ", command_stats->other_files_found);
        printf("checked: %zu | ", command_stats->other_files_processed);
        printf("skipped: %zu\n", command_stats->other_files_skipped);

        if (command_stats->collection_requested) {
            printf("Collected (unique): %zu files | %zu ADFs\n",
                   command_stats->collected_files,
                   command_stats->collected_adfs);
        }

        printf("Time taken:");
        if (command_stats->time_taken > 0) {
            // format time as 00h 00m 00s 000ms
            int hours = (int)(command_stats->time_taken / 3600);
            int minutes = (int)((command_stats->time_taken - hours * 3600) / 60);
            int seconds = (int)(command_stats->time_taken - hours * 3600 - minutes * 60);
            int milliseconds = (int)((command_stats->time_taken - (int)command_stats->time_taken) * 1000);
            printf(" %02dh %02dm %02ds %03dms\n", hours, minutes, seconds, milliseconds);
        } else {
            printf("N/A\n");
        }

        if (command_stats->adf_files_processed > 0) {
            printf("Performance: %.2f files/sec, %s/sec\n",
                   (double)command_stats->adf_files_processed / command_stats->time_taken,
                   format_size(command_stats->adf_files_processed_size / command_stats->time_taken));
        }
        // ExtensionCount_print(command_stats->extensions_count);
    }
}
