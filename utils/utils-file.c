#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <errno.h>
#ifdef __linux__
#include <fcntl.h>
#include <limits.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#else
#include <direct.h>
#include <windows.h>
#endif

#include "utils.h"
#include "globals.h"
#include "constants.h"
#include "common.h"
#include "logs.h"
#include "utils-file.h"
#ifdef __linux__
#include "adf_operations.h"
#endif

#ifdef _WIN32
#include <sys/stat.h>  // for struct __stat64
#include <io.h>
#endif

int file_seek64(FILE* stream, int64_t offset, int origin) {
#ifdef __linux__
    return fseeko(stream, offset, origin);
#else
    return _fseeki64(stream, offset, origin);
#endif
}

int64_t file_tell64(FILE* stream) {
#if defined(__linux__)
    return ftello(stream);
#elif defined(__TINYC__)
    return _telli64(_fileno(stream));
#else
    return _ftelli64(stream);
#endif
}

mem_buffer_t file_read_binary(const char* filepath) {
    mem_buffer_t buffer = mem_buffer_init();
    if (!filepath) return buffer;

    FILE* f = fopen(filepath, "rb");
    if (!f) return buffer;
    size_t size = 0;

    if (file_seek64(f, 0, SEEK_END) != 0) goto cleanup;
    int64_t pos = file_tell64(f);
    if (pos < 0) goto cleanup;
    size = (size_t)pos;
    if (file_seek64(f, 0, SEEK_SET) != 0) goto cleanup;

    if (size > 0) {
        buffer = mem_buffer_alloc(size);
        if (!buffer.data) goto cleanup;

        size_t read = fread(buffer.data, 1, size, f);
        if (read != size) goto cleanup;
    } else {
        buffer = mem_buffer_alloc(1);
        if (!buffer.data) goto cleanup;
    }

    buffer.size = size;

    fclose(f);
    return buffer;

cleanup:
    if (f) fclose(f);
    mem_buffer_free(&buffer);
    return buffer;
}

#ifdef __linux__
bool get_module_directory(char* directory, size_t capacity) {
    if (!directory || capacity < 2) return false;
    ssize_t length = readlink("/proc/self/exe", directory, capacity);
    if (length <= 0 || (size_t)length >= capacity) return false;
    directory[length] = '\0';
    char* slash = strrchr(directory, '/');
    if (!slash) return false;
    slash[slash == directory] = '\0';
    return true;
}

char* get_exe_directory(void) {
    static char directory[PATH_MAX];
    return get_module_directory(directory, sizeof(directory)) ? directory : NULL;
}
#else
char* get_exe_directory() {
    static char exe_directory[_MAX_PATH];
    if (GetModuleFileName(NULL, exe_directory, sizeof(exe_directory)) == 0) {
        return NULL;  // Error getting the executable path
    }

    // Remove the executable name to get the directory
    char* last_slash = strrchr(exe_directory, '\\');
    if (last_slash != NULL) {
        *last_slash = '\0';  // Null-terminate to remove the executable name
    }

    return exe_directory;
}

bool get_module_directory(char* directory, size_t capacity) {
    HMODULE module = NULL;
    DWORD   length;
    char*   separator;
    if (!directory || !capacity || capacity > MAXDWORD ||
        !GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)&get_module_directory, &module)) return false;
    length = GetModuleFileNameA(module, directory, (DWORD)capacity);
    if (!length || length >= capacity) return false;
    separator = strrchr(directory, '\\');
    if (!separator) return false;
    *separator = '\0';
    return true;
}

#endif

bool extract_directory_create(ExtractDirectory* dir, const ExtractDirectory* parent, const char* name) {
#ifdef __linux__
    dir->fd = parent ? create_new_directory_at(parent->fd, name) : create_new_output_directory(name);
    return dir->fd >= 0;
#else
    if (parent) {
        if (!amiga_path_to_local_path(parent->path, name, dir->path, sizeof(dir->path))) return false;
    } else {
        if (strlen(name) >= sizeof(dir->path)) return false;
        strcpy(dir->path, name);
    }
    return ensure_directory_exists(dir->path) == FN_OK;
#endif
}

bool extract_directory_metadata(const ExtractDirectory* dir, const LocalFileMetadata* metadata) {
#ifdef __linux__
    return set_output_metadata(dir->fd, metadata);
#else
    return set_local_file_metadata(dir->path, metadata);
#endif
}

