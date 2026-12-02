#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <time.h>
#include "logs.h"
#include "utils.h"
#include "utils-file.h"
#include "globals.h"
#include "color.h"

// Tryb konsolowy
// log_message(LOG_INFO, "Start programu\n");
// log_message(LOG_WARNING, "Ostrzeżenie: brak pliku konfiguracyjnego\n");
// log_message(LOG_ERROR, "Błąd: nie udało się otworzyć portu\n");

// Tryb logowania do plików
// set_logging_mode(true, "info.log", "error.log");
// log_message(LOG_INFO, "Program wystartował\n");
// log_message(LOG_WARNING, "Pamięć bliska wyczerpaniu\n");
// log_message(LOG_ERROR, "Nie można otworzyć pliku danych\n");

// typedef enum
// {
//     LOG_INFO,
//     LOG_WARNING,
//     LOG_ERROR
// } LogLevel;

static bool  log_to_file = false;
static FILE *log_info_file = NULL;
static FILE *log_error_file = NULL;
char        *info_filename = NULL;
char        *error_filename = NULL;

static const char *level_to_str(LogLevel level) {
    switch (level) {
        case LOG_INFO:
            return "INFO";
        case LOG_WARNING:
            return "WARNING";
        case LOG_ERROR:
            return "ERROR";
        default:
            return "?";
    }
}

static const char *level_to_icon(LogLevel level) {
    switch (level) {
        case LOG_INFO:
            if (utf8) {
                return "ℹ️";
            }
            return "[i]";
        case LOG_WARNING:
            if (utf8) {
                return "⚠️";
            }
            return "[!]";
        case LOG_ERROR:
            if (utf8) {
                return "❌";
            }
            return "[x]";
        default:
            return "?";
    }
}

static const char *level_to_color(LogLevel level) {
    switch (level) {
        case LOG_INFO:
            return C_INFO;
        case LOG_WARNING:
            return C_WARNING;
        case LOG_ERROR:
            return C_ERROR;
        default:
            return C_RST;
    }
}

static void get_timestamp(char *buf, size_t size) {
    time_t     now = time(NULL);
    struct tm *t = localtime(&now);
    strftime(buf, size, "%Y-%m-%d %H:%M:%S", t);
}

char *combine_paths(const char *path1, const char *path2) {
    size_t len1 = strlen(path1);
    size_t len2 = strlen(path2);
    char  *result = malloc(len1 + len2 + 2);  // +2 for '/' and '\0'
    if (!result) return NULL;

    strcpy(result, path1);
    if (len1 > 0 && result[len1 - 1] != '/') {
        result[len1] = '/';
        strcpy(result + len1 + 1, path2);
    } else {
        strcpy(result + len1, path2);
    }
    return result;
}

void set_logging_mode(bool save_log_to_file) {
    if (save_log_to_file) {
        const char *exe_dir = get_exe_directory();
        if (exe_dir) {
            info_filename = combine_paths(exe_dir, "as.log");
            error_filename = combine_paths(exe_dir, "as.err");
        }
    }

    // Zamknij poprzednie pliki
    if (log_info_file) {
        fclose(log_info_file);
        log_info_file = NULL;
    }
    if (log_error_file) {
        fclose(log_error_file);
        log_error_file = NULL;
    }

    log_to_file = save_log_to_file;

    if (save_log_to_file) {
        if (info_filename)
            log_info_file = fopen(info_filename, "a");
        if (error_filename)
            log_error_file = fopen(error_filename, "a");

        // Jeśli otwarcie plików się nie udało, wyłącz logowanie do pliku
        if (!log_info_file || !log_error_file) {
            if (log_info_file) {
                fclose(log_info_file);
                log_info_file = NULL;
            }
            if (log_error_file) {
                fclose(log_error_file);
                log_error_file = NULL;
            }
            log_to_file = false;
        }
    }
}

void log_message(LogLevel level, const char *fmt, ...) {
    FILE *out = NULL;
    FILE *console_out = NULL;

    if (log_to_file) {
        if (level == LOG_INFO && log_info_file) {
            out = log_info_file;
        } else if ((level != LOG_INFO) && log_error_file) {
            out = log_error_file;
        }
    }

    if (level == LOG_INFO) {
        console_out = stdout;
    } else {
        console_out = stderr;
    }

    va_list args;
    va_start(args, fmt);

    if (log_to_file) {
        char timestamp[32];
        get_timestamp(timestamp, sizeof(timestamp));
        fprintf(out, "[%s] %-7s: ", timestamp, level_to_str(level));
        vfprintf(out, fmt, args);
        fflush(out);
    }

    if (color) {
        fprintf(console_out, "%s%s ", level_to_color(level), level_to_icon(level));
    }

    vfprintf(console_out, fmt, args);
    if (color) {
        fprintf(console_out, "%s", C_RST);
    }
    va_end(args);
}

void close_logging(void) {
    if (log_info_file) {
        fclose(log_info_file);
        log_info_file = NULL;
    }
    if (log_error_file) {
        fclose(log_error_file);
        log_error_file = NULL;
    }
    if (info_filename) {
        free(info_filename);
    }
    if (error_filename) {
        free(error_filename);
    }
    log_to_file = false;
}