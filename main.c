#include <errno.h>
#include <time.h>

#include "utils/color.h"
#include "commands/commands.h"
#include "commands/command_groups.h"
#include "utils/constants.h"
#include "utils/dir_traversal.h"
#include "utils/globals.h"
#include "utils/utils.h"
#include "utils/utils-file.h"
#include "version.h"
#include "utils/bootblock.h"
#include "utils/file_database.h"
#include "utils/adfw.h"
#include "utils/tosec.h"
#ifdef _WIN32
#include "archives/7z.h"
#include "utils/dll_diagnostics.h"
#endif
#include "utils/logs.h"
#include "utils/print.h"

#if defined(ADF_SURGEON_USAGE_BUILD_FLAVOR_DEBUG) || defined(DEBUG)
#define ADF_SURGEON_BUILD_FLAVOR "debug"
#else
#define ADF_SURGEON_BUILD_FLAVOR "release"
#endif

#if defined(__TINYC__)
#define ADF_SURGEON_COMPILER_NAME "TCC"
#elif defined(__clang__)
#define ADF_SURGEON_COMPILER_NAME "clang"
#elif defined(__GNUC__)
#define ADF_SURGEON_COMPILER_NAME "GCC"
#else
#define ADF_SURGEON_COMPILER_NAME "unknown compiler"
#endif

#if defined(_WIN64) || defined(__x86_64__)
#define ADF_SURGEON_ARCHITECTURE "x64"
#elif defined(__aarch64__)
#define ADF_SURGEON_ARCHITECTURE "arm64"
#else
#define ADF_SURGEON_ARCHITECTURE "x86"
#endif

Command* commands[] = {
  &command_eight_svx,
  &command_archive,
  &command_bam,
  &command_clone_dates,
  &command_comment,
  &command_dir_compare,
  &command_compare,
  &command_convert,
  &command_copy,
  &command_create,
  &command_date,
#ifdef DEBUG
  &command_db_add,
#endif
  &command_delete,
  &command_dir,
  &command_disk_time,
  &command_entry,
  &command_export,
  &command_extract_adf,
  &command_extract_file,
  &command_extract_orphans,
  &command_fill,
  &command_find_duplicated,
  &command_find_refs,
  &command_fingerprint,
  &command_font,
  &command_fix_bads,
  &command_fix_checksum,
  &command_fix_dates,
  &command_fix_saddam,
  &command_format,
#ifdef DEBUG
  &command_hash,
#endif
  &command_hashchain,
  &command_hex_dump,
  &command_icon,
  &command_keymap,
  &command_identify,
  &command_import,
  &command_import_file,
  &command_install_bb,
  &command_label,
  &command_list_bads,
  &command_list_blocks,
  &command_make_adf,
  &command_mkdir,
  &command_patch,
  &command_protect,
  &command_rename,
  &command_replace_file,
  &command_report,
  &command_repair,
  &command_salvage,
  &command_search,
  &command_search_and_wipe,
  &command_show,
  &command_system_configuration,
  &command_type,
  &command_undelete,
  &command_version,
  &command_wipe,
#ifdef DEBUG
  &command_wipe_by_header_key,
#endif
  &command_wipe_deleted,
  &command_wipe_orphans,
  NULL};

void print_available_commands(char* exe_name) {
    printf("Available commands (run '%s <command>' to see help for each command):\n\n", exe_name);
    if (!help && !help2) {
        command_groups_print_available(commands, false, false);
        int command_index = 0;
        for (int i = 0; commands[i] != NULL; i++) {
            if (commands[i]->group) {
                continue;
            }
            if (command_index == 0) {
                printf("  ");
            }
            if (command_index > 0) {
                if (command_index % 8 == 0) {
                    printf(",\n  ");
                } else {
                    printf(", ");
                }
            }
            printf("%s%s%s", C_ENTRY1, commands[i]->name, C_RST);
            ++command_index;
        }
    } else {
        command_groups_print_available(commands, help, help2);
        for (int i = 0; commands[i] != NULL; i++) {
            if (commands[i]->group) {
                continue;
            }
            printf("  %s%-26s%s", C_ENTRY1, commands[i]->name, C_RST);
            if (commands[i]->desc && help) {
                printf(" - %s", commands[i]->desc);
            }
            if (commands[i]->params && help2) {
                printf(" ");
                print_usage_text_with_switches(stdout, commands[i]->params);
                printf("\n");
            } else {
                printf("\n");
            }
        }
    }
    printf("\n");
}

