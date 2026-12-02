#include "common.h"

#include <stddef.h>
#include <string.h>

#include "adf_root_dates.h"
#include "blocks.h"
#include "utils.h"

static void advance_date(uint8_t* target, const uint8_t* date) {
    for (size_t offset = 0; offset < 12; offset += 4) {
        uint32_t current = swap_uint32_ptr_endian(target + offset);
        uint32_t incoming = swap_uint32_ptr_endian(date + offset);
        if (incoming < current) return;
        if (incoming > current) {
            memcpy(target, date, 12);
            return;
        }
    }
}

int adf_update_rootblock_dates(ADF_File* adf, uint32_t entry_sector) {
    size_t date_offset;
    size_t parent_offset;
    int type;
    if (!adf || !adf->data || entry_sector >= adf->num_sectors ||
        adf->rootblock_sector < 2 || adf->rootblock_sector >= adf->num_sectors) return FN_FAIL;

    type = adf_categorize_sector(adf, entry_sector);
    if (type != SECTOR_IS_FILE_HEADER && type != SECTOR_IS_DIR_HEADER) return FN_FAIL;
    if (adf->is_lnfs) {
        date_offset = type == SECTOR_IS_DIR_HEADER ? offsetof(LFNDirectoryHeaderBlock, days) : offsetof(LFNFileHeaderBlock, days);
        parent_offset = type == SECTOR_IS_DIR_HEADER ? offsetof(LFNDirectoryHeaderBlock, parent) : offsetof(LFNFileHeaderBlock, parent);
    } else {
        date_offset = type == SECTOR_IS_DIR_HEADER ? offsetof(DirectoryHeaderBlock, days) : offsetof(FileHeaderBlock, days);
        parent_offset = type == SECTOR_IS_DIR_HEADER ? offsetof(DirectoryHeaderBlock, parent) : offsetof(FileHeaderBlock, parent);
    }
    const uint8_t* entry = adf->data + entry_sector * SECTOR_SIZE;
    const uint8_t* date = entry + date_offset;
    uint8_t* root = adf->data + adf->rootblock_sector * SECTOR_SIZE;
    advance_date(root + offsetof(RootBlock, v_days), date);
    if (swap_uint32_ptr_endian(entry + parent_offset) == adf->rootblock_sector) {
        advance_date(root + offsetof(RootBlock, r_days), date);
    }
    adf_fix_block_checksum(root, CHECKSUM_POSITION_IN_COMMON_BLOCK);
    return FN_OK;
}