bool extract_directory_write(const ExtractDirectory* dir, const char* name, mem_buffer_t buffer, const LocalFileMetadata* metadata) {
#ifdef __linux__
    return write_new_file_at(dir->fd, name, buffer, metadata) == FN_OK;
#else
    char path[MAX_PATH_LENGTH];
    return amiga_path_to_local_path(dir->path, name, path, sizeof(path)) && clear_read_only_attribute(path) == FN_OK &&
           write_data_to_file(path, buffer) == FN_OK && set_local_file_metadata(path, metadata);
#endif
}

void extract_directory_close(ExtractDirectory* dir) {
#ifdef __linux__
    close(dir->fd);
#else
    (void)dir;
#endif
}

// Updated function using uint64_t
uint64_t get_file_size(const char* file_path) {
#ifdef _WIN32
    struct __stat64 file_stat;
    if (_stat64(file_path, &file_stat) != 0) {
        return 0;  // Return 0 for error since we can't use negative values
    }
    return (uint64_t)file_stat.st_size;
#else
    struct stat file_stat;
    if (stat(file_path, &file_stat) != 0) {
        return 0;
    }
    return (uint64_t)file_stat.st_size;
#endif
}

bool file_exists(const char* filename) {
#ifdef __linux__
    struct stat st;
    return filename && stat(filename, &st) == 0 && S_ISREG(st.st_mode);
#else
    FILE* f = fopen(filename, "rb");
    if (f) {
        fclose(f);
        return true;
    }
    return false;
#endif
}

#ifndef __linux__
static ProtectionFlags default_import_protection(void) {
    ProtectionFlags protection = {
      .is_deletable = true,
      .is_executable = true,
      .is_writable = true,
      .is_readable = true,
      .is_archived = false,
      .is_pure = false,
      .is_script = false,
      .is_hold = false};
    return protection;
}

bool get_local_file_metadata(const char* file_path, LocalFileMetadata* metadata) {
    if (!file_path || !metadata) {
        return false;
    }

    metadata->protection = default_import_protection();
    if (getenv("TEST_MODE") != NULL) {
        metadata->modification_time = get_current_amiga_time();
        return true;
    }

    WIN32_FILE_ATTRIBUTE_DATA attribute_data;
    SYSTEMTIME                utc_system_time;
    SYSTEMTIME                local_system_time;

    if (!GetFileAttributesExA(file_path, GetFileExInfoStandard, &attribute_data) ||
        !FileTimeToSystemTime(&attribute_data.ftLastWriteTime, &utc_system_time) ||
        !SystemTimeToTzSpecificLocalTime(NULL, &utc_system_time, &local_system_time)) {
        return false;
    }

    DateTime modification_date_time = {
      .day = local_system_time.wDay,
      .month = local_system_time.wMonth,
      .year = local_system_time.wYear,
      .hour = local_system_time.wHour,
      .minute = local_system_time.wMinute,
      .second = local_system_time.wSecond,
      .millisecond = local_system_time.wMilliseconds};
    if (!datetime_to_amiga_time(&modification_date_time, &metadata->modification_time)) {
        return false;
    }

    metadata->protection.is_writable = (attribute_data.dwFileAttributes & FILE_ATTRIBUTE_READONLY) == 0;
    return true;
}

bool set_local_file_metadata(const char* file_path, const LocalFileMetadata* metadata) {
    if (!file_path || !metadata) {
        return false;
    }

    DateTime local_date_time = amigaTimeFormat(
        metadata->modification_time.days,
        metadata->modification_time.mins,
        metadata->modification_time.ticks);
    SYSTEMTIME local_system_time = {
      .wYear = (WORD)local_date_time.year,
      .wMonth = (WORD)local_date_time.month,
      .wDay = (WORD)local_date_time.day,
      .wHour = (WORD)local_date_time.hour,
      .wMinute = (WORD)local_date_time.minute,
      .wSecond = (WORD)local_date_time.second,
      .wMilliseconds = (WORD)local_date_time.millisecond};
    SYSTEMTIME utc_system_time;
    FILETIME   file_time;

    if (!TzSpecificLocalTimeToSystemTime(NULL, &local_system_time, &utc_system_time) ||
        !SystemTimeToFileTime(&utc_system_time, &file_time)) {
        return false;
    }

    DWORD original_attributes = GetFileAttributesA(file_path);
    if (original_attributes == INVALID_FILE_ATTRIBUTES) {
        return false;
    }

    DWORD writable_attributes = original_attributes & ~FILE_ATTRIBUTE_READONLY;
    if (writable_attributes != original_attributes &&
        !SetFileAttributesA(file_path, writable_attributes)) {
        return false;
    }

    HANDLE handle = CreateFileA(
        file_path,
        FILE_WRITE_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_BACKUP_SEMANTICS,
        NULL);
    bool timestamp_set = handle != INVALID_HANDLE_VALUE &&
                         SetFileTime(handle, NULL, NULL, &file_time);
    if (handle != INVALID_HANDLE_VALUE) {
        CloseHandle(handle);
    }

    DWORD final_attributes = metadata->protection.is_writable
                                 ? writable_attributes
                                 : writable_attributes | FILE_ATTRIBUTE_READONLY;
    if (!SetFileAttributesA(file_path, final_attributes)) {
        return false;
    }

    return timestamp_set;
}

