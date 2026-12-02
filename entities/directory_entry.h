#ifndef DIRECTORY_ENTRY_H
#define DIRECTORY_ENTRY_H

#include <stdint.h>

#include "../utils/constants.h"
#include "../utils/version_parse.h"
#include "vector.h"

typedef enum
{
    DIRECTORY_ENTRY_LINK_NONE = 0,
    DIRECTORY_ENTRY_LINK_SOFT,
    DIRECTORY_ENTRY_LINK_FILE_HARD,
    DIRECTORY_ENTRY_LINK_DIR_HARD
} DirectoryEntryLinkType;

typedef struct
{
    char                   filename[MAX_LFN_NAME_LENGTH + 1];
    uint32_t               byte_size;
    uint32_t               header_key;
    uint32_t               parent;
    uint32_t               first_data;
    uint32_t               hash_chain;
    uint32_t               crc32;
    double                 entropy;
    char                   path[MAX_PATH_LENGTH + 1];
    char                   version[AMIGA_VERSION_NAME_MAX + AMIGA_VERSION_VALUE_MAX + AMIGA_VERSION_DATE_MAX + 4];
    char                   comment[MAX_COMMENT_LENGTH + 1];
    int                    is_dir;
    int                    is_deleted;
    char                   date[DATE_LENGTH + 1];
    char                   protection[PROTECTION_FLAGS_STRING_LENGTH + 1];
    uint32_t               amiga_days;
    uint32_t               amiga_mins;
    uint32_t               amiga_ticks;
    uint32_t               amiga_protection;
    uint32_t               sector;
    DirectoryEntryLinkType link_type;
    uint32_t               link_target_sector;
    char                   link_target[MAX_PATH_LENGTH + 1];
    int                    processed;
    vector_t               data_blocks;
    vector_t               extension_blocks;
} DirectoryEntry;

typedef struct
{
    DirectoryEntry* array;
    size_t          size;
    size_t          capacity;
    vector_t        used_blocks;
    vector_t        data_blocks;
} DirectoryEntries;

void            DirectoryEntries_init(DirectoryEntries* arr);
void            DirectoryEntries_add(DirectoryEntries* arr, DirectoryEntry* element);
int             DirectoryEntries_has_hash(DirectoryEntries* arr, uint32_t hash);
void            DirectoryEntries_free(DirectoryEntries* arr);
DirectoryEntry* DirectoryEntries_find_by_path(DirectoryEntries* arr, char* path);
DirectoryEntry* DirectoryEntries_find_by_sector(DirectoryEntries* arr, uint32_t sector);

#endif
