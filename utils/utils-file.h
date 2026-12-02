#ifndef UTILS_FILE_H
#define UTILS_FILE_H

#include <stdio.h>
#include <stdint.h>
#include <stddef.h>

#include "constants.h"
#include "entities/mem_buffer.h"
#include "utils.h"

typedef struct LocalFileMetadata
{
    AmigaTime       modification_time;
    ProtectionFlags protection;
} LocalFileMetadata;

typedef struct {
#ifdef __linux__
    int fd;
#else
    char path[MAX_PATH_LENGTH];
#endif
} ExtractDirectory;

bool extract_directory_create(ExtractDirectory* dir, const ExtractDirectory* parent, const char* name);
bool extract_directory_metadata(const ExtractDirectory* dir, const LocalFileMetadata* metadata);
bool extract_directory_write(const ExtractDirectory* dir, const char* name, mem_buffer_t buffer, const LocalFileMetadata* metadata);
void extract_directory_close(ExtractDirectory* dir);

#define FILE_STREAMING_THRESHOLD_BYTES (UINT64_C(1024) * UINT64_C(1024) * UINT64_C(1024))

mem_buffer_t file_read_binary(const char* filepath);

#ifdef __linux__
struct ADF_File;
/* Directory creation returns an owned descriptor. Child names are single components. */
int  open_output_directory(const char* path);
int  open_output_directory_at(int parent_fd, const char* name);
bool get_fd_metadata(int fd, LocalFileMetadata* metadata);
int  create_new_output_directory(const char* path);
int  create_new_directory_at(int parent_fd, const char* name);
int  write_new_file_at(int dir_fd, const char* name, mem_buffer_t buffer, const LocalFileMetadata* metadata);
bool set_output_metadata(int fd, const LocalFileMetadata* metadata);
bool safe_output_component(const char* name);
bool             is_raw_adf_path(const char* path);
struct ADF_File* load_raw_image(const char* path);
int              replace_raw_image(const struct ADF_File* image, bool backup);
int              save_new_image(const char* path, const struct ADF_File* image);
#endif

int         file_seek64(FILE* stream, int64_t offset, int origin);
int64_t     file_tell64(FILE* stream);
char*       get_exe_directory();
bool        get_module_directory(char* directory, size_t capacity);
uint64_t    get_file_size(const char* file_path);
bool        get_local_file_metadata(const char* file_path, LocalFileMetadata* metadata);
bool        set_local_file_metadata(const char* file_path, const LocalFileMetadata* metadata);
void        get_directory_path(const char* path, char* output);
void        replace_file_extension(const char* full_path, const char* new_extension, char* output);
static inline bool join_path(char* output, size_t output_size, const char* parent, const char* name, char separator) {
    if (!output || !output_size || !parent || !name) return false;
    int written = snprintf(output, output_size, "%s%c%s", parent, separator, name);
    return written >= 0 && (size_t)written < output_size;
}
bool        get_default_extraction_directory(const char* source_file, char* output_directory, size_t output_directory_size);
bool        amiga_path_to_local_path(const char* output_directory, const char* amiga_path, char* local_path, size_t local_path_size);
int         ensure_directory_exists(const char* directory);
bool        file_exists(const char* filename);
const char* get_last_path_component(const char* path);
static inline void get_path_name_but_last(const char* full_path, char* output) {
    const char* slash = strrchr(full_path, '/');
    size_t length = slash ? (size_t)(slash - full_path) : 0;
    memmove(output, full_path, length);
    output[length] = '\0';
}
void        get_file_name_without_extension(const char* full_path, char* output);
char*       get_file_extension(const char* filename);
char*       get_path_without_current_directory(const char* path);
void        get_file_path(const char* full_path, char* output);
void        replace_backslash_with_slash(char* str);
int         create_directories(const char* path);
const char* get_unique_file_name(const char* desired_name);
int         write_data_to_file(const char* filename, mem_buffer_t buffer);
int         clear_read_only_attribute(const char* filename);
bool        is_adf_read_only(const char* filename);
int         is_file_or_directory(const char* path);

#endif  // UTILS_FILE_H