// Function to get path to directory, skipping last file part (if any)
// examples that have to pass:
// 1. tests\adf (returns tests\adf\)
// 2. tests\adf\ (returns tests\adf\)
// 3. tests (returns tests\)
// 4. tests\adf\somefile.dms (returns tests\adf\)
void get_directory_path(const char* path, char* output) {
    size_t len = strlen(path);
    if (len == 0) {
        output[0] = '\0';
        return;
    }

    // Copy the input path
    strcpy(output, path);

    // Remove trailing backslashes
    while (len > 0 && output[len - 1] == '\\') {
        output[--len] = '\0';
    }

    // Find the last backslash
    char* last_backslash = strrchr(output, '\\');

    if (last_backslash == NULL) {
        // No backslash found - it's just a directory name
        // Add trailing backslash
        strcat(output, "\\");
    } else {
        // Check if there's a dot after the last backslash (indicating a file)
        char* dot_after_slash = strchr(last_backslash + 1, '.');
        if (dot_after_slash != NULL) {
            // There's a file extension, so truncate at the last backslash
            *(last_backslash + 1) = '\0';
        } else {
            // No file extension, so it's a directory - add trailing backslash
            strcat(output, "\\");
        }
    }
}

#endif

void replace_file_extension(const char* full_path, const char* new_extension, char* output) {
    // find last dot in the file name and add new_extension
    const char* last_dot = strrchr(full_path, '.');
    if (last_dot != NULL) {
        size_t base_name_length = last_dot - full_path;
        strncpy(output, full_path, base_name_length);
        output[base_name_length] = '\0';  // Null-terminate the string
    } else {
        // If no dot is found, just copy the full path
        strcpy(output, full_path);
    }
    strcat(output, new_extension);
}

void get_file_name_without_extension(const char* full_path, char* output) {
    // Find the last occurrence of a backslash (Windows path separator)
    const char* last_backslash = strrchr(full_path, '\\');
    const char* file_name = last_backslash ? last_backslash + 1 : full_path;

    // Find the last dot in the file name
    const char* last_dot = strrchr(file_name, '.');
    size_t      name_length = last_dot ? (size_t)(last_dot - file_name) : strlen(file_name);

    // Copy the file name without extension
    strncpy(output, file_name, name_length);
    output[name_length] = '\0';  // Null-terminate the string
}

char* get_file_extension(const char* filename) {
#ifdef __linux__
    filename = get_last_path_component(filename);
#endif
    const char* last_dot = strrchr(filename, '.');
    if (last_dot && last_dot != filename) {
        return (char*)(last_dot);  // Return pointer to the dot in the original string
    }
    return NULL;  // No extension found
}

void get_file_path(const char* full_path, char* output) {
    // Find the last occurrence of a backslash (Windows path separator)
    const char* last_backslash = strrchr(full_path, '\\');

    if (last_backslash) {
        size_t path_length = (size_t)(last_backslash - full_path) + 1;  // Include the backslash
        strncpy(output, full_path, path_length);
        output[path_length] = '\0';  // Null-terminate the string
    } else {
        // If no backslash is found, the path is empty
        output[0] = '\0';
    }
}

char* get_path_without_current_directory(const char* path) {
    // If path starts with ".\" or "./", skip these characters
    if (path[0] == '.' && (path[1] == '\\' || path[1] == '/')) {
        return (char*)(path + 2);
    }
    return (char*)path;
}

const char* get_last_path_component(const char* path) {
    // Find the last occurrence of the directory separator for both Unix ('/') and Windows ('\\')
    const char* last_slash = strrchr(path, '/');
#ifdef __linux__
    return last_slash ? last_slash + 1 : path;
#else
    const char* last_backslash = strrchr(path, '\\');

    // Determine which is the last separator found
    const char* last_separator = last_slash > last_backslash ? last_slash : last_backslash;

    // If no separator was found, return the original path (meaning it's just a file name)
    if (last_separator == NULL) {
        return path;
    }

    // Return the part of the string after the last separator
    return last_separator + 1;
#endif
}

