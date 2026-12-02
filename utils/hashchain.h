#ifndef HASHCHAIN_H
#define HASHCHAIN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../entities/directory_entry.h"

typedef struct ADF_File ADF_File;

typedef struct
{
    const DirectoryEntry* entry;
    int                   bucket;
    bool                  is_collision;
} HashChainNode;

typedef struct
{
    HashChainNode* array;
    size_t         size;
} HashChainPath;

typedef struct
{
    DirectoryEntries entries;
    HashChainPath*   paths;
    size_t           size;
    uint32_t         rootblock_sector;
} HashChainTree;

void HashChainTree_init(HashChainTree* tree);
void HashChainTree_free(HashChainTree* tree);
int  adf_get_hashchain(const ADF_File* adf, HashChainTree* tree);

#endif