#ifndef DIR_TRAVERSAL_H
#define DIR_TRAVERSAL_H

#ifdef __linux__
#include <dirent.h>
#include <sys/stat.h>
#else
#include <io.h>
#endif
#include <stdlib.h>
#include "entities/vector.h"

typedef struct FileNode
{
    char             path[_MAX_PATH];
    struct FileNode *next;
} FileNode;

typedef struct
{
    FileNode          *head;
    FileNode          *tail;
#ifdef __linux__
    DIR               *stream;
    struct stat        metadata;
    int                literal_name;
    int                error;
#else
    struct _finddata_t fileData;
    intptr_t           handle;
#endif
    int                recursive;
    char              *directory;
    char              *filename_pattern;
    string_vector_t   *allowed_extensions;  // Array of allowed file extensions
} FileIterator;

int  init_iterator(FileIterator *iter, const char *path, int recursive, string_vector_t *allowed_extensions);
int  get_next_file(FileIterator *iter, char *filePath, char *fileName);
int  get_next_file_with_size(FileIterator *iter, char *filePath, char *fileName, size_t *fileSize);
int  get_next_file_with_size_and_date(FileIterator *iter, char *filePath, char *fileName, size_t *fileSize, char *dateTime);
int  get_next_item(FileIterator *iter, char *filePath, char *fileName, int *isDirectory);
void free_iterator(FileIterator *iter);

#endif  // DIR_TRAVERSAL_H