bool get_default_extraction_directory(const char* source_file, char* output_directory, size_t output_directory_size) {
    if (!source_file || !output_directory || output_directory_size == 0) {
        return false;
    }

    const char* file_name = get_last_path_component(source_file);
    const char* extension = strrchr(file_name, '.');

    if (extension && extension != file_name) {
        size_t base_length = (size_t)(extension - source_file);
        if (base_length + 1 > output_directory_size) {
            return false;
        }
        memcpy(output_directory, source_file, base_length);
        output_directory[base_length] = '\0';
        return true;
    }

    int written = snprintf(output_directory, output_directory_size, "%s_extracted", source_file);
    return written >= 0 && (size_t)written < output_directory_size;
}

static bool append_safe_path_component(char* output_path, size_t output_path_size, const char* component, size_t component_length) {
    char   amiga_component[MAX_NAME_LENGTH + 1];
    char   local_component[MAX_NAME_LENGTH + 1];
    size_t output_length = strlen(output_path);

    if (component_length == 0 || component_length > MAX_NAME_LENGTH ||
        component_length >= sizeof(amiga_component)) {
        return false;
    }

    memcpy(amiga_component, component, component_length);
    amiga_component[component_length] = '\0';
    snprintf(local_component, sizeof(local_component), "%s", sanitize_amiga_filename(amiga_component));
    if (local_component[0] == '\0') {
        snprintf(local_component, sizeof(local_component), "_");
    }

    int written = snprintf(output_path + output_length,
                           output_path_size - output_length,
                           "%s%s",
                           output_length > 0 && output_path[output_length - 1] != '\\' && output_path[output_length - 1] != '/' ? "\\" : "",
                           local_component);
    return written >= 0 && (size_t)written < output_path_size - output_length;
}

bool amiga_path_to_local_path(const char* output_directory, const char* amiga_path, char* local_path, size_t local_path_size) {
    const char* cursor = amiga_path;

    if (!output_directory || !amiga_path || !local_path || local_path_size == 0 ||
        snprintf(local_path, local_path_size, "%s", output_directory) >= local_path_size) {
        return false;
    }

    while (*cursor) {
        while (*cursor == '/' || *cursor == '\\') {
            cursor++;
        }
        if (*cursor == '\0') {
            break;
        }

        const char* component = cursor;
        while (*cursor && *cursor != '/' && *cursor != '\\') {
            cursor++;
        }
        if (!append_safe_path_component(local_path, local_path_size, component, (size_t)(cursor - component))) {
            return false;
        }
    }

    return strcmp(local_path, output_directory) != 0;
}

void replace_backslash_with_slash(char* str) {
    if (str == NULL) return;  // Handle null pointer gracefully

    while (*str) {
        if (*str == '\\') {
            *str = '/';
        }
        str++;
    }
}

#ifndef __linux__
int create_directories(const char* path) {
    char  buffer[MAX_PATH];
    char* p = buffer;

    // Copy the input path to the buffer
    strncpy(buffer, path, MAX_PATH);
    buffer[MAX_PATH - 1] = '\0';  // Ensure null-termination

    // Replace forward slashes with backslashes
    for (p = buffer; *p; p++) {
        if (*p == '/') {
            *p = '\\';
        }
    }

    // Iterate through the path and create directories
    for (p = buffer; *p; p++) {
        if (*p == '\\') {
            *p = '\0';  // Temporarily truncate the path at the current backslash
            // Skip only the drive prefix (e.g., C:), not the directories after it.
            if (!(buffer[0] && buffer[1] == ':' && buffer[2] == '\0')) {
                if (_mkdir(buffer) == -1) {
                    // If the directory already exists, ignore the error
                    if (errno != EEXIST) {
                        return FN_FAIL;  // Failed to create directory
                    }
                }
            }
            *p = '\\';  // Restore the backslash
        }
    }

    // Create the final directory
    // if (_mkdir(buffer) == -1) {
    //     if (errno != EEXIST) {
    //         return -1;  // Failed to create directory
    //     }
    // }

    return FN_OK;  // Success
}

