#include "adf_sector_usage.h"

#include <stddef.h>
#include <stdlib.h>

#include "adf_links.h"
#include "adf_operations.h"
#include "blocks.h"
#include "common.h"
#include "constants.h"
#include "utils.h"

static void add_active_block(const ADF_File* adf, DirectoryEntries* entries, uint32_t sector) {
    if (adf_is_sector_num_valid_quiet(adf, sector, 2)) {
        vector_push_distinct(&entries->used_blocks, sector);
    }
}

static void collect_link_chain(const ADF_File* adf, DirectoryEntries* entries, uint32_t sector) {
    size_t count = 0;

    while (sector != 0 && count++ < adf->num_sectors && adf_is_sector_num_valid_quiet(adf, sector, 2)) {
        int      sector_type = adf_categorize_sector(adf, sector);
        uint32_t next_link = 0;

        add_active_block(adf, entries, sector);
        if (sector_type != SECTOR_IS_DIR_HARDLINK && sector_type != SECTOR_IS_FILE_HARDLINK &&
            sector_type != SECTOR_IS_SOFTLINK &&
            sector_type != SECTOR_IS_FILE_HEADER && sector_type != SECTOR_IS_DIR_HEADER) {
            break;
        }
        if (sector_type == SECTOR_IS_DIR_HARDLINK || sector_type == SECTOR_IS_FILE_HARDLINK) {
            HardLink* link = Block_new_sector(sizeof(HardLink), adf, sector);
            next_link = swap_uint32_endian(link->next_link);
            free(link);
        } else if (sector_type == SECTOR_IS_SOFTLINK) {
            SoftLink* link = Block_new_sector(sizeof(SoftLink), adf, sector);
            next_link = swap_uint32_endian(link->hash_chain);
            free(link);
        } else if (sector_type == SECTOR_IS_FILE_HEADER) {
            FileHeaderBlockN* header = FileHeaderBlock_new(adf, sector);
            if (header != NULL) {
                next_link = swap_uint32_endian(header->next_link);
                free(header);
            }
        } else {
            DirectoryHeaderBlockN* header = DirectoryHeaderBlock_new(adf, sector);
            if (header != NULL) {
                next_link = swap_uint32_endian(header->next_link);
                free(header);
            }
        }

        if (next_link == sector) {
            break;
        }
        sector = next_link;
    }
}

static void collect_directory_cache_chain(const ADF_File* adf, DirectoryEntries* entries, uint32_t sector) {
    size_t count = 0;

    while (sector != 0 && count++ < adf->num_sectors && adf_is_sector_num_valid_quiet(adf, sector, 2)) {
        if (adf_categorize_sector(adf, sector) != SECTOR_IS_DIRECTORY_CACHE) {
            break;
        }
        add_active_block(adf, entries, sector);
        DirectoryCacheBlock* cache = DirectoryCacheBlock_new(adf->data + sector * SECTOR_SIZE);
        if (!cache) {
            break;
        }
        uint32_t next_cache = swap_uint32_endian(cache->next_dirc);
        DirectoryCacheBlock_free(cache);
        if (next_cache == sector) {
            break;
        }
        sector = next_cache;
    }
}