#if defined(DEBUG) && defined(_WIN32)
void log_execution(int argc, char* argv[]) {
    const char* log_file = "memwatch.log";
    FILE*       file = fopen(log_file, "a");  // Open in append mode
    if (!file) {
        perror("Failed to open log file");
        return;
    }

    // Get current date and time
    time_t now = time(NULL);

    // Log the date and time
    fprintf(file, "\n============= ");
    fprintf(file, "%s", ctime(&now));

    // Log the program arguments
    for (int i = 0; i < argc; i++) {
        fprintf(file, " %s", argv[i]);
    }

    fclose(file);
}
#endif

int main(int argc, char* argv[]) {
    int result = ERRORLEVEL_OK;
#ifndef _WIN32
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        printf("ADF Surgeon v%s build %d (%s; %s)\n", VERSION_STRING, VERSION,
               ADF_SURGEON_COMPILER_NAME, ADF_SURGEON_ARCHITECTURE);
        return 0;
    }
#endif
#if defined(DEBUG) && defined(_WIN32)
    log_execution(argc, argv);
#endif

    char** params = copy_argv(argc, argv);
    int    params_count = argc;

    initialize_globals(&params_count, params);
#ifndef _WIN32
    if (list_libs || archive_plugins_disabled) {
        fprintf(stderr, "Unsupported global option in this build.\n");
        result = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
#endif
    if (color && !enable_virtual_terminal() && color_mode == OUTPUT_MODE_AUTO) {
        color = false;
    }
    set_color_output(color);

    bool grouped_command = false;
    result = command_groups_normalize_argv(&params_count, params, commands, help, help2, &grouped_command);
    if (result != ERRORLEVEL_OK) {
#ifndef _WIN32
        if ((help || help2) && result == ERRORLEVEL_BAD_PARAMS) result = ERRORLEVEL_OK;
#endif
        goto cleanup;
    }
    install_interrupt_handler();
    enable_utf8();

    if (params_count < 2) {
        if (show_messages && ((!list_libs && !list_db) || help || help2)) {
            printf(
                "%s"
                " ___  _   ___ ___  ___\n"
                "| _ \\/_\\ | __| _ \\/ __|\n"
                "|  _/ _ \\| _||  _/ (_ |\n"
                "|_|/_/ \\_\\_| |_|  \\___|.pl proudly presents\n\n"
                "%s",
                C_ENTRY1, C_RST);
            printf("%sADF Surgeon v" VERSION_STRING " build %d (%s), %s compilation [%s; %s; default], MIT License%s\n",
                   C_ENTRY2, VERSION, COMPILE_DATE, ADF_SURGEON_BUILD_FLAVOR,
                   ADF_SURGEON_COMPILER_NAME, ADF_SURGEON_ARCHITECTURE, C_RST);
            printf("Vibe-coded by ZeeWolf (zeewolf16@gmail.com) of Polish Amiga Floppy Preservation Group\n\n");
            printf("%sInspect, repair, and preserve Amiga disk images.%s\n\n", C_GOOD, C_RST);

            printf("Usage: %s ", params[0]);
            print_usage_text_with_switches(stdout, "<command> <arguments> [switches]\n\n");

            print_available_commands(params[0]);
            if (!help && !help2) {
                command_groups_print_aliases();
            }

            printf("%sSwitches:%s\n\n", C_HEADER, C_RST);
            print_usage_text_with_switches(stdout, "  --help, -h,        - show description of commands\n");
            print_usage_text_with_switches(stdout, "  --help2, -h2       - show params of commands\n");
            print_usage_text_with_switches(stdout, "  --test-run, --dry-run, -t - do not save anything to disk - all changes are done in memory only\n");
            print_usage_text_with_switches(stdout, "  --color=[auto|no|force] - colorize output (default: auto)\n");
            print_usage_text_with_switches(stdout, "  --quiet, -q        - quiet mode, do not output anything to stdout\n");
            print_usage_text_with_switches(stdout, "  --verbose, -v      - display more informations on some commands\n");
            print_usage_text_with_switches(stdout, "  --debug            - show debug informations (examined sector details, etc)\n");
#ifdef _WIN32
            print_usage_text_with_switches(stdout, "  --list-libs        - list optional external DLLs and 7-Zip formats\n");
#endif
            print_usage_text_with_switches(stdout, "  --list-db          - list available ABR, TOSEC, and ADF-W database entries\n");
            print_usage_text_with_switches(stdout, "  --raw, -r          - output just raw values in separate lines (sector numbers, etc), useful for further processing\n");
            print_usage_text_with_switches(stdout, "  --raw2, -r2        - output just raw values, comma separated (sector numbers, etc), useful for further processing\n");
#ifndef _WIN32
            print_usage_text_with_switches(stdout, "  --recursive        - descend into subdirectories when expanding file patterns\n");
#endif
            print_usage_text_with_switches(stdout, "  --stats, -s        - display statistics summary (processed files, time, etc.)\n");
            print_usage_text_with_switches(stdout, "  --no-backup, -nb   - do not create modified file backup (WARNING: ADF will be overwritten with changes!)\n");
#ifdef _WIN32
            print_usage_text_with_switches(stdout, "  --out=<adf>, -o=   - save output to given file instead of creating backup\n");
#else
            print_usage_text_with_switches(stdout, "  --out=<adf>, -o=   - write a separate new ADF instead of replacing the input\n");
#endif
            print_usage_text_with_switches(stdout, "  --bam=<sector>     - assume Block Allocation Map at given sector\n");
            print_usage_text_with_switches(stdout, "  --pl=[amigapl|xjp|mazovia|latin2|biw] - convert Polish characters for displaying/exporting files using given encoding\n");
            print_usage_text_with_switches(stdout, "  --save-log         - save output to log files (as.log for info messages, and as.err for warnings, errors and debug)\n");
            print_usage_text_with_switches(stdout, "  --utf8=[auto|no|force] - use UTF-8 output and icons (default: auto)\n");
        }

#ifdef _WIN32
        if (list_libs) {
            print_dll_diagnostics();
        }
#endif
        if (list_db) {
            printf("ABR: %zu entries\n", bootblock_database_entry_count());
            printf("TOSEC: %zu entries\n", tosec_database_entry_count());
            printf("ADF-W: %zu entries\n", adfw_database_entry_count());
            printf("Files: %zu entries\n", file_database_entry_count());
        }
        if (list_libs || list_db) {
            result = ERRORLEVEL_OK;
        } else {
            result = ERRORLEVEL_NO_PARAMS;
        }
#ifndef _WIN32
        if (help || help2) result = ERRORLEVEL_OK;
#endif
        goto cleanup;
    }

    set_logging_mode(save_log);

    const char*     command_name = params[1];
    int             command_found = 0;
    ExecutionTimer* timer = NULL;

    for (int i = 0; commands[i] != NULL; i++) {
        if (strcmp(commands[i]->name, command_name) == 0 && (grouped_command || !commands[i]->group)) {
            command_found = 1;
            if (stats) {
                timer = timer_start();
            }

            int         adf_idx = commands[i]->get_adf_param_index ? commands[i]->get_adf_param_index() : -1;
            int         trailing_positional_args = 0;
            const char* adf_arg = (commands[i]->path_expansion != COMMAND_PATH_EXPANSION_NONE &&
                                   adf_idx > 0 && params_count > adf_idx)
                                      ? params[adf_idx]
                                      : NULL;
            if (commands[i]->path_expansion == COMMAND_PATH_EXPANSION_FILES_AND_IMAGES) {
                for (int arg_index = adf_idx + 1; arg_index < params_count; ++arg_index) {
                    if (params[arg_index][0] != '-') {
                        ++trailing_positional_args;
                    }
                }
            }
            int expand = adf_arg &&
                         (is_file_or_directory(adf_arg) == IS_PATH_DIR ||
                          strpbrk(adf_arg, "*?") != NULL);

            if (expand) {
                const char*     input_pattern = adf_arg;
                FileIterator    iter = {0};
                string_vector_t allowed_extensions = {0};
                string_vector_init_with_values(&allowed_extensions, (char* const[]){"*"}, 1);
                if (!init_iterator(&iter, input_pattern, recursive, &allowed_extensions)) {
                    free_iterator(&iter);
                    string_vector_cleanup(&allowed_extensions);
                    result = ERRORLEVEL_BAD_COMMAND;
                    goto cleanup;
                }

                char filePath[_MAX_PATH], fileName[_MAX_PATH];
                int  matched = 0;
                // Editing may create backups that also match the input pattern.
                string_vector_t paths = {0};
                int             scan_error = 0;
                while (get_next_file(&iter, filePath, fileName)) {
                    if (string_vector_push(&paths, filePath) != 0) {
                        scan_error = ENOMEM;
                        break;
                    }
                }
#ifdef __linux__
                if (!scan_error) scan_error = iter.error;
#endif
                free_iterator(&iter);
                if (scan_error) {
                    log_message(LOG_ERROR, "Failed to enumerate %s: %s\n", input_pattern, strerror(scan_error));
                    string_vector_cleanup(&paths);
                    string_vector_cleanup(&allowed_extensions);
                    result = ERRORLEVEL_FILE_ACCESS_ERROR;
                    goto cleanup;
                }
                for (size_t j = 0; j < paths.size; ++j) {
                    strcpy(filePath, paths.data[j]);
                    bool is_image = is_file_extension_handled_by_image_read(
                        get_file_extension(filePath));
                    if (!is_image) {
                        if (commands[i]->path_expansion == COMMAND_PATH_EXPANSION_IMAGES ||
                            trailing_positional_args > commands[i]->max_local_trailing_args) {
                            continue;
                        }
                        if (!commands[i]->local_extensions ||
                            (strcmp(commands[i]->local_extensions, "*") != 0 &&
                             !extension_list_contains(commands[i]->local_extensions,
                                                      get_file_extension(filePath)))) {
                            continue;
                        }
                    }
                    matched = 1;
                    if (show_messages) {
                        if (is_image) {
                            print_disk_header(get_path_without_current_directory(filePath));
                        } else {
                            print_header(get_path_without_current_directory(filePath), C_HEADER,
                                         NULL, HDR_STYLE_WAVY);
                        }
                    }

                    char** params_v = copy_argv(params_count, params);
                    int    params_count_v = params_count;
                    free(params_v[adf_idx]);
                    params_v[adf_idx] = filePath;
                    int file_result = commands[i]->execute(params_count_v, params_v);
                    if (file_result != ERRORLEVEL_OK) {
                        result = file_result;
                    }
                    params_v[adf_idx] = NULL;
                    free_argv_copy(params_count_v, params_v);
                }
                string_vector_cleanup(&paths);
                string_vector_cleanup(&allowed_extensions);

                if (!matched && result == ERRORLEVEL_OK) {
                    if (show_messages) log_message(LOG_ERROR, "No files matched: %s\n", input_pattern);
                    result = ERRORLEVEL_BAD_COMMAND;
                }
            } else {
                result = commands[i]->execute(params_count, params);
            }
            if (stats) {
                double time_elapsed = timer_stop(timer);
                if (time_elapsed > 0) {
                    printf("\n---\n");
                    printf("Time elapsed: %.3f s\n", time_elapsed);
                }
            }
            goto cleanup;
        }
    }

    if (!command_found) {
        if (show_messages) {
            log_message(LOG_ERROR, "Unknown command: %s\n", command_name);
            print_available_commands(params[0]);
        }
        result = ERRORLEVEL_BAD_COMMAND;
        goto cleanup;
    }

cleanup:
    free_argv_copy(params_count, params);
    free_globals();
    free_bootblock_identifiers();
    file_database_cleanup();
    tosec_cleanup();
    free_adfw_database();
#ifdef _WIN32
    cleanup_library();  // Cleanup 7z library resources
#endif
    close_logging();
    return result;
}
