#include "globals.h"

#ifdef __linux__
#include <unistd.h>
#else
#include <windows.h>
#endif

#include "pl_enc.h"
#include "utils.h"
#include "utils-file.h"

bool check_param(int* argc, char** argv, const char* param) {
    bool found = false;
    for (int i = 1; i < *argc;) {
        if (strcmp(argv[i], param) == 0) {
            // Shift arguments left to remove this one
            free(argv[i]);  // Free the removed argument
            for (int j = i; j < *argc - 1; j++) {
                argv[j] = argv[j + 1];
            }
            (*argc)--;
            argv[*argc] = NULL;  // Optional: NULL-terminate
            found = true;
        } else {
            i++;
        }
    }
    return found;
}

void remove_dashed_arguments(int* argc, char** argv) {
    for (int i = 1; i < *argc;) {
        if (argv[i][0] == '-') {  // Check if the argument starts with '-'
            free(argv[i]);        // Free the memory of the removed argument
            // Shift arguments left to remove this one
            for (int j = i; j < *argc - 1; j++) {
                argv[j] = argv[j + 1];
            }
            (*argc)--;           // Decrement the argument count
            argv[*argc] = NULL;  // Optional: NULL-terminate
        } else {
            i++;  // Move to the next argument
        }
    }
}

bool parse_string_argument(char** argv, int* argc, const char* arg_name, char** arg_value) {
    if (*argc == 0 || argv == NULL || arg_name == NULL || arg_value == NULL) {
        return false;  // Invalid input
    }
    // *arg_value = NULL;  // Initialize to NULL in case the argument is not found
    for (int i = 1; i < *argc; ++i) {
        if (strncmp(argv[i], arg_name, strlen(arg_name)) == 0 && strlen(argv[i]) >= (strlen(arg_name) + 1) && argv[i][strlen(arg_name)] == '=') {
            char* arg = argv[i];
            char* value = strchr(arg, '=');
            if (value != NULL) {
                value++;  // Move to the start of the value part

                *arg_value = strdup(value);  // Duplicate the value string

                free(argv[i]);  // Free the removed argument
                // Remove the argument from argv by shifting the array
                for (int j = i; j < *argc - 1; ++j) {
                    argv[j] = argv[j + 1];
                }
                argv[*argc - 1] = NULL;
                (*argc)--;

                return true;
            } else if (strcmp(arg, arg_name) == 0) {
                *arg_value = NULL;

                // Remove the argument from argv by shifting the array
                for (int j = i; j < *argc - 1; ++j) {
                    argv[j] = argv[j + 1];
                }
                argv[*argc - 1] = NULL;
                (*argc)--;

                return true;
            }
        }
    }
    return false;
}

bool parse_number_argument(char** argv, int* argc, const char* arg_name, int* number_value) {
    char* arg_value = NULL;
    if (parse_string_argument(argv, argc, arg_name, &arg_value)) {
        if (arg_value) {
            char*    endptr;
            long int value = strtol(arg_value, &endptr, 10);
            if (*endptr == '\0') {  // Check if the entire string was converted
                *number_value = (int)value;
                free(arg_value);
                return true;
            }
            free(arg_value);
        }
    }
    return false;
}

bool extension_list_contains(const char* list, const char* extension) {
    if (!list || !extension || !extension[0]) return false;

    const char* wanted = extension[0] == '.' ? extension + 1 : extension;
    size_t      wanted_length = strlen(wanted);
    const char* cursor = list;

    while (*cursor) {
        const char* start;
        size_t      length;

        while (*cursor == ',' || *cursor == ';' || *cursor == '|' ||
               *cursor == ' ' || *cursor == '\t') {
            cursor++;
        }
        start = cursor;
        while (*cursor && *cursor != ',' && *cursor != ';' && *cursor != '|' &&
               *cursor != ' ' && *cursor != '\t') {
            cursor++;
        }
        length = (size_t)(cursor - start);
        if (length > 0 && start[0] == '.') {
            start++;
            length--;
        }
        if (length == wanted_length && _strnicmp(start, wanted, length) == 0) {
            return true;
        }
    }

    return false;
}

