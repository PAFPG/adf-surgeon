#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "adf_filesystem_integrity.h"
#include "adf_integrity.h"
#include "adf_issues.h"
#include "adf_repair.h"
#include "blocks.h"
#include "bootblocks.h"
#include "common.h"
#include "constants.h"
#include "utils.h"

typedef struct
{
    int      present;
    int      is_dir;
    uint32_t parent;
    uint8_t  hash_index;
} RepairHeader;

static uint32_t read_be(const uint8_t* data) {
    return swap_uint32_ptr_endian(data);
}

static void write_be(uint8_t* data, uint32_t value) {
    uint32_t encoded = swap_uint32_endian(value);
    memcpy(data, &encoded, sizeof(encoded));
}

static uint8_t text_length_until_null(const uint8_t* text, size_t max_length) {
    size_t length = 0;
    while (length < max_length && text[length] != 0) {
        length++;
    }
    return (uint8_t)length;
}

static void normalize_text_length(uint8_t* data, size_t length_offset,
                                  size_t text_offset, size_t max_length) {
    data[length_offset] = text_length_until_null(data + text_offset, max_length);
}

static void normalize_root_metadata(RootBlock* root) {
    root->header_key = 0;
    root->high_seq = 0;
    root->ht_size = swap_uint32_endian(HASH_TABLE_SIZE);
    root->first_data = 0;
    root->UNUSED1 = 0;
    root->UNUSED2 = 0;
    root->UNUSED3 = 0;
    root->next_hash = 0;
    root->parent_dir = 0;
}

static void normalize_directory_metadata(uint8_t* data) {
    memset(data + offsetof(DirectoryHeaderBlock, UNUSED1), 0,
           sizeof(((DirectoryHeaderBlock*)0)->UNUSED1));
    memset(data + offsetof(DirectoryHeaderBlock, UNUSED2), 0,
           sizeof(((DirectoryHeaderBlock*)0)->UNUSED2));
    memset(data + offsetof(DirectoryHeaderBlock, UNUSED3), 0,
           sizeof(((DirectoryHeaderBlock*)0)->UNUSED3));
    memset(data + offsetof(DirectoryHeaderBlock, UNUSED4), 0,
           sizeof(((DirectoryHeaderBlock*)0)->UNUSED4));
    memset(data + offsetof(DirectoryHeaderBlock, UNUSED5), 0,
           sizeof(((DirectoryHeaderBlock*)0)->UNUSED5));
    memset(data + offsetof(DirectoryHeaderBlock, UNUSED6), 0,
           sizeof(((DirectoryHeaderBlock*)0)->UNUSED6));
}

static void normalize_file_metadata(uint8_t* data) {
    write_be(data + offsetof(FileHeaderBlock, data_size), 0);
    memset(data + offsetof(FileHeaderBlock, UNUSED1), 0,
           sizeof(((FileHeaderBlock*)0)->UNUSED1));
    memset(data + offsetof(FileHeaderBlock, UNUSED2), 0,
           sizeof(((FileHeaderBlock*)0)->UNUSED2));
    memset(data + offsetof(FileHeaderBlock, UNUSED3), 0,
           sizeof(((FileHeaderBlock*)0)->UNUSED3));
    write_be(data + offsetof(FileHeaderBlock, UNUSED4), 0);
    write_be(data + offsetof(FileHeaderBlock, real_entry), 0);
    memset(data + offsetof(FileHeaderBlock, UNUSED5), 0,
           sizeof(((FileHeaderBlock*)0)->UNUSED5));
}

static void normalize_data_table(uint8_t* data, size_t high_seq_offset,
                                 size_t data_blocks_offset) {
    size_t write_index = HASH_TABLE_SIZE;

    for (size_t index = HASH_TABLE_SIZE; index > 0; --index) {
        size_t   current_index = index - 1;
        uint32_t sector = read_be(data + data_blocks_offset + current_index * sizeof(uint32_t));
        if (sector != 0) {
            --write_index;
            if (write_index != current_index) {
                write_be(data + data_blocks_offset + write_index * sizeof(uint32_t), sector);
            }
        }
    }

    memset(data + data_blocks_offset, 0, write_index * sizeof(uint32_t));
    uint32_t high_seq = (uint32_t)(HASH_TABLE_SIZE - write_index);
    if (read_be(data + high_seq_offset) != high_seq) {
        write_be(data + high_seq_offset, high_seq);
    }
}

