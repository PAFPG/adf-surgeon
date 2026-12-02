#include "adf_operations.h"
#include "adf_checksums.h"
#include "constants.h"
#include "blocks.h"
#include "hashes/crc32.h"
#include "utils.h"
#include "common.h"

static void mask_doscopy_rootblock_fields(ADF_File* adf) {
    const uint8_t filler[] = {0xED, 0xFE, 0xAD, 0xDE};
    const size_t  cleared_offsets[] = {20, 312, 420, 424, 428, 472, 476, 480};
    uint32_t      root = ROOT_BLOCK_SECTOR * SECTOR_SIZE;
    for (size_t index = 0; index < sizeof(cleared_offsets) / sizeof(cleared_offsets[0]); index++) {
        memcpy(adf->data + root + cleared_offsets[index], filler, sizeof(filler));
    }
    for (size_t offset = 0; offset < 32; offset += sizeof(filler)) {
        memcpy(adf->data + root + 432 + offset, filler, sizeof(filler));
    }
}

static bool create_checksum_copy(const ADF_File* source, ADF_File* copy) {
    if (!source || !source->data || source->filesize <= 2 * SECTOR_SIZE) return false;

    *copy = *source;
    copy->data = malloc(source->filesize);
    if (!copy->data) return false;

    memcpy(copy->data, source->data, source->filesize);
    copy->original_data = NULL;
    copy->bitmap_block = NULL;
    if (copy->bitmap_sector != 0 &&
        ((size_t)copy->bitmap_sector + 1) * SECTOR_SIZE <= copy->filesize) {
        copy->bitmap_block = (uint32_t*)(copy->data + copy->bitmap_sector * SECTOR_SIZE);
    }
    return true;
}

static void free_checksum_copy(ADF_File* copy) {
    free(copy->data);
    copy->data = NULL;
}

// Function to calculate CRC32 of ADF data
uint32_t calculate_adf_crc32(ADF_File* adf) {
    if (!adf || !adf->data)
        return 0;

    return calculate_crc32(mem_buffer_borrow(adf->data, adf->filesize));
}

// Function to calculate CRC32 of ADF disk Bam Copy
uint32_t calculate_adf_crc32_bamcopy(ADF_File* adf) {
    if (!adf || !adf->data || adf->bitmap_sector == 0 ||
        ((size_t)adf->bitmap_sector + 1) * SECTOR_SIZE > adf->filesize)
        return 0;

    ADF_File copy = {0};
    if (!create_checksum_copy(adf, &copy)) return 0;

    size_t sectors_count = copy.filesize / SECTOR_SIZE;
    for (size_t sector = 2; sector < sectors_count; sector++) {
        if (adf_is_block_free_in_bitmap(copy.bitmap_block, sector)) {
            memset(copy.data + sector * SECTOR_SIZE, 0, SECTOR_SIZE);
        }
    }

    uint32_t crc32 = calculate_crc32(mem_buffer_borrow(copy.data + (SECTOR_SIZE * 2), copy.filesize - (SECTOR_SIZE * 2)));
    free_checksum_copy(&copy);
    return crc32;
}

// Function to calculate CRC32 of ADF disk DOSCopy
uint32_t calculate_adf_crc32_doscopy(ADF_File* adf) {
    if (!adf || !adf->data || (ROOT_BLOCK_SECTOR + 1) * SECTOR_SIZE > adf->filesize) return 0;

    ADF_File copy = {0};
    if (!create_checksum_copy(adf, &copy)) return 0;

    mask_doscopy_rootblock_fields(&copy);
    uint32_t crc32 = calculate_crc32(mem_buffer_borrow(copy.data + (SECTOR_SIZE * 2), copy.filesize - (SECTOR_SIZE * 2)));
    free_checksum_copy(&copy);
    return crc32;
}

AdfCrcSet calculate_adf_crcs(ADF_File* adf) {
    AdfCrcSet crcs = {0};
    if (!adf || !adf->data) return crcs;

    crcs.adf_crc32 = calculate_adf_crc32(adf);
    crcs.doscopy_crc32 = calculate_adf_crc32_doscopy(adf);
    crcs.bamcopy_crc32 = calculate_adf_crc32_bamcopy(adf);
    return crcs;
}