int ensure_directory_exists(const char* directory) {
    char directory_marker[MAX_PATH_LENGTH];

    if (!directory || directory[0] == '\0' ||
        snprintf(directory_marker, sizeof(directory_marker), "%s\\.", directory) >= sizeof(directory_marker)) {
        log_message(LOG_ERROR, "Directory path is too long.\n");
        return FN_FAIL;
    }

    if (is_file_or_directory(directory) == IS_PATH_FILE) {
        log_message(LOG_ERROR, "Path is a file: %s\n", directory);
        return FN_FAIL;
    }

    if (create_directories(directory_marker) != FN_OK ||
        is_file_or_directory(directory) != IS_PATH_DIR) {
        log_message(LOG_ERROR, "Unable to create directory: %s\n", directory);
        return FN_FAIL;
    }

    return FN_OK;
}

const char* get_unique_file_name(const char* desired_name) {
    // define output as static
    static char output_buffer[MAX_PATH_LENGTH];
    char*       output = output_buffer;

    if (!desired_name || !output) return NULL;
    if (strlen(desired_name) >= sizeof(output_buffer)) return desired_name;

    // Check if the desired name already exists
    if (!file_exists(desired_name)) {
        snprintf(output, sizeof(output_buffer), "%s", desired_name);
        return output;
    }

    // Split the desired name into base and extension
    char        base_name[MAX_PATH_LENGTH];
    char        extension[MAX_PATH_LENGTH] = "";
    const char* last_dot = strrchr(desired_name, '.');
    if (last_dot) {
        size_t base_length = last_dot - desired_name;
        if (base_length >= sizeof(base_name)) base_length = sizeof(base_name) - 1;
        snprintf(base_name, sizeof(base_name), "%.*s", (int)base_length, desired_name);
        snprintf(extension, sizeof(extension), "%s", last_dot);  // Include the dot in the extension
    } else {
        snprintf(base_name, sizeof(base_name), "%s", desired_name);
    }

    // Try appending numbers to the base name until we find a non-existing file
    for (int i = 1; i < 1000; i++) {
        int written = snprintf(output, sizeof(output_buffer), "%s_%d%s", base_name, i, extension);
        if (written < 0 || (size_t)written >= sizeof(output_buffer)) return desired_name;
        if (!file_exists(output)) {
            return output;
        }
    }

    return desired_name;  // Fallback to the original name
}

int write_data_to_file(const char* filename, mem_buffer_t buffer) {
    if (create_directories(filename) != FN_OK) {
        log_message(LOG_ERROR, "Creating full path failed\n");
        return FN_FAIL;
    }

    if (buffer.size > 0 && !buffer.data) {
        log_message(LOG_ERROR, "Cannot write a non-empty buffer without data\n");
        return FN_FAIL;
    }

    FILE* file = fopen(filename, "wb");
    if (!file) {
        log_message(LOG_ERROR, "Unable to open file %s for writing\n", filename);
        return FN_FAIL;
    }

    if (buffer.size > 0 && fwrite(buffer.data, sizeof(uint8_t), buffer.size, file) != buffer.size) {
        log_message(LOG_ERROR, "Failed to write data to file\n");
        fclose(file);
        return FN_FAIL;
    }
    fclose(file);

    return FN_OK;
}

bool is_adf_read_only(const char* filename) {
    DWORD attributes = GetFileAttributes(filename);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        return false;  // File does not exist or error
    }
    return (attributes & FILE_ATTRIBUTE_READONLY) != 0;
}

int clear_read_only_attribute(const char* filename) {
    DWORD attributes;

    // Get the current file attributes
    attributes = GetFileAttributes(filename);

    // If the file doesn't exist, return success
    if (attributes == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_FILE_NOT_FOUND) {
        // printf("File not found. No action needed.\n");
        return 0;
    } else if (attributes == INVALID_FILE_ATTRIBUTES) {
        log_message(LOG_ERROR, "Unable to get file attributes\n");
        return 1;
    }

    // Check if the read-only attribute is set
    if (attributes & FILE_ATTRIBUTE_READONLY) {
        // Clear the read-only attribute
        attributes &= ~FILE_ATTRIBUTE_READONLY;

        // Set the modified attributes
        if (!SetFileAttributes(filename, attributes)) {
            log_message(LOG_ERROR, "Unable to set file attributes\n");
            return 1;
        }

        // printf("File attributes changed successfully.\n");
    }

    return 0;
}

int is_file_or_directory(const char* path) {
    DWORD attributes = GetFileAttributes(path);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        // Error: path does not exist or other error
        return IS_PATH_UNKNOWN;
    }

    if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
        return IS_PATH_DIR;  // It's a directory
    } else {
        return IS_PATH_FILE;  // It's a file
    }
}
#else
int is_file_or_directory(const char* path) {
    struct stat st;
    if (!path || stat(path, &st) != 0) return IS_PATH_UNKNOWN;
    if (S_ISDIR(st.st_mode)) return IS_PATH_DIR;
    return S_ISREG(st.st_mode) ? IS_PATH_FILE : IS_PATH_UNKNOWN;
}