static void normalize_file_extension_metadata(uint8_t* data) {
    memset(data + offsetof(FileExtensionBlock, UNUSED1), 0,
           sizeof(((FileExtensionBlock*)0)->UNUSED1));
    memset(data + offsetof(FileExtensionBlock, UNUSED2), 0,
           sizeof(((FileExtensionBlock*)0)->UNUSED2));
    memset(data + offsetof(FileExtensionBlock, info), 0,
           sizeof(((FileExtensionBlock*)0)->info));
    memset(data + offsetof(FileExtensionBlock, UNUSED3), 0,
           sizeof(((FileExtensionBlock*)0)->UNUSED3));
}

static int is_reserved_data_sector(const ADF_File* adf, uint32_t rootblock_sector,
                                   uint32_t bam_sector, uint32_t sector) {
    uint32_t standard_root = adf->is_hd ? ROOT_BLOCK_SECTOR_HD : ROOT_BLOCK_SECTOR;

    if (sector <= 1 || sector == rootblock_sector || sector == standard_root ||
        sector == bam_sector) {
        return 1;
    }

    if (rootblock_sector >= 2 && rootblock_sector < adf->num_sectors) {
        const uint8_t* root_data = adf->data + rootblock_sector * SECTOR_SIZE;
        for (size_t index = 0; index < BAM_PAGES_SIZE; ++index) {
            if (read_be(root_data + offsetof(RootBlock, bm_pages) + index * sizeof(uint32_t)) == sector) {
                return 1;
            }
        }
        if (read_be(root_data + offsetof(RootBlock, bm_ext)) == sector) {
            return 1;
        }
    }

    return 0;
}

static int is_valid_owned_data_block(const ADF_File* adf, uint32_t rootblock_sector,
                                     uint32_t bam_sector, uint32_t owner_sector,
                                     uint32_t sector) {
    const uint8_t* data;

    if (sector < 2 || sector >= adf->num_sectors ||
        is_reserved_data_sector(adf, rootblock_sector, bam_sector, sector)) {
        return 0;
    }

    data = adf->data + sector * SECTOR_SIZE;
    if (is_sector_type_header((uint8_t*)data) || is_sector_type_list((uint8_t*)data) ||
        is_sector_type_dir_cache((uint8_t*)data)) {
        return 0;
    }

    if (!adf->is_ffs) {
        return is_sector_type_data((uint8_t*)data) &&
               read_be(data + offsetof(DataBlockOFS, header_key)) == owner_sector &&
               adf_is_block_checksum_valid((uint8_t*)data, CHECKSUM_POSITION_IN_COMMON_BLOCK);
    }

    return adf_categorize_sector_nondos(adf, sector) == SECTOR_IS_FFS_DATA;
}

static int append_owned_data_table(const ADF_File* adf, const uint8_t* data,
                                   size_t data_blocks_offset, uint32_t rootblock_sector,
                                   uint32_t bam_sector, uint32_t owner_sector,
                                   vector_t* data_blocks) {
    for (size_t index = HASH_TABLE_SIZE; index > 0; --index) {
        uint32_t sector = read_be(data + data_blocks_offset + (index - 1) * sizeof(uint32_t));
        if (sector == 0) {
            continue;
        }
        if (!is_valid_owned_data_block(adf, rootblock_sector, bam_sector, owner_sector, sector) ||
            vector_contains(data_blocks, sector) || vector_push(data_blocks, sector) != 0) {
            return 0;
        }
    }
    return 1;
}

static int is_valid_file_extension_block(const ADF_File* adf, uint32_t owner_sector,
                                         uint32_t extension, int allow_missing_parent) {
    if (extension < 2 || extension >= adf->num_sectors) {
        return 0;
    }

    const uint8_t* data = adf->data + extension * SECTOR_SIZE;
    uint32_t       parent = read_be(data + offsetof(FileExtensionBlock, parent));
    return read_be(data + offsetof(FileExtensionBlock, type)) == T_LIST &&
           read_be(data + offsetof(FileExtensionBlock, sec_type)) == (uint32_t)ST_FILE &&
           read_be(data + offsetof(FileExtensionBlock, header_key)) == extension &&
           (parent == owner_sector || (allow_missing_parent && parent == 0)) &&
           adf_is_block_checksum_valid((uint8_t*)data, CHECKSUM_POSITION_IN_COMMON_BLOCK);
}

