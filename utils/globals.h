// globals.h
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "../entities/vector.h"

#ifndef GLOBALS_H
#define GLOBALS_H

typedef enum
{
    OUTPUT_MODE_AUTO,
    OUTPUT_MODE_NO,
    OUTPUT_MODE_FORCE
} output_mode_t;

extern bool          help;
extern bool          help2;
extern bool          test_run;
extern bool          quiet;
extern bool          verbose;
extern bool          debug;
extern bool          search_debug;
extern bool          save_log;
extern bool          raw;
extern bool          raw2;
extern bool          show_messages;
extern bool          show_verbose_messages;
extern bool          no_backup;
extern bool          color;
extern bool          stats;
extern bool          recursive;
extern bool          archive_debug;
extern bool          archive_plugins_disabled;
extern bool          list_libs;
extern bool          list_db;
extern bool          scan_all_files;
extern bool          utf8;
extern output_mode_t color_mode;
extern output_mode_t utf8_mode;
extern char         *out;
extern char         *allowed_exts;
extern char         *denied_exts;
extern char         *pl_enc;
extern int           bam;
// extern bool log_processed_files;

/*
 * Set to non-zero by the Ctrl+C console handler (installed in main). Long-running
 * operations (e.g. 8SVX playback) poll it to stop gracefully instead of being
 * killed, so they can free buffers and run their normal cleanup. Reset it with
 * clear_interrupt() before starting an interruptible operation.
 */
extern volatile sig_atomic_t interrupted;
void                         install_interrupt_handler(void);
void                         clear_interrupt(void);
int                          interrupt_requested(void);

void initialize_globals(int *argc, char *argv[]);
void free_globals();
bool is_console_output(void);
bool check_param(int *argc, char **argv, const char *param);
bool parse_string_argument(char **argv, int *argc, const char *arg_name, char **arg_value);
bool parse_number_argument(char **argv, int *argc, const char *arg_name, int *number_value);
bool extension_list_contains(const char *list, const char *extension);
bool is_extension_denied(const char *extension);
bool is_archive_extension_allowed(const char *extension);
bool is_container_extension_allowed(const char *extension);
bool is_small_optical_image_file(const char *path, size_t file_size);
void initialize_default_archive_extensions(string_vector_t *extensions);
void initialize_allowed_archive_extensions(string_vector_t *extensions);
void remove_dashed_arguments(int *argc, char **argv);

extern char **copy_argv(int argc, char **argv);
extern void   free_argv_copy(int argc, char **argv_copy);

#endif  // GLOBALS_H
