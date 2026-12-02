#include "dir_traversal.h"

#include <ctype.h>  // Include for tolower function
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __linux__
#include <errno.h>
#include <fnmatch.h>
#else
#include <io.h>
#include <windows.h>
#endif

#include "common.h"
#include "utils.h"
#include "globals.h"
#include "constants.h"
#include "entities/vector.h"

// Allowed file extensions
string_vector_t global_allowed_extensions;

// Helper to check if file has allowed extension
int has_allowed_extension(const char *filename, string_vector_t *allowed_extensions) {
    if (!filename || !allowed_extensions) return 0;

    if (string_vector_contains_ci(allowed_extensions, "*")) return 1;

    const char *dot = strrchr(filename, '.');
    if (!dot) return 0;  // No extension found

    return string_vector_contains_ci(allowed_extensions, dot);
}

#ifndef __linux__
// Helper function to normalize path separators and avoid double backslashes
void normalize_path(char *path) {
    char *src = path;
    char *dst = path;
    char  prev = '\0';

    while (*src) {
        if (*src == '/' || *src == '\\') {
            if (prev != '\\') {  // Only add backslash if previous wasn't already one
                *dst++ = '\\';
            }
            prev = '\\';
        } else {
            *dst++ = *src;
            prev = *src;
        }
        src++;
    }
    *dst = '\0';
}

void parse_path(const char *input_path, char **directory, char **file) {
    if (!input_path || strlen(input_path) == 0 || strcmp(input_path, ".") == 0) {
        *directory = strdup(".");
        *file = strdup("*");
        return;
    }

    // Make a copy to work with (without trailing slashes)
    size_t len = strlen(input_path);
    char  *path_copy = (char *)malloc(len + 1);
    strcpy(path_copy, input_path);

    // Remove trailing slashes
    while (len > 0 && (path_copy[len - 1] == '\\' || path_copy[len - 1] == '/')) {
        path_copy[len - 1] = '\0';
        --len;
    }

    // If path is now empty after removing slashes, it was just slashes
    if (len == 0) {
        *directory = strdup(".");
        *file = strdup("*");
        free(path_copy);
        return;
    }

    // Check if the path exists and what type it is
    DWORD attributes = GetFileAttributesA(path_copy);

    if (attributes != INVALID_FILE_ATTRIBUTES) {
        // Path exists - check if it's a directory
        if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
            // It's a directory
            *directory = strdup(path_copy);
            *file = strdup("*");
        } else {
            // It's a file - split it
            const char *last_slash = NULL;
            for (size_t i = 0; i < len; ++i) {
                if (path_copy[i] == '\\' || path_copy[i] == '/') {
                    last_slash = path_copy + i;
                }
            }

            if (last_slash) {
                size_t dir_len = last_slash - path_copy;
                if (dir_len == 0) {
                    *directory = strdup("\\");
                } else {
                    *directory = (char *)malloc(dir_len + 1);
                    strncpy(*directory, path_copy, dir_len);
                    (*directory)[dir_len] = '\0';
                }
                *file = strdup(last_slash + 1);
            } else {
                *directory = strdup(".");
                *file = strdup(path_copy);
            }
        }
    } else {
        // Path doesn't exist - use heuristics
        const char *last_slash = NULL;
        for (size_t i = 0; i < len; ++i) {
            if (path_copy[i] == '\\' || path_copy[i] == '/') {
                last_slash = path_copy + i;
            }
        }

        if (last_slash) {
            // There's a slash, so split the path
            size_t dir_len = last_slash - path_copy;

            if (dir_len == 0) {
                *directory = strdup("\\");
            } else {
                *directory = (char *)malloc(dir_len + 1);
                strncpy(*directory, path_copy, dir_len);
                (*directory)[dir_len] = '\0';
            }

            const char *file_part = last_slash + 1;

            // Check if the file part has an extension
            const char *dot = strrchr(file_part, '.');
            if (dot && dot != file_part) {
                // Has extension, likely a file
                *file = strdup(file_part);
            } else {
                // No extension, could be directory - check if parent directory exists
                DWORD parent_attrs = GetFileAttributesA(*directory);
                if (parent_attrs != INVALID_FILE_ATTRIBUTES && (parent_attrs & FILE_ATTRIBUTE_DIRECTORY)) {
                    // Parent exists and is directory, so this is likely a file without extension
                    *file = strdup(file_part);
                } else {
                    // Treat as directory
                    free(*directory);
                    *directory = strdup(path_copy);
                    *file = strdup("*");
                }
            }
        } else {
            // No slash found - check if it has extension
            const char *dot = strrchr(path_copy, '.');
            if (dot && dot != path_copy) {
                // Has extension, treat as file in current directory
                *directory = strdup(".");
                *file = strdup(path_copy);
            } else {
                // No extension, treat as directory
                *directory = strdup(path_copy);
                *file = strdup("*");
            }
        }
    }

    free(path_copy);
}