bool is_adf_read_only(const char* path) {
    return access(path, W_OK) != 0;
}

bool safe_output_component(const char* name) {
    if (!name || !*name || !strcmp(name, ".") || !strcmp(name, "..") || strlen(name) > NAME_MAX) return false;
    for (const unsigned char* p = (const unsigned char*)name; *p; ++p) {
        if (*p < 32 || *p == 127 || *p == '/' || *p == '\\' || *p == ':') return false;
    }
    return true;
}

static int output_directory_at(int parent_fd, const char* name, bool exclusive) {
    if (!safe_output_component(name)) { errno = EINVAL; return -1; }
    int flags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
    if (!exclusive) {
        int fd = openat(parent_fd, name, flags);
        if (fd >= 0 || errno != ENOENT) return fd;
    }
    if (mkdirat(parent_fd, name, 0700) != 0 && (exclusive || errno != EEXIST)) return -1;
    return openat(parent_fd, name, flags);
}

int open_output_directory_at(int parent_fd, const char* name) {
    return output_directory_at(parent_fd, name, false);
}

int create_new_directory_at(int parent_fd, const char* name) {
    return output_directory_at(parent_fd, name, true);
}

int open_output_directory(const char* path) {
    char copy[PATH_MAX];
    if (!path || !*path || strlen(path) >= sizeof(copy)) { errno = EINVAL; return -1; }
    strcpy(copy, path);
    char* state = NULL;
    for (char* part = strtok_r(copy, "/", &state); part; part = strtok_r(NULL, "/", &state)) {
        if (strcmp(part, ".") && !safe_output_component(part)) { errno = EINVAL; return -1; }
    }
    int fd = open(*path == '/' ? "/" : ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    strcpy(copy, path);
    for (char* part = strtok_r(copy, "/", &state); fd >= 0 && part; part = strtok_r(NULL, "/", &state)) {
        if (!strcmp(part, ".")) continue;
        int child = open_output_directory_at(fd, part);
        int saved = errno;
        close(fd);
        fd = child;
        errno = saved;
    }
    return fd;
}

static int open_output_parent(const char* path, const char** name) {
    char parent[PATH_MAX];
    if (!path || !safe_output_component(*name = get_last_path_component(path))) { errno = EINVAL; return -1; }
    size_t length = (size_t)(*name - path);
    if (length >= sizeof(parent)) { errno = ENAMETOOLONG; return -1; }
    memcpy(parent, path, length);
    parent[length] = '\0';
    return open_output_directory(length ? parent : ".");
}

int create_new_output_directory(const char* path) {
    const char* name;
    int parent = open_output_parent(path, &name);
    if (parent < 0) return -1;
    int fd = create_new_directory_at(parent, name);
    int saved = errno;
    close(parent);
    errno = saved;
    return fd;
}

static bool stat_metadata(const struct stat* st, LocalFileMetadata* metadata) {
    if (!metadata || (!S_ISREG(st->st_mode) && !S_ISDIR(st->st_mode))) return false;
    metadata->protection = (ProtectionFlags){.is_readable = !!(st->st_mode & S_IRUSR),
        .is_writable = !!(st->st_mode & S_IWUSR), .is_executable = !!(st->st_mode & S_IXUSR), .is_deletable = true};
    if (getenv("TEST_MODE")) {
        metadata->modification_time = get_current_amiga_time();
        return true;
    }
    struct tm tm;
    if (!localtime_r(&st->st_mtime, &tm)) return false;
    DateTime dt = {.year = tm.tm_year + 1900, .month = tm.tm_mon + 1, .day = tm.tm_mday,
        .hour = tm.tm_hour, .minute = tm.tm_min, .second = tm.tm_sec, .millisecond = st->st_mtim.tv_nsec / 1000000};
    return datetime_to_amiga_time(&dt, &metadata->modification_time);
}

bool get_fd_metadata(int fd, LocalFileMetadata* metadata) {
    struct stat st;
    return fstat(fd, &st) == 0 && stat_metadata(&st, metadata);
}

bool get_local_file_metadata(const char* path, LocalFileMetadata* metadata) {
    struct stat st;
    return path && lstat(path, &st) == 0 && stat_metadata(&st, metadata);
}

bool set_output_metadata(int fd, const LocalFileMetadata* metadata) {
    if (!metadata) return false;
    AmigaTime stamp = metadata->modification_time;
    if (stamp.days > INT_MAX - 1 || stamp.mins >= 1440 || stamp.ticks >= 3000) return false;
    struct tm tm = {.tm_year = 78, .tm_mday = 1 + (int)stamp.days, .tm_hour = stamp.mins / 60,
        .tm_min = stamp.mins % 60, .tm_sec = stamp.ticks / 50, .tm_isdst = -1};
    struct timespec times[2] = {{.tv_nsec = UTIME_OMIT}, {.tv_sec = mktime(&tm), .tv_nsec = (stamp.ticks % 50) * 20000000L}};
    struct stat st;
    if (times[1].tv_sec == (time_t)-1 || futimens(fd, times) != 0 || fstat(fd, &st) != 0) return false;
    return metadata->protection.is_writable || fchmod(fd, st.st_mode & ~(S_IWUSR | S_IWGRP | S_IWOTH)) == 0;
}

int write_new_file_at(int dir_fd, const char* name, mem_buffer_t buffer, const LocalFileMetadata* metadata) {
    if (!safe_output_component(name) || (buffer.size && !buffer.data)) { errno = EINVAL; return FN_FAIL; }
    int fd = openat(dir_fd, name, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0) return FN_FAIL;
    size_t written = 0;
    while (written < buffer.size) {
        ssize_t n = write(fd, buffer.data + written, buffer.size - written);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        written += (size_t)n;
    }
    bool ok = written == buffer.size && (!metadata || set_output_metadata(fd, metadata));
    if (close(fd) != 0) ok = false;
    /* Do not unlink by name on failure: it might no longer identify our inode. */
    return ok ? FN_OK : FN_FAIL;
}

int write_data_to_file(const char* path, mem_buffer_t buffer) {
    const char* name;
    int parent = open_output_parent(path, &name);
    int result = parent < 0 ? FN_FAIL : write_new_file_at(parent, name, buffer, NULL);
    if (result != FN_OK) log_message(LOG_ERROR, "Unable to create new output file: %s (%s)\n", path ? path : "", strerror(errno));
    if (parent >= 0) close(parent);
    return result;
}

bool is_raw_adf_path(const char* path) {
    const char* extension = path && path[0] != '-' ? get_file_extension(path) : NULL;
    return extension && strcasecmp(extension, ".adf") == 0;
}

ADF_File* load_raw_image(const char* path) {
    if (!is_raw_adf_path(path)) {
        fprintf(stderr, "Expected a raw .adf file.\n");
        return NULL;
    }
    int fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) { perror(path); return NULL; }
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) ||
        (st.st_size != NUM_SECTORS * SECTOR_SIZE && st.st_size != NUM_SECTORS_HD * SECTOR_SIZE)) {
        fprintf(stderr, "%s: expected a standard DD or HD raw ADF\n", path);
        close(fd);
        return NULL;
    }
    FILE* stream = fdopen(fd, "rb");
    if (!stream) { perror(path); close(fd); return NULL; }
    ADF_File* image = NULL;
    mem_buffer_t bytes = mem_buffer_alloc((size_t)st.st_size);
    if (bytes.data && fread(bytes.data, 1, bytes.capacity, stream) == bytes.capacity &&
        !is_extended_adf(bytes.data) && fgetc(stream) == EOF && !ferror(stream)) {
        bytes.size = bytes.capacity;
        image = adf_create_from_buffer(bytes, (char*)path);
    }
    if (!image) fprintf(stderr, "%s: cannot read a raw ADF\n", path);
    mem_buffer_free(&bytes);
    fclose(stream);
    return image;
}

