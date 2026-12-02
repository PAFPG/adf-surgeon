#include "common.h"

#include <stdio.h>
#include <string.h>

#include "import_file.h"
#ifdef __linux__
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "adf_operations.h"
#include "constants.h"
#include "logs.h"
#include "utils-file.h"

#ifdef __linux__
static FILE* import_file_stream(int fd, const ADF_File* adf, LocalFileMetadata* metadata) {
    struct stat st;
    if (fd < 0) return NULL;
    if (fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_size >= 0 &&
        (uint64_t)st.st_size <= adf->filesize && (!metadata || get_fd_metadata(fd, metadata))) {
        FILE* file = fdopen(fd, "rb");
        if (file) return file;
    }
    close(fd);
    return NULL;
}
#endif

FILE* open_import_file(const char* path, const ADF_File* adf, LocalFileMetadata* metadata) {
#ifdef __linux__
    return import_file_stream(open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC), adf, metadata);
#else
    if (get_file_size(path) > adf->filesize || (metadata && !get_local_file_metadata(path, metadata))) return NULL;
    return fopen(path, "rb");
#endif
}

static bool import_name_available(const ADF_File* adf, const char* path) {
    const char* name = get_last_path_component(path);
    if (!name[0] || strpbrk(name, "\\:") || !strcmp(name, ".") || !strcmp(name, "..") ||
        strlen(name) > (adf->is_lnfs ? MAX_LFN_NAME_LENGTH : MAX_NAME_LENGTH) || strlen(path) >= MAX_PATH_LENGTH) {
        log_message(LOG_ERROR, "Invalid Amiga filename: %s\n", path);
        return false;
    }
    DirectoryEntries entries;
    DirFlags flags = {0};
    DirectoryEntries_init(&entries);
    adf_get_dir_light(adf, NULL, &entries, &flags);
    char wanted[MAX_PATH_LENGTH], existing[MAX_PATH_LENGTH];
    str_to_upper(path, wanted, strlen(path), adf->is_intl);
    bool available = true;
    for (size_t i = 0; i < entries.size; ++i) {
        const char* entry = entries.array[i].path;
        if (strlen(entry) >= sizeof(existing)) continue;
        str_to_upper(entry, existing, strlen(entry), adf->is_intl);
        if (strcmp(existing, wanted) == 0) {
            log_message(LOG_ERROR, "Destination already exists: %s\n", path);
            available = false;
            break;
        }
    }
    DirectoryEntries_free(&entries);
    return available;
}

int import_stream_to_adf(ADF_File* adf, FILE* file, const char* amiga_file_path, const LocalFileMetadata* metadata, uint32_t parent) {
    vector_t excluded_sectors;
    vector_t preferred_sectors;
    int      result;

    if (!adf || !file || !amiga_file_path || !metadata) {
        return FN_FAIL;
    }

    if (!adf->bitmap_block || !import_name_available(adf, amiga_file_path)) return FN_FAIL;

    vector_init(&excluded_sectors);
    vector_init(&preferred_sectors);
    result = adf_write_file(adf, (char*)amiga_file_path, file, metadata, -1, parent, &excluded_sectors, &preferred_sectors, false);
    vector_cleanup(&excluded_sectors);
    vector_cleanup(&preferred_sectors);
    return result;
}

int import_file_to_adf(ADF_File* adf, const char* source_file, const char* amiga_file_path, uint32_t parent) {
    FILE*             input_file = NULL;
    LocalFileMetadata metadata;
    int               result = FN_FAIL;

    if (!source_file || !amiga_file_path) {
        return FN_FAIL;
    }

    input_file = open_import_file(source_file, adf, &metadata);
    if (!input_file) {
        log_message(LOG_ERROR, "Unable to import: %s\n", source_file);
        goto cleanup;
    }

    result = import_stream_to_adf(adf, input_file, amiga_file_path, &metadata, parent);

cleanup:
    if (input_file) fclose(input_file);
    return result;
}

#ifdef __linux__
int import_directory_fd(ADF_File* adf, int directory_fd, const char* amiga_directory, uint32_t parent,
                        size_t* directories, size_t* files) {
    // fdopendir takes ownership on success. Never reopen children by a joined host path.
    DIR* dir = fdopendir(directory_fd);
    if (!dir) { close(directory_fd); return FN_FAIL; }
    int result = FN_FAIL;
    for (;;) {
        errno = 0;
        struct dirent* item = readdir(dir);
        if (!item) { result = errno == 0 ? FN_OK : FN_FAIL; break; }
        const char* name = item->d_name;
        if (!strcmp(name, ".") || !strcmp(name, "..")) continue;
        char path[MAX_PATH_LENGTH];
        int length = snprintf(path, sizeof(path), "%s%s%s", amiga_directory, *amiga_directory ? "/" : "", name);
        struct stat st;
        if (length < 0 || (size_t)length >= sizeof(path) || fstatat(directory_fd, name, &st, AT_SYMLINK_NOFOLLOW)) break;
        if (S_ISDIR(st.st_mode)) {
            if (!import_name_available(adf, path) || adf_mkdir(adf, path, -1) != FN_OK) break;
            int sector = adf_find_file_or_dir_header_block(adf, path);
            if (sector == FN_FAIL) break;
            int child = openat(directory_fd, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            if (child < 0 || import_directory_fd(adf, child, path, sector, directories, files) != FN_OK) break;
            ++*directories;
        } else if (S_ISREG(st.st_mode)) {
            LocalFileMetadata metadata;
            int fd = openat(directory_fd, name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
            FILE* file = import_file_stream(fd, adf, &metadata);
            if (!file) break;
            int imported = import_stream_to_adf(adf, file, path, &metadata, parent);
            fclose(file);
            if (imported != FN_OK) break;
            ++*files;
        } else {
            log_message(LOG_ERROR, "Not a regular file or directory: %s\n", path);
            break;
        }
    }
    if (closedir(dir)) result = FN_FAIL;
    return result;
}
#endif