int init_iterator(FileIterator *iter, const char *path, int recursive, string_vector_t *allowed_extensions) {
    char *directory = NULL;
    char *file = NULL;

    if (!allowed_extensions) {
        initialize_allowed_archive_extensions(&global_allowed_extensions);
        if (!is_extension_denied(".adf")) string_vector_push(&global_allowed_extensions, ".adf");
        if (!is_extension_denied(".eadf")) string_vector_push(&global_allowed_extensions, ".eadf");
    }

    iter->allowed_extensions = allowed_extensions != NULL ? allowed_extensions : &global_allowed_extensions;

    iter->head = (FileNode *)malloc(sizeof(FileNode));
    if (iter->head == NULL) {
        return 0;
    }

    parse_path(path, &directory, &file);

    if (debug) {
        // printf("Initializing iterator for path: %s, file: %s, recursive: %d\n", directory, file, recursive);
    }

    if (directory == NULL || file == NULL) {
        free(iter->head);
        iter->head = NULL;
        return 0;
    }

    snprintf(iter->head->path, sizeof(iter->head->path), "%s", directory);
    normalize_path(iter->head->path);
    iter->head->next = NULL;
    iter->tail = iter->head;
    iter->recursive = recursive;
    iter->directory = directory;
    iter->filename_pattern = file;
    iter->handle = -1;
    return 1;
}

int get_next_item(FileIterator *iter, char *filePath, char *fileName, int *isDirectory) {
    while (iter->head != NULL) {
        if (iter->handle == -1) {
            char searchPath[MAX_PATH_LENGTH];
            snprintf(searchPath, sizeof(searchPath), "%s\\%s", iter->head->path, iter->filename_pattern);
            normalize_path(searchPath);
            if (debug) {
                // printf("Using search path: %s\n", searchPath);
            }
            if ((iter->handle = _findfirst(searchPath, &(iter->fileData))) == -1L) {
                FileNode *temp = iter->head;
                iter->head = iter->head->next;
                free(temp);
                continue;
            }
        } else {
            if (_findnext(iter->handle, &(iter->fileData)) != 0) {
                _findclose(iter->handle);
                iter->handle = -1;
                FileNode *temp = iter->head;
                iter->head = iter->head->next;
                free(temp);
                continue;
            }
        }

        if (strcmp(iter->fileData.name, ".") != 0 && strcmp(iter->fileData.name, "..") != 0) {
            // Set full path to file or directory
            snprintf(filePath, 256, "%s\\%s", iter->head->path, iter->fileData.name);
            normalize_path(filePath);

            // Set file/directory name
            strcpy(fileName, iter->fileData.name);

            // Set directory flag
            *isDirectory = (iter->fileData.attrib & _A_SUBDIR) ? 1 : 0;

            // If it's a directory and we're doing recursive traversal, add to queue
            if (iter->recursive && *isDirectory) {
                FileNode *newNode = (FileNode *)malloc(sizeof(FileNode));
                if (newNode == NULL) {
                    fprintf(stderr, "Memory allocation failed\n");
                    return 0;
                }
                snprintf(newNode->path, sizeof(newNode->path), "%s\\%s", iter->head->path, iter->fileData.name);
                normalize_path(newNode->path);
                newNode->next = NULL;
                iter->tail->next = newNode;
                iter->tail = newNode;

                // Return the directory
                return 1;
            } else if (!*isDirectory) {
                const char *dot = strrchr(iter->fileData.name, '.');
                if (scan_all_files && !is_extension_denied(dot)) {
                    return 1;
                }
                if (iter->allowed_extensions && has_allowed_extension(iter->fileData.name, iter->allowed_extensions)) {
                    return 1;
                }
            } else {
                // It's a directory but we're not doing recursive traversal
                return 1;
            }
        }
    }
    return 0;
}

#else
static int enqueue_directory(FileIterator *iter, const char *path) {
    if (strlen(path) >= sizeof(((FileNode *)0)->path)) return 0;
    FileNode *node = malloc(sizeof(*node));
    if (!node) return 0;
    strcpy(node->path, path);
    node->next = NULL;
    if (iter->tail) iter->tail->next = node;
    else iter->head = node;
    iter->tail = node;
    return 1;
}

