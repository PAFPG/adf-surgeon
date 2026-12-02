#include <string.h>

#include "adf_filesystem_integrity.h"
#include "blocks.h"
#include "constants.h"
#include "utils.h"

void adf_validate_filesystem_integrity(const ADF_File *adf, AdfFilesystemIntegrity *integrity) {
    memset(integrity, 0, sizeof(*integrity));
    if (adf->is_nodos || !adf_is_sector_num_valid_quiet(adf, adf->rootblock_sector, 2)) {
        return;
    }

    const uint8_t         *rootblock_data = adf->data + adf->rootblock_sector * SECTOR_SIZE;
    const RootBlock       *rootblock = (const RootBlock *)rootblock_data;
    AdfRootblockIntegrity *root = &integrity->rootblock;

    root->present = true;
    root->sector = adf->rootblock_sector;
    root->type_valid = adf_categorize_sector(adf, root->sector) == SECTOR_IS_ROOTBLOCK;
    root->checksum_valid = adf_is_block_checksum_valid((uint8_t *)rootblock_data, CHECKSUM_POSITION_IN_COMMON_BLOCK);
    root->bitmap_flag_valid = rootblock->bm_flag == 0xFFFFFFFF;
    root->bitmap_sector = swap_uint32_endian(rootblock->bm_pages[0]);
    root->bitmap_pointer_valid = adf_is_sector_num_valid_quiet(adf, root->bitmap_sector, 2) &&
                                 adf_categorize_sector(adf, root->bitmap_sector) == SECTOR_IS_BAM;
    root->created_days = rootblock->c_days;
    root->created_mins = rootblock->c_mins;
    root->created_ticks = rootblock->c_ticks;
    root->modified_days = rootblock->v_days;
    root->modified_mins = rootblock->v_mins;
    root->modified_ticks = rootblock->v_ticks;
    root->root_modified_days = rootblock->r_days;
    root->root_modified_mins = rootblock->r_mins;
    root->root_modified_ticks = rootblock->r_ticks;

    if (!root->bitmap_pointer_valid || !adf->bitmap_block) {
        return;
    }

    AdfBamIntegrity *bam = &integrity->bam;
    bam->present = true;
    bam->sector = root->bitmap_sector;
    bam->checksum_valid = adf_is_bam_checksum_correct(adf);
    bam->rootblock_allocated = !adf_is_block_free_in_bitmap(adf->bitmap_block, root->sector);
    bam->bam_allocated = !adf_is_block_free_in_bitmap(adf->bitmap_block, bam->sector);

    vector_t bootblock_sectors;
    vector_init(&bootblock_sectors);
    adf_get_bootblock_sectors(adf, &bootblock_sectors);
    for (size_t index = 0; index < bootblock_sectors.size; ++index) {
        if (adf_is_block_free_in_bitmap(adf->bitmap_block, bootblock_sectors.data[index])) {
            bam->bootblock_free_sectors++;
        }
    }
    vector_cleanup(&bootblock_sectors);

    bam->used_sectors = adf_get_bam_sectors_sum_by_type(adf, 1) + (int)bam->bootblock_free_sectors;
    bam->free_sectors = adf_get_bam_sectors_sum_by_type(adf, 0) - (int)bam->bootblock_free_sectors;
}