static const char* const default_archive_extensions[] = {
#ifdef __linux__
  ".eadf", ".dms", ".lzx", ".pp"
#else
  ".adz", ".dms", ".ipf", ".lzx", ".pp", ".gz", ".gzip", ".tgz", ".lha", ".lzh",
  ".7z", ".zip", ".rar", ".r00", ".arj", ".tar", ".iso", ".udf", ".ccd",
  ".img", ".cdi", ".bin", ".isz", ".mdf", ".cso", ".nrg"
#endif
};

static const char* const optical_image_extensions[] = {
  ".iso", ".udf", ".ccd", ".img", ".cdi",
  ".bin", ".isz", ".mdf", ".cso", ".nrg"};

static bool normalize_extension_token(const char* start, size_t length,
                                      char* output, size_t output_size) {
    if (!start || !output || output_size < 3 || length == 0 || length >= output_size) {
        return false;
    }
    if (start[0] == '*') return false;

    if (start[0] == '.') {
        if (length < 2) return false;
        snprintf(output, output_size, "%.*s", (int)length, start);
    } else {
        snprintf(output, output_size, ".%.*s", (int)length, start);
    }
    return true;
}

bool is_extension_denied(const char* extension) {
    if (!extension || !extension[0]) return false;
    const char* dot = strrchr(extension, '.');
    return extension_list_contains(denied_exts, dot ? dot : extension);
}

bool is_archive_extension_allowed(const char* extension) {
    if (!extension || !extension[0] || is_extension_denied(extension)) return false;

    const char* dot = strrchr(extension, '.');
    const char* normalized = dot ? dot : extension;
    for (size_t i = 0; i < sizeof(default_archive_extensions) / sizeof(default_archive_extensions[0]); i++) {
        const char* default_extension = default_archive_extensions[i] + 1;
        if (_stricmp(normalized[0] == '.' ? normalized + 1 : normalized, default_extension) == 0) return true;
    }
    return extension_list_contains(allowed_exts, normalized);
}

bool is_container_extension_allowed(const char* extension) {
    if (!extension || !extension[0] || is_extension_denied(extension)) return false;

    const char* dot = strrchr(extension, '.');
    const char* normalized = dot ? dot : extension;
    const char* without_dot = normalized[0] == '.' ? normalized + 1 : normalized;
    return _stricmp(without_dot, "adf") == 0 || is_archive_extension_allowed(normalized);
}

bool is_small_optical_image_file(const char* path, size_t file_size) {
    const char* extension;

    if (!path || file_size >= 1024 * 1024) return false;
    extension = strrchr(path, '.');
    if (!extension) return false;

    for (size_t index = 0;
         index < sizeof(optical_image_extensions) / sizeof(optical_image_extensions[0]);
         index++) {
        if (_stricmp(extension, optical_image_extensions[index]) == 0) return true;
    }
    return false;
}

static void append_extension_list(const char* list, string_vector_t* extensions) {
    const char* cursor = list;
    if (!list || !extensions) return;

    while (*cursor) {
        const char* start;
        size_t      length;
        char        normalized[64];

        while (*cursor == ',' || *cursor == ';' || *cursor == '|' ||
               *cursor == ' ' || *cursor == '\t') cursor++;
        start = cursor;
        while (*cursor && *cursor != ',' && *cursor != ';' && *cursor != '|' &&
               *cursor != ' ' && *cursor != '\t') cursor++;
        length = (size_t)(cursor - start);
        if (!normalize_extension_token(start, length, normalized, sizeof(normalized))) continue;
        if (!is_extension_denied(normalized) && !string_vector_contains_ci(extensions, normalized)) {
            string_vector_push(extensions, normalized);
        }
    }
}

void initialize_default_archive_extensions(string_vector_t* extensions) {
    if (!extensions) return;
    string_vector_cleanup(extensions);
    string_vector_init(extensions, 16);

    for (size_t i = 0; i < sizeof(default_archive_extensions) / sizeof(default_archive_extensions[0]); i++) {
        string_vector_push(extensions, default_archive_extensions[i]);
    }
}

void initialize_allowed_archive_extensions(string_vector_t* extensions) {
    if (!extensions) return;
    initialize_default_archive_extensions(extensions);

    for (size_t i = extensions->size; i-- > 0;) {
        if (is_extension_denied(extensions->data[i])) {
            free(extensions->data[i]);
            memmove(&extensions->data[i], &extensions->data[i + 1],
                    (extensions->size - i - 1) * sizeof(extensions->data[0]));
            extensions->size--;
        }
    }
    append_extension_list(allowed_exts, extensions);
}