static int collect_file_extensions(const ADF_File* adf, uint32_t owner_sector,
                                   const uint8_t* header_data, int allow_missing_parent,
                                   vector_t* extensions) {
    uint32_t extension = read_be(header_data + offsetof(FileHeaderBlock, extension));
    while (extension != 0) {
        if (vector_contains(extensions, extension) || vector_push(extensions, extension) != 0 ||
            !is_valid_file_extension_block(adf, owner_sector, extension, allow_missing_parent)) {
            return 0;
        }

        const uint8_t* data = adf->data + extension * SECTOR_SIZE;
        extension = read_be(data + offsetof(FileExtensionBlock, extension));
    }
    return 1;
}

static uint32_t first_valid_data_from_table(const ADF_File* adf, const uint8_t* data,
                                            size_t high_seq_offset, size_t data_blocks_offset) {
    uint32_t high_seq = read_be(data + high_seq_offset);
    if (high_seq > HASH_TABLE_SIZE) {
        high_seq = HASH_TABLE_SIZE;
    }

    size_t start = HASH_TABLE_SIZE - high_seq;
    for (size_t index = HASH_TABLE_SIZE; index > start; --index) {
        uint32_t sector = read_be(data + data_blocks_offset + (index - 1) * sizeof(uint32_t));
        if (sector >= 2 && sector < adf->num_sectors) {
            return sector;
        }
    }
    return 0;
}

static uint32_t first_file_data_sector(const ADF_File* adf, const uint8_t* header_data) {
    uint32_t first_data = first_valid_data_from_table(adf, header_data,
                                                      offsetof(FileHeaderBlock, high_seq),
                                                      offsetof(FileHeaderBlock, data_blocks));
    uint32_t extension = read_be(header_data + offsetof(FileHeaderBlock, extension));

    for (size_t count = 0; first_data == 0 && extension != 0 && count < adf->num_sectors; ++count) {
        if (extension < 2 || extension >= adf->num_sectors) {
            break;
        }

        const uint8_t* extension_data = adf->data + extension * SECTOR_SIZE;
        first_data = first_valid_data_from_table(adf, extension_data,
                                                 offsetof(FileExtensionBlock, high_seq),
                                                 offsetof(FileExtensionBlock, data_blocks));
        uint32_t next_extension = read_be(extension_data + offsetof(FileExtensionBlock, extension));
        if (next_extension == extension) {
            break;
        }
        extension = next_extension;
    }
    return first_data;
}

static int repair_file_extension_blocks(ADF_File* adf, uint32_t owner_sector,
                                        uint32_t rootblock_sector, uint32_t bam_sector,
                                        uint8_t* header_data, vector_t* data_blocks,
                                        AdfRepairReport* report) {
    vector_t extensions;
    vector_init(&extensions);

    if (!collect_file_extensions(adf, owner_sector, header_data, !adf->is_ffs, &extensions)) {
        vector_cleanup(&extensions);
        return 0;
    }

    if (!append_owned_data_table(adf, header_data,
                                 offsetof(FileHeaderBlock, data_blocks),
                                 rootblock_sector, bam_sector, owner_sector, data_blocks)) {
        vector_cleanup(&extensions);
        return 0;
    }

    for (size_t index = 0; index < extensions.size; ++index) {
        uint32_t extension = extensions.data[index];
        uint8_t* data = adf->data + extension * SECTOR_SIZE;
        if (!append_owned_data_table(adf, data,
                                     offsetof(FileExtensionBlock, data_blocks),
                                     rootblock_sector, bam_sector, owner_sector, data_blocks)) {
            vector_cleanup(&extensions);
            return 0;
        }
    }

    normalize_data_table(header_data, offsetof(FileHeaderBlock, high_seq),
                         offsetof(FileHeaderBlock, data_blocks));
    for (size_t index = 0; index < extensions.size; ++index) {
        uint32_t extension = extensions.data[index];
        uint8_t* data = adf->data + extension * SECTOR_SIZE;
        normalize_data_table(data, offsetof(FileExtensionBlock, high_seq),
                             offsetof(FileExtensionBlock, data_blocks));
    }

    for (size_t index = 0; index < extensions.size; ++index) {
        uint32_t extension = extensions.data[index];
        uint8_t* data = adf->data + extension * SECTOR_SIZE;
        if (read_be(data + offsetof(FileExtensionBlock, parent)) == 0) {
            write_be(data + offsetof(FileExtensionBlock, parent), owner_sector);
        }
        normalize_file_extension_metadata(data);
        adf_fix_block_checksum(data, CHECKSUM_POSITION_IN_COMMON_BLOCK);
        report->checksums_repaired++;
    }

    vector_cleanup(&extensions);
    return 1;
}