int init_iterator(FileIterator *iter, const char *path, int recursive, string_vector_t *allowed_extensions) {
    struct stat st;
    memset(iter, 0, sizeof(*iter));
    if (!path || !*path || strlen(path) >= _MAX_PATH) return 0;

    int exists = lstat(path, &st) == 0;
    if (exists && S_ISDIR(st.st_mode)) {
        iter->directory = strdup(path);
        iter->filename_pattern = strdup("*");
    } else {
        const char *slash = strrchr(path, '/');
        const char *name = slash ? slash + 1 : path;
        if ((exists && !S_ISREG(st.st_mode)) || (!exists && !strpbrk(name, "*?["))) return 0;
        iter->literal_name = exists;
        iter->directory = slash ? strndup(path, slash == path ? 1 : (size_t)(slash - path)) : strdup(".");
        iter->filename_pattern = strdup(name);
    }
    if (!iter->directory || !iter->filename_pattern || !enqueue_directory(iter, iter->directory) ||
        !(iter->stream = opendir(iter->directory))) {
        free_iterator(iter);
        return 0;
    }
    iter->recursive = recursive && !iter->literal_name;
    iter->allowed_extensions = allowed_extensions;
    return 1;
}

int get_next_item(FileIterator *iter, char *filePath, char *fileName, int *isDirectory) {
    while (iter->head && !iter->error) {
        if (!iter->stream && !(iter->stream = opendir(iter->head->path))) {
            iter->error = errno;
            break;
        }
        errno = 0;
        struct dirent *entry = readdir(iter->stream);
        if (!entry) {
            iter->error = errno;
            closedir(iter->stream);
            iter->stream = NULL;
            FileNode *done = iter->head;
            iter->head = done->next;
            if (!iter->head) iter->tail = NULL;
            free(done);
            continue;
        }
        const char *name = entry->d_name;
        if (!strcmp(name, ".") || !strcmp(name, "..")) continue;
        const char *base = iter->head->path;
        int n = snprintf(filePath, _MAX_PATH, "%s%s%s", base, base[strlen(base)-1] == '/' ? "" : "/", name);
        if (n < 0 || n >= _MAX_PATH) { iter->error = ENAMETOOLONG; break; }
        if (lstat(filePath, &iter->metadata) != 0) { iter->error = errno; break; }
        *isDirectory = S_ISDIR(iter->metadata.st_mode);
        if (*isDirectory && iter->recursive && !enqueue_directory(iter, filePath)) {
            iter->error = ENOMEM;
            break;
        }
        if (iter->literal_name ? strcmp(name, iter->filename_pattern) : fnmatch(iter->filename_pattern, name, FNM_NOESCAPE)) continue;
        if (!*isDirectory) {
            if (!S_ISREG(iter->metadata.st_mode)) continue;
            if (iter->allowed_extensions && !has_allowed_extension(name, iter->allowed_extensions)) continue;
            if (!iter->allowed_extensions && !scan_all_files && !is_container_extension_allowed(strrchr(name, '.'))) continue;
        }
        strcpy(fileName, name);
        return 1;
    }
    return 0;
}
#endif

int get_next_file(FileIterator *iter, char *filePath, char *fileName) {
    char tempFileName[_MAX_PATH];
    int  isDirectory;

    while (get_next_item(iter, filePath, tempFileName, &isDirectory)) {
        if (!isDirectory) {
            strcpy(fileName, tempFileName);
            return 1;
        }
    }
    return 0;
}

int get_next_file_with_size(FileIterator *iter, char *filePath, char *fileName, size_t *fileSize) {
    char tempFileName[_MAX_PATH];
    int  isDirectory;

    while (get_next_item(iter, filePath, tempFileName, &isDirectory)) {
        if (!isDirectory) {
            strcpy(fileName, tempFileName);
#ifdef __linux__
            *fileSize = (size_t)iter->metadata.st_size;
#else
            *fileSize = (size_t)iter->fileData.size;
#endif
            return 1;
        }
    }
    return 0;
}

int get_next_file_with_size_and_date(FileIterator *iter, char *filePath, char *fileName, size_t *fileSize, char *dateTime) {
    char tempFileName[_MAX_PATH];
    int  isDirectory;

    while (get_next_item(iter, filePath, tempFileName, &isDirectory)) {
        if (!isDirectory) {
            strcpy(fileName, tempFileName);
#ifdef __linux__
            *fileSize = (size_t)iter->metadata.st_size;
            sprintf(dateTime, "%lld", (long long)iter->metadata.st_mtime);
#else
            *fileSize = (size_t)iter->fileData.size;
            sprintf(dateTime, "%lld", (long long)iter->fileData.time_write);
#endif

            return 1;
        }
    }
    return 0;
}

void free_iterator(FileIterator *iter) {
    if (iter->directory) {
        free(iter->directory);
    }
    if (iter->filename_pattern) {
        free(iter->filename_pattern);
    }
    while (iter->head != NULL) {
        FileNode *temp = iter->head;
        iter->head = iter->head->next;
        free(temp);
    }
    if (iter->allowed_extensions == &global_allowed_extensions) {
        string_vector_cleanup(&global_allowed_extensions);
    }
#ifdef __linux__
    if (iter->stream) closedir(iter->stream);
    memset(iter, 0, sizeof(*iter));
#endif
}