/* Write and flush a newly-created file before making it the input image. */
static int finish_image_file(int fd, const uint8_t* data, size_t size, mode_t mode) {
    size_t written = 0;
    while (written < size) {
        ssize_t n = write(fd, data + written, size - written);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) {
            int error = n < 0 ? errno : EIO;
            close(fd);
            errno = error;
            return -1;
        }
        written += (size_t)n;
    }
    if (fchmod(fd, mode & 0777) < 0 || fsync(fd) < 0) {
        int error = errno;
        close(fd);
        errno = error;
        return -1;
    }
    return close(fd);
}

static bool matches_loaded_image(int fd, const ADF_File* image) {
    uint8_t buffer[32768];
    size_t pos = 0;
    while (pos < image->filesize) {
        size_t count = image->filesize - pos;
        if (count > sizeof(buffer)) count = sizeof(buffer);
        ssize_t n = read(fd, buffer, count);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) return false;
        if (!n || memcmp(buffer, image->original_data + pos, (size_t)n) != 0) {
            errno = ESTALE;
            return false;
        }
        pos += (size_t)n;
    }
    return true;
}

int replace_raw_image(const ADF_File* image, bool backup) {
    if (!image || !image->data || !image->original_data || image->is_extended || image->is_converted ||
        !is_raw_adf_path(image->filename) || (image->filesize != NUM_SECTORS * SECTOR_SIZE &&
        image->filesize != NUM_SECTORS_HD * SECTOR_SIZE)) return FN_FAIL;

    char* path = strdup(image->filename);
    if (!path) return FN_FAIL;
    char* leaf = strrchr(path, '/');
    const char* parent = ".";
    if (leaf) {
        *leaf++ = '\0';
        parent = path[0] ? path : "/";
    } else leaf = path;

    int dir = open(parent, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    int src = -1, result = FN_FAIL;
    char temp[64] = "", numbered[NAME_MAX + 1];
    bool own_temp = false;
    struct stat original, current;
    if (dir < 0 || (src = openat(dir, leaf, O_RDWR | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC)) < 0 ||
        flock(src, LOCK_EX | LOCK_NB) < 0 || fstat(src, &original) < 0) goto done;
    if (!S_ISREG(original.st_mode) || original.st_size != (off_t)image->filesize) { errno = ESTALE; goto done; }
    if (!matches_loaded_image(src, image)) goto done;

    int fd;
    for (unsigned n = 0;; ++n) {
        snprintf(temp, sizeof(temp), ".as-save-%ld-%u.tmp", (long)getpid(), n);
        fd = openat(dir, temp, O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0600);
        if (fd >= 0) break;
        if (errno != EEXIST || n == UINT_MAX) goto done;
    }
    own_temp = true;
    if (finish_image_file(fd, image->data, image->filesize, original.st_mode) < 0) goto done;

    if (backup) {
        size_t stem = (size_t)(strrchr(leaf, '.') - leaf);
        for (unsigned n = 1;; ++n) {
            int len = snprintf(numbered, sizeof(numbered), "%.*s__%u.adf", (int)stem, leaf, n);
            if (len < 0 || (size_t)len >= sizeof(numbered)) { errno = ENAMETOOLONG; goto done; }
            fd = openat(dir, numbered, O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0600);
            if (fd >= 0) break;
            if (errno != EEXIST || n == UINT_MAX) goto done;
        }
        if (finish_image_file(fd, image->original_data, image->filesize, original.st_mode) < 0) {
            int error = errno;
            unlinkat(dir, numbered, 0);
            errno = error;
            goto done;
        }
        if (show_verbose_messages) printf("Backup copy created: %s\n", numbered);
    }

    if (fstatat(dir, leaf, &current, AT_SYMLINK_NOFOLLOW) < 0) goto done;
    if (current.st_dev != original.st_dev || current.st_ino != original.st_ino ||
        current.st_size != original.st_size || current.st_mtim.tv_sec != original.st_mtim.tv_sec ||
        current.st_mtim.tv_nsec != original.st_mtim.tv_nsec) { errno = ESTALE; goto done; }
    if (renameat(dir, temp, dir, leaf) < 0) goto done;
    own_temp = false;
    result = FN_OK;

done:
    if (result != FN_OK) fprintf(stderr, "Cannot replace %s: %s\n", image->filename, strerror(errno));
    if (own_temp) unlinkat(dir, temp, 0);
    if (src >= 0) close(src);
    if (dir >= 0) close(dir);
    free(path);
    return result;
}

int save_new_image(const char* path, const ADF_File* image) {
    if (!is_raw_adf_path(path) || !image || !image->data || image->is_extended ||
        (image->filesize != NUM_SECTORS * SECTOR_SIZE && image->filesize != NUM_SECTORS_HD * SECTOR_SIZE)) {
        fprintf(stderr, "Expected a new raw DD or HD .adf file.\n");
        return FN_FAIL;
    }
    FILE* stream = fopen(path, "wbx");
    if (!stream) { perror(path); return FN_FAIL; }
    bool written = fwrite(image->data, 1, image->filesize, stream) == image->filesize;
    if (fclose(stream) != 0 || !written) {
        fprintf(stderr, "%s: failed to write complete image\n", path);
        unlink(path);
        return FN_FAIL;
    }
    return FN_OK;
}
#endif