static void repair_owned_ofs_data_blocks(ADF_File* adf, const vector_t* data_blocks,
                                         AdfRepairReport* report) {
    for (size_t index = 0; index < data_blocks->size; ++index) {
        uint32_t sector = data_blocks->data[index];
        uint8_t* data = adf->data + sector * SECTOR_SIZE;
        uint32_t next = index + 1 < data_blocks->size ? data_blocks->data[index + 1] : 0;

        write_be(data + offsetof(DataBlockOFS, seq_num), (uint32_t)index + 1);
        write_be(data + offsetof(DataBlockOFS, next_data), next);
        adf_fix_block_checksum(data, CHECKSUM_POSITION_IN_COMMON_BLOCK);
        report->checksums_repaired++;
    }
}

static int is_valid_rootblock(const ADF_File* adf, uint32_t sector) {
    if (sector < 2 || sector >= adf->num_sectors) {
        return 0;
    }

    uint8_t* data = adf->data + sector * SECTOR_SIZE;
    return is_sector_type_header(data) && is_sector_secondary_type_rootblock(data) &&
           adf_is_block_checksum_valid(data, CHECKSUM_POSITION_IN_COMMON_BLOCK);
}

static int is_valid_bam(const ADF_File* adf, uint32_t sector) {
    if (sector < 2 || sector >= adf->num_sectors) {
        return 0;
    }

    uint8_t* data = adf->data + sector * SECTOR_SIZE;
    return read_be(data) == adf_bitmap_sum(data);
}

int adf_repair_saddam_data(ADF_File* adf, size_t* restored, size_t* rejected) {
    if (!adf || !restored || !rejected || adf->is_ffs || adf->is_nodos || adf->rootblock_sector < 2) return FN_FAIL;
    *restored = *rejected = 0;
    for (uint32_t sector = 2; sector < adf->num_sectors; ++sector) {
        if (sector == (uint32_t)adf->rootblock_sector || sector == adf->bitmap_sector) continue;
        uint8_t* data = adf->data + sector * SECTOR_SIZE;
        if (!does_sector_starts_with(data, SADDAM_SECTOR_PATTERN_1) &&
            !does_sector_starts_with(data, SADDAM_SECTOR_PATTERN_2) &&
            !(does_sector_starts_with(data, SADDAM_SECTOR_PATTERN_3) && data[4] != 'R') &&
            !does_sector_starts_with(data, SADDAM_SECTOR_PATTERN_4) &&
            !does_sector_starts_with(data, SADDAM_SECTOR_PATTERN_5)) continue;

        uint8_t original[SECTOR_SIZE];
        memcpy(original, data, sizeof(original));
        decrypt_saddam_sector(data, sector);
        bool verified = false;
        if (adf_is_valid_ofs_data_block(adf, sector)) {
            const DataBlockOFS* block = (const DataBlockOFS*)data;
            uint32_t header = swap_uint32_endian(block->header_key);
            uint32_t seq = swap_uint32_endian(block->seq_num);
            uint32_t file_size;
            vector_t blocks;
            vector_init(&blocks);
            if (adf_is_block_checksum_valid(adf->data + header * SECTOR_SIZE, CHECKSUM_POSITION_IN_COMMON_BLOCK) &&
                adf_get_data_blocks_from_header_dt(adf, header, &blocks, &file_size) == FN_OK &&
                seq <= blocks.size && blocks.data[seq - 1] == sector) verified = true;
            vector_cleanup(&blocks);
        }
        if (verified) ++*restored;
        else {
            memcpy(data, original, sizeof(original));
            ++*rejected;
        }
    }
    return FN_OK;
}

static uint32_t find_rootblock_sector(const ADF_File* adf) {
    uint32_t indicated = read_sector_long(adf, 0, 8);
    uint32_t standard = adf->is_hd ? ROOT_BLOCK_SECTOR_HD : ROOT_BLOCK_SECTOR;

    if (is_valid_rootblock(adf, indicated)) {
        return indicated;
    }
    if (is_valid_rootblock(adf, standard)) {
        return standard;
    }

    for (uint32_t sector = 2; sector < adf->num_sectors; ++sector) {
        if (is_valid_rootblock(adf, sector)) {
            return sector;
        }
    }

    return standard;
}

static uint32_t find_bam_sector(const ADF_File* adf, uint32_t rootblock_sector) {
    if (is_valid_rootblock(adf, rootblock_sector)) {
        uint32_t pointed = read_be(adf->data + rootblock_sector * SECTOR_SIZE + SECTOR_SIZE - 196);
        if (is_valid_bam(adf, pointed)) {
            return pointed;
        }
    }

    for (uint32_t sector = 2; sector < adf->num_sectors; ++sector) {
        if (sector != rootblock_sector && is_valid_bam(adf, sector)) {
            return sector;
        }
    }

    for (uint32_t sector = 2; sector < adf->num_sectors; ++sector) {
        uint8_t* data = adf->data + sector * SECTOR_SIZE;
        if (sector != rootblock_sector && is_sector_zero(data)) {
            return sector;
        }
    }

    return 0;
}

