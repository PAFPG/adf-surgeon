#ifndef FILE_DATABASE_H
#define FILE_DATABASE_H

#include <stddef.h>
#include <stdint.h>

#include "adf_operations.h"

#define FILE_ID_NAME_MAX 108
#define FILE_ID_SOURCE_MAX 256
#define FILE_ID_DESCRIPTION_MAX 256

typedef struct
{
    uint32_t crc32;
    char     name[FILE_ID_NAME_MAX];
    char     path[MAX_PATH_LENGTH + 1];
    char     source[FILE_ID_SOURCE_MAX];
    char     description[FILE_ID_DESCRIPTION_MAX];
} FileIdentification;

typedef struct
{
    size_t matched;
    size_t added;
    size_t duplicates;
    int    read_errors;
} FileDatabaseAddResult;

const FileIdentification* file_database_lookup(uint32_t crc32);
size_t                    file_database_entry_count(void);
void                      file_database_cleanup(void);

int file_database_add_from_adf(const ADF_File* adf, const char* path_pattern,
                               FileDatabaseAddResult* result);
int file_database_save(const char* new_path);

#endif
