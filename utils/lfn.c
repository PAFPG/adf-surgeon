#include "common.h"

#include "lfn.h"

#include <string.h>

#include "adf_operations.h"
#include "blocks.h"
#include "constants.h"
#include "utils.h"

static void lfn_clear_string(char* output, size_t output_size) {
    if (output != NULL && output_size > 0) {
        output[0] = '\0';
    }
}

static int lfn_copy_bcpl_string(const uint8_t* data, size_t data_size, size_t* offset, char* output, size_t output_size) {
    size_t length;
    size_t available;
    size_t copied;

    if (data == NULL || offset == NULL || *offset >= data_size) {
        return 0;
    }

    length = data[*offset];
    *offset += 1;
    available = data_size - *offset;
    if (length > available) {
        length = available;
    }

    if (output != NULL && output_size > 0) {
        copied = length < output_size - 1 ? length : output_size - 1;
        if (copied > 0) {
            memcpy(output, data + *offset, copied);
        }
        output[copied] = '\0';
    }

    *offset += length;
    return 1;
}

void lfn_parse_nac(const char* nac, size_t nac_size, char* name, size_t name_size, char* comment, size_t comment_size) {
    size_t offset = 0;

    lfn_clear_string(name, name_size);
    lfn_clear_string(comment, comment_size);

    if (nac == NULL || nac_size == 0) {
        return;
    }

    lfn_copy_bcpl_string((const uint8_t*)nac, nac_size, &offset, name, name_size);
    lfn_copy_bcpl_string((const uint8_t*)nac, nac_size, &offset, comment, comment_size);
}

size_t lfn_get_nac_comment_capacity(const char* nac, size_t nac_size) {
    size_t name_length;

    if (nac == NULL || nac_size < 2) {
        return 0;
    }

    name_length = (uint8_t)nac[0];
    if (name_length + 2 > nac_size) {
        return 0;
    }

    return nac_size - name_length - 2;
}

int lfn_set_nac_name(char* nac, size_t nac_size, const char* name) {
    size_t old_name_length;
    size_t comment_offset;
    size_t comment_length;
    size_t name_length;

    if (nac == NULL || name == NULL || nac_size < 2) {
        return FN_FAIL;
    }

    old_name_length = (uint8_t)nac[0];
    if (old_name_length + 2 > nac_size) {
        return FN_FAIL;
    }

    comment_offset = old_name_length + 1;
    comment_length = (uint8_t)nac[comment_offset];
    if (comment_offset + comment_length + 1 > nac_size) {
        return FN_FAIL;
    }

    name_length = strlen(name);
    if (name_length > MAX_LFN_NAME_LENGTH || name_length + comment_length + 2 > nac_size || name_length > UINT8_MAX) {
        return FN_FAIL;
    }

    memmove(nac + name_length + 1, nac + comment_offset, comment_length + 1);
    nac[0] = (char)name_length;
    if (name_length > 0) {
        memcpy(nac + 1, name, name_length);
    }
    memset(nac + name_length + comment_length + 2, 0, nac_size - name_length - comment_length - 2);

    return FN_OK;
}

int lfn_set_nac_comment(char* nac, size_t nac_size, const char* comment) {
    size_t name_length;
    size_t comment_length;
    size_t comment_offset;
    size_t comment_capacity;

    if (nac == NULL || comment == NULL || nac_size < 2) {
        return FN_FAIL;
    }

    name_length = (uint8_t)nac[0];
    if (name_length + 2 > nac_size) {
        return FN_FAIL;
    }

    comment_capacity = lfn_get_nac_comment_capacity(nac, nac_size);
    comment_length = strlen(comment);
    if (comment_length > comment_capacity || comment_length > UINT8_MAX) {
        return FN_FAIL;
    }

    comment_offset = name_length + 1;
    memset(nac + comment_offset, 0, nac_size - comment_offset);
    nac[comment_offset] = (char)comment_length;
    if (comment_length > 0) {
        memcpy(nac + comment_offset + 1, comment, comment_length);
    }

    return FN_OK;
}

static int lfn_read_comment_block(const ADF_File* adf, uint32_t sector, char* comment, size_t comment_size) {
    CommentBlock* block;
    size_t        offset = 0;

    if (sector == 0 || !adf_is_sector_num_valid_quiet(adf, sector, 2)) {
        return FN_FAIL;
    }

    block = Block_new_sector(sizeof(CommentBlock), adf, sector);
    if (swap_uint32_endian(block->type) != T_COMMENT) {
        free(block);
        return FN_FAIL;
    }

    lfn_clear_string(comment, comment_size);
    lfn_copy_bcpl_string((const uint8_t*)block->comment, sizeof(block->comment), &offset, comment, comment_size);
    free(block);
    return FN_OK;
}

int lfn_read_entry_strings(const ADF_File* adf, uint32_t sector, int is_directory, char* name, size_t name_size, char* comment,
                           size_t comment_size) {
    uint32_t comment_block_sector = 0;

    lfn_clear_string(name, name_size);
    lfn_clear_string(comment, comment_size);

    if (adf == NULL || !adf->is_lnfs || !adf_is_sector_num_valid_quiet(adf, sector, 2)) {
        return FN_FAIL;
    }

    if (is_directory) {
        LFNDirectoryHeaderBlock* block = Block_new_sector(sizeof(LFNDirectoryHeaderBlock), adf, sector);
        lfn_parse_nac(block->NaC, sizeof(block->NaC), name, name_size, comment, comment_size);
        comment_block_sector = swap_uint32_endian(block->comment_block);
        free(block);
    } else {
        LFNFileHeaderBlock* block = Block_new_sector(sizeof(LFNFileHeaderBlock), adf, sector);
        lfn_parse_nac(block->NaC, sizeof(block->NaC), name, name_size, comment, comment_size);
        comment_block_sector = swap_uint32_endian(block->comment_block);
        free(block);
    }

    if (comment_block_sector != 0) {
        lfn_read_comment_block(adf, comment_block_sector, comment, comment_size);
    }

    return FN_OK;
}