static int normalize_image(ADF_File* adf) {
    size_t aligned_size = (adf->is_hd ? NUM_SECTORS_HD : NUM_SECTORS) * SECTOR_SIZE;
    if (adf->filesize == aligned_size && adf->num_sectors == aligned_size / SECTOR_SIZE) {
        return FN_OK;
    }

    uint8_t* aligned_data = calloc(aligned_size, sizeof(uint8_t));
    uint8_t* original_aligned_data = calloc(aligned_size, sizeof(uint8_t));
    if (!aligned_data || !original_aligned_data) {
        if (aligned_data) free(aligned_data);
        if (original_aligned_data) free(original_aligned_data);
        return FN_FAIL;
    }

    size_t copy_size = adf->filesize < aligned_size ? adf->filesize : aligned_size;
    memcpy(aligned_data, adf->data, copy_size);
    memcpy(original_aligned_data, aligned_data, aligned_size);

    if (adf->data) free(adf->data);
    if (adf->original_data) free(adf->original_data);
    adf->data = aligned_data;
    adf->original_data = original_aligned_data;
    adf->filesize = aligned_size;

    adf_fill_fields(adf, adf->filename ? adf->filename : "repair.adf", aligned_size, 1, 1);
    return FN_OK;
}

static int infer_ffs(const ADF_File* adf) {
    int ofs_blocks = 0;
    for (uint32_t sector = 2; sector < adf->num_sectors; ++sector) {
        uint8_t* data = adf->data + sector * SECTOR_SIZE;
        if (is_sector_type_data(data) && adf_is_block_checksum_valid(data, CHECKSUM_POSITION_IN_COMMON_BLOCK)) {
            ofs_blocks++;
        }
    }

    if (ofs_blocks > 0) {
        return 0;
    }

    if (memcmp(adf->data, "DOS", 3) == 0) {
        return (adf->data[3] & 1) != 0;
    }

    return adf->is_ffs ? 1 : 0;
}

static int repair_bootblock(ADF_File* adf, uint32_t rootblock_sector, int is_ffs, AdfRepairReport* report) {
    uint8_t* bootblock = adf->data;
    int      valid = memcmp(bootblock, "DOS", 3) == 0 && adf_is_bootblock_checksum_correct(bootblock);

    if (!valid) {
        memset(bootblock, 0, SECTOR_SIZE * 2);
        if (is_ffs) {
            memcpy(bootblock, FFS, sizeof(FFS));
        } else {
            memcpy(bootblock, OFS1, sizeof(OFS1));
        }
        report->bootblock_repaired = 1;
    }

    write_be(bootblock + 8, rootblock_sector);
    adf_fix_bootblock_checksum(bootblock);
    report->checksums_repaired++;
    return FN_OK;
}

static int repair_rootblock(ADF_File* adf, uint32_t rootblock_sector, uint32_t bam_sector, RootBlock** rootblock, AdfRepairReport* report) {
    int        existing = is_valid_rootblock(adf, rootblock_sector);
    RootBlock* root = existing
                          ? Block_new_sector(sizeof(RootBlock), adf, rootblock_sector)
                          : RootBlock_create(ADF_REPAIR_FALLBACK_LABEL, bam_sector);
    if (!root) {
        return FN_FAIL;
    }

    if (!existing) {
        report->rootblock_repaired = 1;
    }

    normalize_root_metadata(root);
    root->bm_pages[0] = swap_uint32_endian(bam_sector);
    root->bm_flag = swap_uint32_endian(0xFFFFFFFF);

    if (root->name_len > MAX_NAME_LENGTH) {
        normalize_text_length((uint8_t*)root, offsetof(RootBlock, name_len),
                              offsetof(RootBlock, diskname), MAX_NAME_LENGTH);
    }
    if (root->name_len == 0) {
        size_t label_length = strlen(ADF_REPAIR_FALLBACK_LABEL);
        memset(root->diskname, 0, sizeof(root->diskname));
        memcpy(root->diskname, ADF_REPAIR_FALLBACK_LABEL, label_length);
        root->name_len = (uint8_t)label_length;
    }

    int dates_changed = 0;
    if (!validate_amiga_time(swap_uint32_endian(root->r_days), swap_uint32_endian(root->r_mins), swap_uint32_endian(root->r_ticks))) {
        AmigaTime now = get_current_amiga_time();
        root->r_days = swap_uint32_endian(now.days);
        root->r_mins = swap_uint32_endian(now.mins);
        root->r_ticks = swap_uint32_endian(now.ticks);
        dates_changed = 1;
    }
    if (!validate_amiga_time(swap_uint32_endian(root->v_days), swap_uint32_endian(root->v_mins), swap_uint32_endian(root->v_ticks))) {
        AmigaTime now = get_current_amiga_time();
        root->v_days = swap_uint32_endian(now.days);
        root->v_mins = swap_uint32_endian(now.mins);
        root->v_ticks = swap_uint32_endian(now.ticks);
        dates_changed = 1;
    }
    if (!validate_amiga_time(swap_uint32_endian(root->c_days), swap_uint32_endian(root->c_mins), swap_uint32_endian(root->c_ticks))) {
        AmigaTime now = get_current_amiga_time();
        root->c_days = swap_uint32_endian(now.days);
        root->c_mins = swap_uint32_endian(now.mins);
        root->c_ticks = swap_uint32_endian(now.ticks);
        dates_changed = 1;
    }
    if (dates_changed) {
        report->dates_repaired = 1;
    }

    adf_update_block(adf, rootblock_sector, root);
    report->checksums_repaired++;
    *rootblock = root;
    return FN_OK;
}

