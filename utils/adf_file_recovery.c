#include "common.h"

#include "adf_file_recovery.h"
#include "blocks.h"

static int recovery_extensions_valid(const ADF_File* adf, uint32_t sector, uint32_t owner) {
    vector_t visited;
    int      valid = 1;
    vector_init(&visited);
    while (sector != 0) {
        const FileExtensionBlock* block;
        if (!adf_is_sector_num_valid_quiet(adf, sector, 2) ||
            adf_categorize_sector(adf, sector) != SECTOR_IS_FILE_EXTENSION_BLOCK ||
            !vector_push_distinct(&visited, sector)) {
            valid = 0;
            break;
        }
        block = Block(adf, sector);
        if (swap_uint32_ptr_endian((const uint8_t*)&block->parent) != owner ||
            swap_uint32_ptr_endian((const uint8_t*)&block->high_seq) > HASH_TABLE_SIZE ||
            !adf_is_block_checksum_valid((uint8_t*)block, CHECKSUM_POSITION_IN_COMMON_BLOCK)) {
            valid = 0;
            break;
        }
        sector = swap_uint32_ptr_endian((const uint8_t*)&block->extension);
    }
    vector_cleanup(&visited);
    return valid;
}

ADFFileRecoveryStatus adf_file_recovery_status(const ADF_File* adf, uint32_t sector) {
    FileHeaderBlockN*     header = FileHeaderBlock_new(adf, sector);
    ADFFileRecoveryStatus status = ADF_FILE_NOT_RECOVERABLE;
    vector_t              data_blocks;
    uint32_t              data_size = 0;
    uint32_t              block_size;
    size_t                expected_blocks;

    if (!header) return status;
    vector_init(&data_blocks);
    block_size = adf->is_ffs ? SECTOR_SIZE : OFS_DATA_SIZE;
    if (!adf_is_byte_size_valid(adf, swap_uint32_endian(header->byte_size)) ||
        swap_uint32_endian(header->high_seq) > HASH_TABLE_SIZE ||
        !recovery_extensions_valid(adf, swap_uint32_endian(header->extension),
                                   swap_uint32_endian(header->header_key)) ||
        adf_get_data_blocks_from_header_dt(adf, sector, &data_blocks, &data_size) != FN_OK) {
        goto cleanup;
    }
    expected_blocks = data_size / block_size + (data_size % block_size != 0);
    if (data_blocks.size != expected_blocks) goto cleanup;
    if (!adf->is_ffs) {
        for (size_t index = 0; index < data_blocks.size; ++index) {
            uint32_t            data_sector = (uint32_t)data_blocks.data[index];
            const DataBlockOFS* block;
            uint32_t            expected_size = data_size - (uint32_t)index * OFS_DATA_SIZE;
            if (expected_size > OFS_DATA_SIZE) expected_size = OFS_DATA_SIZE;
            if (adf_categorize_sector(adf, data_sector) != SECTOR_IS_OFS_DATA) goto cleanup;
            block = Block(adf, data_sector);
            if (!adf_is_block_checksum_valid((uint8_t*)block, CHECKSUM_POSITION_IN_COMMON_BLOCK) ||
                swap_uint32_ptr_endian((const uint8_t*)&block->header_key) != swap_uint32_endian(header->header_key) ||
                swap_uint32_ptr_endian((const uint8_t*)&block->seq_num) != index + 1 ||
                swap_uint32_ptr_endian((const uint8_t*)&block->data_size) != expected_size) {
                goto cleanup;
            }
        }
        status = ADF_FILE_RECOVERABLE;
    }
    if (status == ADF_FILE_RECOVERABLE &&
        adf_is_block_checksum_valid(Block(adf, sector), CHECKSUM_POSITION_IN_COMMON_BLOCK)) {
        goto cleanup;
    }
    status = ADF_FILE_RECOVERY_UNCERTAIN;

cleanup:
    vector_cleanup(&data_blocks);
    free(header);
    return status;
}