static void collect_header_references(const ADF_File* adf, DirectoryEntries* entries, uint32_t sector) {
    if (!adf_is_sector_num_valid_quiet(adf, sector, 2)) {
        return;
    }

    int sector_type = adf_categorize_sector(adf, sector);

    add_active_block(adf, entries, sector);
    if (sector_type == SECTOR_IS_ROOTBLOCK) {
        RootBlock* root = Block_new_sector(sizeof(RootBlock), adf, sector);
        for (size_t i = 0; i < HASH_TABLE_SIZE; ++i) {
            uint32_t hash = swap_uint32_endian(root->ht[i]);
            if (adf_is_sector_num_valid_quiet(adf, hash, 2)) {
                collect_link_chain(adf, entries, hash);
            }
        }
        collect_directory_cache_chain(adf, entries, swap_uint32_endian(root->extension));
        free(root);
    } else if (sector_type == SECTOR_IS_DIR_HEADER) {
        DirectoryHeaderBlockN* header = DirectoryHeaderBlock_new(adf, sector);
        uint32_t               comment_block = swap_uint32_endian(header->comment_block);
        if (comment_block != 0) {
            add_active_block(adf, entries, comment_block);
        }
        collect_link_chain(adf, entries, swap_uint32_endian(header->next_link));
        collect_directory_cache_chain(adf, entries, swap_uint32_endian(header->extension));
        free(header);
    } else if (sector_type == SECTOR_IS_FILE_HEADER) {
        FileHeaderBlockN* header = FileHeaderBlock_new(adf, sector);
        uint32_t          comment_block = swap_uint32_endian(header->comment_block);
        if (comment_block != 0) {
            add_active_block(adf, entries, comment_block);
        }
        collect_link_chain(adf, entries, swap_uint32_endian(header->next_link));
        free(header);
    } else if (sector_type == SECTOR_IS_DIR_HARDLINK || sector_type == SECTOR_IS_FILE_HARDLINK) {
        HardLink* link = Block_new_sector(sizeof(HardLink), adf, sector);
        uint32_t  target_sector = swap_uint32_endian(link->real_entry);
        add_active_block(adf, entries, target_sector);
        if (adf_is_sector_num_valid_quiet(adf, target_sector, 2) &&
            adf_categorize_sector(adf, target_sector) == SECTOR_IS_FILE_HEADER) {
            vector_t file_ext_blocks;
            vector_init(&file_ext_blocks);
            adf_collect_data_blocks_keys(adf, target_sector, &entries->data_blocks, &file_ext_blocks);
            vector_add_array_distinct(&entries->used_blocks, &file_ext_blocks);
            vector_cleanup(&file_ext_blocks);
        }
        collect_link_chain(adf, entries, swap_uint32_endian(link->next_link));
        free(link);
    } else if (sector_type == SECTOR_IS_SOFTLINK) {
        SoftLink* link = Block_new_sector(sizeof(SoftLink), adf, sector);
        uint32_t  target_sector = 0;
        if (adf_resolve_link_target(adf, sector, &target_sector) == FN_OK) {
            add_active_block(adf, entries, target_sector);
            if (adf_is_sector_num_valid_quiet(adf, target_sector, 2) &&
                adf_categorize_sector(adf, target_sector) == SECTOR_IS_FILE_HEADER) {
                vector_t file_ext_blocks;
                vector_init(&file_ext_blocks);
                adf_collect_data_blocks_keys(adf, target_sector, &entries->data_blocks, &file_ext_blocks);
                vector_add_array_distinct(&entries->used_blocks, &file_ext_blocks);
                vector_cleanup(&file_ext_blocks);
            }
        }
        collect_link_chain(adf, entries, swap_uint32_endian(link->hash_chain));
        free(link);
    }
}

void adf_collect_active_blocks(const ADF_File* adf, const vector_t* active_headers, DirectoryEntries* entries) {
    if (!adf || !active_headers || !entries) {
        return;
    }

    if (adf_is_sector_num_valid_quiet(adf, (uint32_t)adf->rootblock_sector, 2)) {
        collect_header_references(adf, entries, (uint32_t)adf->rootblock_sector);
    }
    for (size_t i = 0; i < active_headers->size; ++i) {
        uint32_t sector = active_headers->data[i];
        if (!adf_is_sector_num_valid_quiet(adf, sector, 2)) {
            continue;
        }
        collect_header_references(adf, entries, sector);
        if (adf_categorize_sector(adf, sector) == SECTOR_IS_FILE_HEADER) {
            vector_t file_ext_blocks;
            vector_init(&file_ext_blocks);
            adf_collect_data_blocks_keys(adf, sector, &entries->data_blocks, &file_ext_blocks);
            vector_add_array_distinct(&entries->used_blocks, &file_ext_blocks);
            vector_cleanup(&file_ext_blocks);
        }
    }
}