static int parent_reaches_root(const RepairHeader* headers, size_t count, uint32_t sector, uint32_t rootblock_sector) {
    uint32_t current = headers[sector].parent;
    for (size_t step = 0; step < count; ++step) {
        if (current == rootblock_sector) {
            return 1;
        }
        if (current >= count || !headers[current].present || !headers[current].is_dir) {
            return 0;
        }
        current = headers[current].parent;
    }
    return 0;
}

static int collect_and_rebuild_hash_tables(
    ADF_File*        adf,
    uint32_t         rootblock_sector,
    uint32_t         bam_sector,
    RootBlock*       rootblock,
    AdfRepairReport* report,
    RepairHeader**   headers_out) {
    RepairHeader* headers = calloc(adf->num_sectors, sizeof(RepairHeader));
    vector_t      active_headers;

    vector_init(&active_headers);
    if (!headers) {
        return FN_FAIL;
    }
    collect_non_zero_hashes_dt(adf, rootblock_sector, &active_headers);

    for (uint32_t sector = 2; sector < adf->num_sectors; ++sector) {
        uint8_t* data = adf->data + sector * SECTOR_SIZE;
        if (!vector_contains(&active_headers, sector) ||
            !is_sector_type_header(data) ||
            !adf_is_block_checksum_valid(data, CHECKSUM_POSITION_IN_COMMON_BLOCK) ||
            read_be(data + 4) != sector) {
            continue;
        }

        int32_t secondary_type = (int32_t)read_be(data + SECTOR_SIZE - 4);
        size_t  name_offset;
        size_t  name_length_offset;
        size_t  parent_offset;
        if (secondary_type == ST_DIR) {
            headers[sector].is_dir = 1;
            name_offset = offsetof(DirectoryHeaderBlock, dirname);
            name_length_offset = offsetof(DirectoryHeaderBlock, name_len);
            parent_offset = offsetof(DirectoryHeaderBlock, parent);
        } else if (secondary_type == ST_FILE) {
            name_offset = offsetof(FileHeaderBlock, filename);
            name_length_offset = offsetof(FileHeaderBlock, name_len);
            parent_offset = offsetof(FileHeaderBlock, parent);
        } else {
            continue;
        }

        uint8_t name_length = data[name_length_offset];
        if (name_length > MAX_NAME_LENGTH) {
            normalize_text_length(data, name_length_offset, name_offset, MAX_NAME_LENGTH);
        }

        size_t comment_length_offset = secondary_type == ST_DIR
                                           ? offsetof(DirectoryHeaderBlock, comm_len)
                                           : offsetof(FileHeaderBlock, comm_len);
        size_t comment_offset = secondary_type == ST_DIR
                                    ? offsetof(DirectoryHeaderBlock, comment)
                                    : offsetof(FileHeaderBlock, comment);
        if (data[comment_length_offset] > MAX_COMMENT_LENGTH) {
            normalize_text_length(data, comment_length_offset, comment_offset, MAX_COMMENT_LENGTH);
        }

        if (secondary_type == ST_DIR) {
            normalize_directory_metadata(data);
            if (!adf->is_ffs) {
                write_be(data + offsetof(DirectoryHeaderBlock, extension), 0);
            }
        } else {
            normalize_file_metadata(data);
            vector_t data_blocks;
            vector_init(&data_blocks);
            int extension_chain_valid = repair_file_extension_blocks(adf, sector,
                                                                     rootblock_sector, bam_sector,
                                                                     data, &data_blocks, report);

            if (!adf->is_ffs) {
                if (extension_chain_valid) {
                    repair_owned_ofs_data_blocks(adf, &data_blocks, report);
                    uint32_t header_first_data = read_be(data + offsetof(FileHeaderBlock, first_data));
                    uint32_t first_data = data_blocks.size > 0 ? data_blocks.data[0] : 0;
                    if (first_data != 0 && header_first_data != first_data &&
                        (header_first_data != 0 || read_be(data + offsetof(FileHeaderBlock, byte_size)) > 0)) {
                        write_be(data + offsetof(FileHeaderBlock, first_data), first_data);
                    }
                }
            } else if (extension_chain_valid) {
                uint32_t header_first_data = read_be(data + offsetof(FileHeaderBlock, first_data));
                uint32_t first_data = first_file_data_sector(adf, data);
                if (first_data != 0 && header_first_data != first_data &&
                    (header_first_data != 0 || read_be(data + offsetof(FileHeaderBlock, byte_size)) > 0)) {
                    write_be(data + offsetof(FileHeaderBlock, first_data), first_data);
                }
            }
            vector_cleanup(&data_blocks);
        }

        char name[MAX_NAME_LENGTH + 1] = {0};
        get_string_with_length((char*)(data + name_offset), name_length, MAX_NAME_LENGTH, name);
        headers[sector].present = 1;
        headers[sector].parent = read_be(data + parent_offset);
        headers[sector].hash_index = adf_hash_name(name, adf->is_intl);
        report->recovered_entries++;
    }

    for (uint32_t sector = 2; sector < adf->num_sectors; ++sector) {
        if (!headers[sector].present) {
            continue;
        }

        uint32_t parent = headers[sector].parent;
        if (parent == sector || (parent != rootblock_sector &&
                                 (parent >= adf->num_sectors || !headers[parent].present || !headers[parent].is_dir))) {
            headers[sector].parent = rootblock_sector;
            report->todo_count++;
        }
    }

    for (uint32_t sector = 2; sector < adf->num_sectors; ++sector) {
        if (headers[sector].present && headers[sector].parent != rootblock_sector &&
            !parent_reaches_root(headers, adf->num_sectors, sector, rootblock_sector)) {
            headers[sector].parent = rootblock_sector;
            report->todo_count++;
        }
    }

    memset(rootblock->ht, 0, sizeof(rootblock->ht));
    for (uint32_t sector = 2; sector < adf->num_sectors; ++sector) {
        if (!headers[sector].present) {
            continue;
        }

        uint8_t* data = adf->data + sector * SECTOR_SIZE;
        size_t   parent_offset = headers[sector].is_dir ? offsetof(DirectoryHeaderBlock, parent) : offsetof(FileHeaderBlock, parent);
        size_t   hash_chain_offset = headers[sector].is_dir ? offsetof(DirectoryHeaderBlock, hash_chain) : offsetof(FileHeaderBlock, hash_chain);
        write_be(data + parent_offset, headers[sector].parent);
        write_be(data + hash_chain_offset, 0);

        if (headers[sector].is_dir) {
            memset(data + offsetof(DirectoryHeaderBlock, ht), 0, sizeof(uint32_t) * HASH_TABLE_SIZE);
        }
    }

    for (uint32_t sector = 2; sector < adf->num_sectors; ++sector) {
        if (!headers[sector].present) {
            continue;
        }

        uint8_t* data = adf->data + sector * SECTOR_SIZE;
        uint8_t  hash_index = headers[sector].hash_index;
        uint8_t* table = headers[sector].parent == rootblock_sector
                             ? (uint8_t*)rootblock->ht
                             : adf->data + headers[sector].parent * SECTOR_SIZE + offsetof(DirectoryHeaderBlock, ht);
        uint32_t next = read_be(table + hash_index * sizeof(uint32_t));
        size_t   hash_chain_offset = headers[sector].is_dir ? offsetof(DirectoryHeaderBlock, hash_chain) : offsetof(FileHeaderBlock, hash_chain);
        write_be(data + hash_chain_offset, next);
        write_be(table + hash_index * sizeof(uint32_t), sector);
    }

    for (uint32_t sector = 2; sector < adf->num_sectors; ++sector) {
        if (headers[sector].present) {
            adf_fix_block_checksum(adf->data + sector * SECTOR_SIZE, CHECKSUM_POSITION_IN_COMMON_BLOCK);
            report->checksums_repaired++;
        }
    }

    adf_update_block(adf, rootblock_sector, rootblock);
    report->checksums_repaired++;
    report->hash_table_repaired = 1;
    vector_cleanup(&active_headers);
    *headers_out = headers;
    return FN_OK;
}