char** copy_argv(int argc, char** argv) {
    char** argv_copy = malloc((argc + 1) * sizeof(char*));
    if (!argv_copy) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }
    for (int i = 0; i < argc; i++) {
        argv_copy[i] = strdup(argv[i]);  // Duplicate each string
        if (!argv_copy[i]) {
            perror("strdup");
            exit(EXIT_FAILURE);
        }
    }
    argv_copy[argc] = NULL;  // Null-terminate
    return argv_copy;
}

// Free the copy of argv
void free_argv_copy(int argc, char** argv_copy) {
    for (int i = 0; i < argc; i++) {
        if (argv_copy[i] != NULL) {
            free(argv_copy[i]);
        }
    }
    free(argv_copy);
}

bool          help = false;
bool          help2 = false;
bool          test_run = false;
bool          quiet = false;
bool          verbose = false;
bool          debug = false;
bool          search_debug = false;
bool          raw = false;
bool          raw2 = false;
bool          show_messages = false;
bool          show_verbose_messages = false;
bool          no_backup = false;
bool          color = false;
bool          stats = false;
bool          recursive = false;
bool          archive_debug = false;
bool          archive_plugins_disabled = false;
bool          list_libs = false;
bool          list_db = false;
bool          scan_all_files = false;
bool          save_log = false;
bool          utf8 = false;
output_mode_t color_mode = OUTPUT_MODE_AUTO;
output_mode_t utf8_mode = OUTPUT_MODE_AUTO;
int           bam = -1;
// bool log_processed_files = false;

char* out = NULL;
char* allowed_exts = NULL;
char* denied_exts = NULL;
char* pl_enc = NULL;

volatile sig_atomic_t interrupted = 0;

#ifdef __linux__
static void console_ctrl_handler(int signum) {
    (void)signum;
    interrupted = 1;
}

void install_interrupt_handler(void) {
    signal(SIGINT, console_ctrl_handler);
}
#else
static BOOL WINAPI console_ctrl_handler(DWORD ctrl_type) {
    if (ctrl_type == CTRL_C_EVENT || ctrl_type == CTRL_BREAK_EVENT) {
        interrupted = 1;
        return TRUE; /* handled: do not run the default terminate-process action */
    }
    return FALSE;
}

void install_interrupt_handler(void) {
    SetConsoleCtrlHandler(console_ctrl_handler, TRUE);
}
#endif

void clear_interrupt(void) {
    interrupted = 0;
}

int interrupt_requested(void) {
    return interrupted != 0;
}

bool is_console_output(void) {
#ifdef __linux__
    return isatty(STDOUT_FILENO) != 0;
#else
    DWORD  mode;
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    return output != INVALID_HANDLE_VALUE && GetConsoleMode(output, &mode) != 0;
#endif
}

static bool color_mode_set = false;
static bool utf8_mode_set = false;

static void parse_output_mode(int* params_count, char* params[], const char* name,
                              output_mode_t* mode, bool* mode_set) {
    char* value = NULL;
    if (!parse_string_argument(params, params_count, name, &value)) return;

    if (*mode_set) {
        free(value);
        return;
    }

    if (value != NULL && _stricmp(value, "force") == 0) {
        *mode = OUTPUT_MODE_FORCE;
        *mode_set = true;
    } else if (_stricmp(value, "auto") == 0) {
        *mode = OUTPUT_MODE_AUTO;
        *mode_set = true;
    } else if (_stricmp(value, "no") == 0) {
        *mode = OUTPUT_MODE_NO;
        *mode_set = true;
    }
    free(value);
}

