#include "hashchain.h"

#include <stdlib.h>

#include "adf_operations.h"
#include "blocks.h"
#include "common.h"
#include "constants.h"
#include "logs.h"
#include "utils.h"

static const DirectoryEntry* find_hashchain_entry(const DirectoryEntries* entries, uint32_t header_key) {
    for (size_t index = 0; index < entries->size; ++index) {
        if (entries->array[index].header_key == header_key) {
            return &entries->array[index];
        }
    }
    return NULL;
}

static uint32_t get_hashchain_next(const ADF_File* adf, uint32_t sector) {
    int      sector_type = adf_categorize_sector(adf, sector);
    uint32_t next_sector = 0;

    if (sector_type == SECTOR_IS_DIR_HEADER) {
        DirectoryHeaderBlockN* directory = DirectoryHeaderBlock_new(adf, sector);
        if (directory != NULL) {
            next_sector = swap_uint32_endian(directory->hash_chain);
            free(directory);
        }
    } else if (sector_type == SECTOR_IS_FILE_HEADER) {
        FileHeaderBlockN* file = FileHeaderBlock_new(adf, sector);
        if (file != NULL) {
            next_sector = swap_uint32_endian(file->hash_chain);
            free(file);
        }
    } else if (sector_type == SECTOR_IS_DIR_HARDLINK || sector_type == SECTOR_IS_FILE_HARDLINK) {
        HardLink* link = Block_new_sector(sizeof(*link), adf, sector);
        next_sector = swap_uint32_endian(link->hash_chain);
        free(link);
    } else if (sector_type == SECTOR_IS_SOFTLINK) {
        SoftLink* link = Block_new_sector(sizeof(*link), adf, sector);
        next_sector = swap_uint32_endian(link->hash_chain);
        free(link);
    }

    return next_sector;
}

static int find_hashchain_bucket(const ADF_File* adf, uint32_t parent_sector, uint32_t entry_sector, bool* is_collision) {
    int                    parent_type = adf_categorize_sector(adf, parent_sector);
    RootBlock*             rootblock = NULL;
    DirectoryHeaderBlockN* directory = NULL;
    uint32_t*              hash_table = NULL;

    if (parent_type == SECTOR_IS_ROOTBLOCK) {
        rootblock = Block_new_sector(sizeof(*rootblock), adf, parent_sector);
        hash_table = rootblock->ht;
    } else if (parent_type == SECTOR_IS_DIR_HEADER) {
        directory = DirectoryHeaderBlock_new(adf, parent_sector);
        hash_table = directory->ht;
    }

    if (hash_table == NULL) {
        return -1;
    }

    for (size_t bucket = 0; bucket < HASH_TABLE_SIZE; ++bucket) {
        uint32_t current_sector = swap_uint32_endian(hash_table[bucket]);
        size_t   chain_length = 0;

        while (current_sector != 0 && current_sector < adf->num_sectors && chain_length < adf->num_sectors) {
            if (current_sector == entry_sector) {
                *is_collision = chain_length != 0;
                if (rootblock) free(rootblock);
                if (directory) free(directory);
                return (int)bucket;
            }
            current_sector = get_hashchain_next(adf, current_sector);
            ++chain_length;
        }
    }

    if (rootblock) free(rootblock);
    if (directory) free(directory);
    return -1;
}

static int hashchain_path_contains(const HashChainNode* path, size_t path_size, const DirectoryEntry* entry) {
    for (size_t index = 0; index < path_size; ++index) {
        if (path[index].entry == entry) {
            return 1;
        }
    }
    return 0;
}

void HashChainTree_init(HashChainTree* tree) {
    DirectoryEntries_init(&tree->entries);
    tree->paths = NULL;
    tree->size = 0;
    tree->rootblock_sector = 0;
}

void HashChainTree_free(HashChainTree* tree) {
    for (size_t index = 0; index < tree->size; ++index) {
        free(tree->paths[index].array);
    }
    free(tree->paths);
    tree->paths = NULL;
    tree->size = 0;
    DirectoryEntries_free(&tree->entries);
}

int adf_get_hashchain(const ADF_File* adf, HashChainTree* tree) {
    DirFlags       dir_flags = {0};
    HashChainNode* reverse_path = NULL;

    tree->rootblock_sector = (uint32_t)adf->rootblock_sector;
    adf_get_dir_light(adf, NULL, &tree->entries, &dir_flags);
    if (tree->entries.size == 0) {
        return FN_OK;
    }

    tree->paths = calloc(tree->entries.size, sizeof(*tree->paths));
    reverse_path = malloc((tree->entries.size + 1) * sizeof(*reverse_path));
    if (tree->paths == NULL || reverse_path == NULL) {
        free(reverse_path);
        HashChainTree_free(tree);
        log_message(LOG_ERROR, "Failed to allocate hash chain tree.\n");
        return FN_FAIL;
    }

    tree->size = tree->entries.size;
    for (size_t index = 0; index < tree->entries.size; ++index) {
        const DirectoryEntry* current = &tree->entries.array[index];
        size_t                path_size = 0;

        while (current != NULL && current->header_key != tree->rootblock_sector && path_size < tree->entries.size) {
            bool is_collision = false;
            if (hashchain_path_contains(reverse_path, path_size, current)) {
                break;
            }
            reverse_path[path_size].entry = current;
            reverse_path[path_size].bucket = find_hashchain_bucket(adf, current->parent, current->header_key, &is_collision);
            reverse_path[path_size].is_collision = is_collision;
            ++path_size;
            current = find_hashchain_entry(&tree->entries, current->parent);
        }

        tree->paths[index].array = malloc(path_size * sizeof(*tree->paths[index].array));
        if (path_size > 0 && tree->paths[index].array == NULL) {
            free(reverse_path);
            HashChainTree_free(tree);
            log_message(LOG_ERROR, "Failed to allocate hash chain path.\n");
            return FN_FAIL;
        }
        tree->paths[index].size = path_size;
        for (size_t path_index = 0; path_index < path_size; ++path_index) {
            tree->paths[index].array[path_index] = reverse_path[path_size - path_index - 1];
        }
    }

    free(reverse_path);
    return FN_OK;
}