static int rebuild_bam(ADF_File* adf, AdfRepairReport* report) {
    int errorlevel = adf_rebuild_bam(adf);
    if (errorlevel != FN_OK) {
        return errorlevel;
    }

    report->bam_repaired = 1;
    report->checksums_repaired++;
    report->allocated_sectors = (uint32_t)adf_get_bam_sectors_sum_by_type(adf, 1);
    return FN_OK;
}

int adf_repair(ADF_File* adf, AdfRepairReport* report) {
    if (!adf || !report || !adf->data || adf->filesize < SECTOR_SIZE * 2) {
        return FN_FAIL;
    }

    memset(report, 0, sizeof(*report));
    adf_issue_list_init(&report->issues);
    if (adf_detect_issues(adf, &report->issues) != FN_OK) return FN_FAIL;
    size_t standard_size = (adf->is_hd ? NUM_SECTORS_HD : NUM_SECTORS) * SECTOR_SIZE;
    if (report->issues.size == 0 && !adf->is_nodos && adf->filesize == standard_size) {
        DirectoryEntries entries;
        DirFlags flags = {.show_sectors = 1};
        DirectoryEntries_init(&entries);
        adf_get_dir_light(adf, NULL, &entries, &flags);
        report->recovered_entries = (uint32_t)entries.size;
        DirectoryEntries_free(&entries);
        report->allocated_sectors = (uint32_t)adf_get_bam_sectors_sum_by_type(adf, 1);
        report->validation_ok = 1;
        report->already_valid = 1;
        return FN_OK;
    }
    adf_issue_list_cleanup(&report->issues);
    if (normalize_image(adf) != FN_OK) {
        return FN_FAIL;
    }

    int      is_ffs = infer_ffs(adf);
    uint32_t rootblock_sector = find_rootblock_sector(adf);
    uint32_t bam_sector = find_bam_sector(adf, rootblock_sector);
    if (bam_sector == 0 || bam_sector == rootblock_sector) {
        report->todo_count++;
        return FN_FAIL;
    }

    repair_bootblock(adf, rootblock_sector, is_ffs, report);

    RootBlock* rootblock = NULL;
    if (repair_rootblock(adf, rootblock_sector, bam_sector, &rootblock, report) != FN_OK) {
        return FN_FAIL;
    }

    RepairHeader* headers = NULL;
    if (collect_and_rebuild_hash_tables(adf, rootblock_sector, bam_sector,
                                        rootblock, report, &headers) != FN_OK) {
        if (rootblock) free(rootblock);
        return FN_FAIL;
    }

    adf_fill_fields(adf, adf->filename ? adf->filename : "repair.adf", adf->filesize, 1, 1);
    if (rebuild_bam(adf, report) != FN_OK) {
        free(headers);
        free(rootblock);
        return FN_FAIL;
    }
    if (headers) free(headers);
    if (rootblock) free(rootblock);

    adf_fill_fields(adf, adf->filename ? adf->filename : "repair.adf", adf->filesize, 1, 1);
    report->dates_repaired = adf_fix_dates(adf) == FN_OK;
    adf_fill_fields(adf, adf->filename ? adf->filename : "repair.adf", adf->filesize, 1, 1);

    AdfFilesystemIntegrity integrity;
    adf_validate_filesystem_integrity(adf, &integrity);
    report->validation_ok = integrity.rootblock.present && integrity.rootblock.type_valid && integrity.rootblock.checksum_valid &&
                            integrity.rootblock.bitmap_flag_valid && integrity.rootblock.bitmap_pointer_valid && integrity.bam.present &&
                            integrity.bam.checksum_valid && integrity.bam.rootblock_allocated && integrity.bam.bam_allocated;
    if (adf_detect_issues(adf, &report->issues) != FN_OK) {
        return FN_FAIL;
    }
    report->todo_count = (uint32_t)report->issues.size;

    return report->validation_ok ? FN_OK : FN_FAIL;
}

void adf_repair_report_cleanup(AdfRepairReport* report) {
    if (!report) {
        return;
    }
    adf_issue_list_cleanup(&report->issues);
}