void parse_params_from_array(int* params_count, char* params[]) {
    help = help || check_param(params_count, params, "--help");
    help = help || check_param(params_count, params, "-h");
    help2 = help2 || check_param(params_count, params, "--help2");
    help2 = help2 || check_param(params_count, params, "-h2");
    test_run = test_run || check_param(params_count, params, "--test-run");
    test_run = test_run || check_param(params_count, params, "--dry-run");
    test_run = test_run || check_param(params_count, params, "-t");
    quiet = quiet || check_param(params_count, params, "--quiet");
    quiet = quiet || check_param(params_count, params, "-q");
    raw = raw || check_param(params_count, params, "--raw");
    raw = raw || check_param(params_count, params, "-r");
    raw2 = raw2 || check_param(params_count, params, "--raw2");
    raw2 = raw2 || check_param(params_count, params, "-r2");
    verbose = verbose || check_param(params_count, params, "--verbose");
    verbose = verbose || check_param(params_count, params, "-v");
    debug = debug || check_param(params_count, params, "--debug");
    search_debug = search_debug || check_param(params_count, params, "--search-debug");
    no_backup = no_backup || check_param(params_count, params, "--no-backup");
    no_backup = no_backup || check_param(params_count, params, "-nb");
    parse_output_mode(params_count, params, "--color", &color_mode, &color_mode_set);
    stats = stats || check_param(params_count, params, "--stats");
    stats = stats || check_param(params_count, params, "-s");
    recursive = recursive || check_param(params_count, params, "--recursive");
    archive_debug = archive_debug || check_param(params_count, params, "--archive-debug");
    archive_plugins_disabled = archive_plugins_disabled || check_param(params_count, params, "--no-archive-plugins");
    list_libs = list_libs || check_param(params_count, params, "--list-libs");
    list_db = list_db || check_param(params_count, params, "--list-db");
    scan_all_files = scan_all_files || check_param(params_count, params, "--scan-all-files");
    // log_processed_files = log_processed_files || check_param(params_count, params, "--log-processed-files");
    save_log = save_log || check_param(params_count, params, "--save-log");
    parse_output_mode(params_count, params, "--utf8", &utf8_mode, &utf8_mode_set);

    if (!parse_string_argument(params, params_count, "--out", &out)) {
        parse_string_argument(params, params_count, "-o", &out);
    }
    parse_string_argument(params, params_count, "--archive-exts", &allowed_exts);
    parse_string_argument(params, params_count, "--no-archive-exts", &denied_exts);
    parse_number_argument(params, params_count, "--bam", &bam);
    parse_string_argument(params, params_count, "--pl", &pl_enc);
}

void load_params_from_file() {
    char params_file[_MAX_PATH];
    if (!join_path(params_file, sizeof(params_file), get_exe_directory(), "as.cfg", '/') ||
        !file_exists(params_file)) {
        return;
    }
    if (verbose) {
        fprintf(stderr, "Loading additional parameters from %s\n", params_file);
    }

    FILE* file = fopen(params_file, "r");
    if (file == NULL) {
        perror("fopen");
        return;
    }
    char  line[256];
    char* params[256] = {0};
    int   params_count = 1;
    params[0] = NULL;  // first param is program name, will be set later if needed

    while (fgets(line, sizeof(line), file)) {
        // Remove newline character
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] != '\0' && line[0] != '#') {  // Ignore empty lines and comments
            // each line is a separate argument
            char* arg = strdup(line);
            // add arguments to array
            if (arg != NULL) {
                params[params_count++] = arg;
            }
        }
    }
    fclose(file);
    // parse the arguments
    parse_params_from_array(&params_count, params);

    // free the arguments
    for (int i = 0; i < params_count; i++) {
        if (params[i] != NULL) {
            free(params[i]);
        }
    }
}

// Function to initialize global variables based on command-line arguments
void initialize_globals(int* params_count, char* params[]) {
    parse_params_from_array(params_count, params);

    // alternatively load params from text file as.cfg (one param per line)
    // but not in test mode
    const char* env_var = getenv("TEST_MODE");
    if (env_var == NULL) {
        load_params_from_file();
    }

    color = color_mode == OUTPUT_MODE_FORCE ||
            (color_mode == OUTPUT_MODE_AUTO && is_console_output());
    utf8 = utf8_mode == OUTPUT_MODE_FORCE ||
           (utf8_mode == OUTPUT_MODE_AUTO && is_console_output());

    if (pl_enc != NULL) {
        initialize_lookup(pl_enc);
    }

    show_messages = !quiet && !raw && !raw2;
    show_verbose_messages = verbose && show_messages;

    if (show_messages) {
        if (test_run) {
            fprintf(stderr, "Test mode... nothing will be saved to disk.\n");
        }
    }
}

void free_globals() {
    if (out != NULL) {
        free(out);
    }
    if (allowed_exts != NULL) {
        free(allowed_exts);
    }
    if (denied_exts != NULL) {
        free(denied_exts);
    }
    if (pl_enc != NULL) {
        free(pl_enc);
    }
}