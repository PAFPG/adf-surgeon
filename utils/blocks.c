#include "blocks.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "adf_operations.h"
#include "common.h"
#include "constants.h"
#include "globals.h"
#include "lfn.h"
#include "logs.h"
#include "utils.h"

void* Block(const ADF_File* adf, uint32_t sector) {
    uint8_t* sector_data = adf->data + sector * SECTOR_SIZE;
    return sector_data;
}

void* Block_new_sector(size_t struct_size, const ADF_File* adf, uint32_t sector) {
    uint8_t* sector_data = adf->data + sector * SECTOR_SIZE;
    void*    instance = calloc(1, struct_size);
    if (instance == NULL) {
        log_message(LOG_ERROR, "Memory allocation failed\n");
        exit(EXIT_FAILURE);
    }
    memcpy(instance, sector_data, struct_size);
    return instance;
}

void* Block_new_sector_verify(size_t struct_size, const ADF_File* adf, uint32_t sector, int assert_sector_type) {
    int sector_type = adf_categorize_sector(adf, sector);
    if (sector_type != assert_sector_type) {
        return NULL;
    }

    uint8_t* sector_data = adf->data + sector * SECTOR_SIZE;

    void* instance = calloc(1, struct_size);
    if (instance == NULL) {
        log_message(LOG_ERROR, "Memory allocation failed\n");
        exit(EXIT_FAILURE);
    }
    memcpy(instance, sector_data, struct_size);
    return instance;
}

void* Block_new(size_t struct_size, uint8_t* sector_data) {
    void* instance = calloc(1, struct_size);
    if (instance == NULL) {
        log_message(LOG_ERROR, "Memory allocation failed\n");
        exit(EXIT_FAILURE);
    }
    memcpy(instance, sector_data, struct_size);
    return instance;
}

// Generic function to write a block to a buffer
void Block_write(void* block, size_t struct_size, uint8_t* sector_data) {
    memcpy(sector_data, block, struct_size);
}

static size_t copy_normalized_string(char* destination, size_t destination_size, const char* source, size_t source_size, size_t source_length) {
    if (destination == NULL || destination_size == 0) {
        return 0;
    }

    if (source == NULL) {
        destination[0] = '\0';
        return 0;
    }

    if (source_length > source_size) {
        source_length = source_size;
    }
    if (source_length >= destination_size) {
        source_length = destination_size - 1;
    }

    if (source_length > 0) {
        memcpy(destination, source, source_length);
    }
    destination[source_length] = '\0';
    return source_length;
}

static uint8_t normalized_string_length(const char* value, size_t max_length) {
    size_t length = value != NULL ? strlen(value) : 0;
    if (length > max_length) {
        length = max_length;
    }
    return (uint8_t)length;
}

FileHeaderBlockN* FileHeaderBlock_new(const ADF_File* adf, uint32_t sector) {
    if (adf == NULL || adf->data == NULL || !adf_is_sector_num_valid_quiet(adf, sector, 2) ||
        adf_categorize_sector(adf, sector) != SECTOR_IS_FILE_HEADER) {
        return NULL;
    }

    FileHeaderBlockN* normalized = calloc(1, sizeof(*normalized));
    if (normalized == NULL) {
        log_message(LOG_ERROR, "Memory allocation failed\n");
        exit(EXIT_FAILURE);
    }

    if (adf->is_lnfs) {
        LFNFileHeaderBlock* raw = Block_new_sector(sizeof(*raw), adf, sector);
        normalized->type = raw->type;
        normalized->header_key = raw->header_key;
        normalized->comment_block = raw->comment_block;
        normalized->high_seq = raw->high_seq;
        normalized->data_size = raw->data_size;
        normalized->first_data = raw->first_data;
        normalized->chksum = raw->chksum;
        memcpy(normalized->data_blocks, raw->data_blocks, sizeof(normalized->data_blocks));
        normalized->UID = raw->UID;
        normalized->GID = raw->GID;
        normalized->protect = raw->protect;
        normalized->byte_size = raw->byte_size;
        normalized->days = raw->days;
        normalized->mins = raw->mins;
        normalized->ticks = raw->ticks;
        normalized->next_link = raw->next_link;
        normalized->hash_chain = raw->hash_chain;
        normalized->parent = raw->parent;
        normalized->extension = raw->extension;
        normalized->sec_type = raw->sec_type;
        normalized->verbose.available = 0;
        lfn_read_entry_strings(adf, sector, 0, normalized->filename, sizeof(normalized->filename), normalized->comment,
                               sizeof(normalized->comment));
        normalized->name_len = normalized_string_length(normalized->filename, MAX_LFN_NAME_LENGTH);
        normalized->comm_len = normalized_string_length(normalized->comment, MAX_COMMENT_LENGTH);
        free(raw);
    } else {
        FileHeaderBlock* raw = Block_new_sector(sizeof(*raw), adf, sector);
        normalized->type = raw->type;
        normalized->header_key = raw->header_key;
        normalized->high_seq = raw->high_seq;
        normalized->data_size = raw->data_size;
        normalized->first_data = raw->first_data;
        normalized->chksum = raw->chksum;
        memcpy(normalized->data_blocks, raw->data_blocks, sizeof(normalized->data_blocks));
        normalized->UID = raw->UID;
        normalized->GID = raw->GID;
        normalized->protect = raw->protect;
        normalized->byte_size = raw->byte_size;
        normalized->comm_len = (uint8_t)copy_normalized_string(normalized->comment, sizeof(normalized->comment), raw->comment,
                                                               sizeof(raw->comment), raw->comm_len);
        normalized->days = raw->days;
        normalized->mins = raw->mins;
        normalized->ticks = raw->ticks;
        normalized->name_len = (uint8_t)copy_normalized_string(normalized->filename, sizeof(normalized->filename), raw->filename,
                                                               sizeof(raw->filename), raw->name_len);
        normalized->next_link = raw->next_link;
        normalized->hash_chain = raw->hash_chain;
        normalized->parent = raw->parent;
        normalized->extension = raw->extension;
        normalized->sec_type = raw->sec_type;
        normalized->verbose.available = 1;
        normalized->verbose.unused1 = raw->UNUSED1;
        memcpy(normalized->verbose.unused2, raw->UNUSED2, sizeof(normalized->verbose.unused2));
        normalized->verbose.unused3 = (uint8_t)raw->UNUSED3[0];
        normalized->verbose.unused4 = raw->UNUSED4;
        memcpy(normalized->verbose.unused5, raw->UNUSED5, sizeof(normalized->verbose.unused5));
        free(raw);
    }

    return normalized;
}

DirectoryHeaderBlockN* DirectoryHeaderBlock_new(const ADF_File* adf, uint32_t sector) {
    if (adf == NULL || adf->data == NULL || !adf_is_sector_num_valid_quiet(adf, sector, 2) ||
        adf_categorize_sector(adf, sector) != SECTOR_IS_DIR_HEADER) {
        return NULL;
    }

    DirectoryHeaderBlockN* normalized = calloc(1, sizeof(*normalized));
    if (normalized == NULL) {
        log_message(LOG_ERROR, "Memory allocation failed\n");
        exit(EXIT_FAILURE);
    }

    if (adf->is_lnfs) {
        LFNDirectoryHeaderBlock* raw = Block_new_sector(sizeof(*raw), adf, sector);
        normalized->type = raw->type;
        normalized->header_key = raw->header_key;
        normalized->chksum = raw->chksum;
        memcpy(normalized->ht, raw->ht, sizeof(normalized->ht));
        normalized->protect = raw->protect;
        normalized->comment_block = raw->comment_block;
        normalized->days = raw->days;
        normalized->mins = raw->mins;
        normalized->ticks = raw->ticks;
        normalized->next_link = raw->next_link;
        normalized->hash_chain = raw->hash_chain;
        normalized->parent = raw->parent;
        normalized->extension = raw->extension;
        normalized->sec_type = raw->sec_type;
        normalized->verbose.available = 0;
        lfn_read_entry_strings(adf, sector, 1, normalized->dirname, sizeof(normalized->dirname), normalized->comment,
                               sizeof(normalized->comment));
        normalized->name_len = normalized_string_length(normalized->dirname, MAX_LFN_NAME_LENGTH);
        normalized->comm_len = normalized_string_length(normalized->comment, MAX_COMMENT_LENGTH);
        free(raw);
    } else {
        DirectoryHeaderBlock* raw = Block_new_sector(sizeof(*raw), adf, sector);
        normalized->type = raw->type;
        normalized->header_key = raw->header_key;
        normalized->chksum = raw->chksum;
        memcpy(normalized->ht, raw->ht, sizeof(normalized->ht));
        normalized->protect = raw->protect;
        normalized->comm_len = (uint8_t)copy_normalized_string(normalized->comment, sizeof(normalized->comment), raw->comment,
                                                               sizeof(raw->comment), raw->comm_len);
        normalized->days = raw->days;
        normalized->mins = raw->mins;
        normalized->ticks = raw->ticks;
        normalized->name_len = (uint8_t)copy_normalized_string(normalized->dirname, sizeof(normalized->dirname), raw->dirname,
                                                               sizeof(raw->dirname), raw->name_len);
        normalized->next_link = raw->next_link;
        normalized->hash_chain = raw->hash_chain;
        normalized->parent = raw->parent;
        normalized->extension = raw->extension;
        normalized->sec_type = raw->sec_type;
        normalized->verbose.available = 1;
        memcpy(normalized->verbose.unused1, raw->UNUSED1, sizeof(normalized->verbose.unused1));
        memcpy(normalized->verbose.unused2, raw->UNUSED2, sizeof(normalized->verbose.unused2));
        normalized->verbose.unused3 = raw->UNUSED3;
        memcpy(normalized->verbose.unused4, raw->UNUSED4, sizeof(normalized->verbose.unused4));
        memcpy(normalized->verbose.unused5, raw->UNUSED5, sizeof(normalized->verbose.unused5));
        memcpy(normalized->verbose.unused6, raw->UNUSED6, sizeof(normalized->verbose.unused6));
        free(raw);
    }

    return normalized;
}

// BootBlock helpers

int Bootblock_isFFS(const BootBlock* bootblock) {
    // Assuming 'FFS' corresponds to the 0th bit in the DiskType
    return (bootblock->diskType[3] & 0x01);
}

// 0x444F5300	DOS0	Original (OFS)                              0000 0000
// 0x444F5301	DOS1	FastFileSystem (FFS)                        0000 0001
// 0x444F5302	DOS2	International Mode OFS                      0000 0010
// 0x444F5303	DOS3	International Mode FFS                      0000 0011
// 0x444F5304	DOS4	Directory caching International Mode OFS    0000 0100
// 0x444F5305	DOS5	Directory caching International Mode FFS    0000 0101
// 0x444F5306	DOS6	Long Name International Mode OFS            0000 0110
// 0x444F5307	DOS7	Long Name International Mode FFS            0000 0111

void Bootblock_getDiskTypeFlags(const BootBlock* bootblock, int* ffs, int* intl, int* dirc, int* lnfs, int* no_dos) {
    // Ensure parameters are not NULL
    if (ffs && intl && dirc && lnfs && no_dos && bootblock->diskType) {
        if (bootblock->diskType[0] != 'D' || bootblock->diskType[1] != 'O' || bootblock->diskType[2] != 'S') {
            *no_dos = 1;
            return;
        }
        // Extract flags from DiskType[3] (last character)
        *ffs = bootblock->diskType[3] & 0x01;          // Bit 0 (LSB)
        *intl = (bootblock->diskType[3] >> 1) & 0x01;  // Bit 1
        *dirc = (bootblock->diskType[3] >> 2) & 0x01;  // Bit 2
        *lnfs = 0;

        if (*dirc && *intl) {
            *lnfs = 1;
            *dirc = 0;
        } else if (*dirc) {
            *intl = 1;
        }
        *no_dos = 0;
    }
}

void* BootBlock_create(uint8_t dos_type, uint8_t* bootcode, size_t bootcode_size) {
    if (debug) {
        printf("Creating boot block: type=%d, bootcode_size=%d\n", dos_type, bootcode_size);
    }
    BootBlock* instance = calloc(2, sizeof(BootBlock));  // 2 sectors!
    if (instance == NULL) {
        log_message(LOG_ERROR, "Memory allocation failed\n");
        exit(EXIT_FAILURE);
    }
    instance->diskType[0] = 'D';
    instance->diskType[1] = 'O';
    instance->diskType[2] = 'S';
    instance->diskType[3] = dos_type;

    bool make_bootable = bootcode != NULL && bootcode_size > 0;
    if (make_bootable) {
        instance->rootblock = swap_uint32_endian((uint32_t)880);
        memcpy(instance->bootblock_code, bootcode, bootcode_size);
        uint32_t calculated_checksum = adf_bootblock_sum((uint8_t*)instance);
        *(&instance->chksum) = swap_uint32_endian(calculated_checksum);
    }

    return instance;
}

void* DataBlock_create(uint8_t* data, size_t data_size, uint32_t header_key, uint32_t seq_num, uint32_t next_data, int isFFS) {
    if (debug) {
        printf("Creating data block: size=%d, header_key=%d, seq_num=%d, next_data=%d\n", data_size, header_key, seq_num, next_data);
    }
    if (isFFS) {
        DataBlockFFS* instance = calloc(1, sizeof(DataBlockFFS));
        if (instance == NULL) {
            log_message(LOG_ERROR, "Memory allocation failed\n");
            exit(EXIT_FAILURE);
        }
        memcpy(instance->data, data, sizeof(instance->data));
        return instance;
    } else {
        DataBlockOFS* instance = calloc(1, sizeof(DataBlockOFS));
        if (instance == NULL) {
            log_message(LOG_ERROR, "Memory allocation failed\n");
            exit(EXIT_FAILURE);
        }
        instance->type = swap_uint32_endian(T_DATA);
        instance->header_key = swap_uint32_endian(header_key);
        instance->seq_num = swap_uint32_endian(seq_num);
        instance->next_data = swap_uint32_endian(next_data);
        instance->data_size = swap_uint32_endian(data_size);
        memcpy(instance->data, data, sizeof(instance->data));

        uint32_t calculated_checksum = adf_normal_sum((uint8_t*)instance, CHECKSUM_POSITION_IN_COMMON_BLOCK, SECTOR_SIZE);
        *(&instance->chksum) = swap_uint32_endian(calculated_checksum);

        return instance;
    }
}

void* FileHeaderBlock_create(uint32_t* data_blocks, uint32_t header_key, uint32_t high_seq, uint32_t parent, uint32_t extension, uint32_t byte_size, const char* filename) {
    if (debug) {
        printf("Creating file header block: header_key=%d, high_seq=%d, parent=%d, next extension block=%d, byte size=%d\n, filename=%s, ",
               header_key, high_seq, parent, extension, byte_size, filename);
        printf("Hash table: ");
        for (int i = 0; i < high_seq; i++) {
            printf("%d,", data_blocks[i]);
        }
        printf("\n");
    }
    FileHeaderBlock* instance = calloc(1, sizeof(FileHeaderBlock));
    if (instance == NULL) {
        log_message(LOG_ERROR, "Memory allocation failed\n");
        exit(EXIT_FAILURE);
    }
    instance->type = swap_uint32_endian(T_HEADER);
    instance->sec_type = swap_uint32_endian(ST_FILE);
    instance->header_key = swap_uint32_endian(header_key);
    instance->high_seq = swap_uint32_endian(high_seq);
    instance->first_data = high_seq > 0 ? swap_uint32_endian(data_blocks[0]) : 0;
    instance->parent = swap_uint32_endian(parent);
    instance->extension = swap_uint32_endian(extension);
    instance->byte_size = swap_uint32_endian(byte_size);
    size_t filename_length = __min(strlen(filename), sizeof(instance->filename));
    memcpy(instance->filename, filename, filename_length);
    instance->name_len = (uint8_t)filename_length;
    ProtectionFlags pf = {
      .is_readable = 1,
      .is_writable = 1,
      .is_executable = 1,
      .is_deletable = 1,
      .is_hold = 0,
      .is_script = 0,
      .is_pure = 0,
      .is_archived = 0};
    instance->protect = encode_protection_flags(pf);
    AmigaTime at = get_current_amiga_time();
    instance->days = swap_uint32_endian(at.days);
    instance->mins = swap_uint32_endian(at.mins);
    instance->ticks = swap_uint32_endian(at.ticks);

    for (int i = 0; i < high_seq; i++) {
        instance->data_blocks[HASH_TABLE_SIZE - i - 1] = swap_uint32_endian(data_blocks[i]);
    }

    uint32_t calculated_checksum = adf_normal_sum((uint8_t*)instance, CHECKSUM_POSITION_IN_COMMON_BLOCK, SECTOR_SIZE);
    instance->chksum = swap_uint32_endian(calculated_checksum);

    return instance;
}

void* LFNFileHeaderBlock_create(uint32_t* data_blocks, uint32_t header_key, uint32_t high_seq, uint32_t parent, uint32_t extension, uint32_t byte_size, const char* filename) {
    if (debug) {
        printf("Creating LFN file header block: header_key=%d, high_seq=%d, parent=%d, next extension block=%d, byte size=%d, filename=%s\n",
               header_key, high_seq, parent, extension, byte_size, filename);
    }
    LFNFileHeaderBlock* instance = calloc(1, sizeof(LFNFileHeaderBlock));
    if (instance == NULL) {
        log_message(LOG_ERROR, "Memory allocation failed\n");
        exit(EXIT_FAILURE);
    }

    instance->type = swap_uint32_endian(T_HEADER);
    instance->sec_type = swap_uint32_endian(ST_FILE);
    instance->header_key = swap_uint32_endian(header_key);
    instance->high_seq = swap_uint32_endian(high_seq);
    instance->first_data = high_seq > 0 ? swap_uint32_endian(data_blocks[0]) : 0;
    instance->parent = swap_uint32_endian(parent);
    instance->extension = swap_uint32_endian(extension);
    instance->byte_size = swap_uint32_endian(byte_size);

    size_t filename_length = __min(strlen(filename), (size_t)MAX_LFN_NAME_LENGTH);
    instance->NaC[0] = (char)filename_length;
    memcpy(instance->NaC + 1, filename, filename_length);
    instance->NaC[filename_length + 1] = 0;

    ProtectionFlags pf = {
      .is_readable = 1,
      .is_writable = 1,
      .is_executable = 1,
      .is_deletable = 1,
      .is_hold = 0,
      .is_script = 0,
      .is_pure = 0,
      .is_archived = 0};
    instance->protect = encode_protection_flags(pf);
    AmigaTime at = get_current_amiga_time();
    instance->days = swap_uint32_endian(at.days);
    instance->mins = swap_uint32_endian(at.mins);
    instance->ticks = swap_uint32_endian(at.ticks);

    for (int i = 0; i < high_seq; i++) {
        instance->data_blocks[HASH_TABLE_SIZE - i - 1] = swap_uint32_endian(data_blocks[i]);
    }

    uint32_t calculated_checksum = adf_normal_sum((uint8_t*)instance, CHECKSUM_POSITION_IN_COMMON_BLOCK, SECTOR_SIZE);
    instance->chksum = swap_uint32_endian(calculated_checksum);

    return instance;
}

void* DirectoryHeaderBlock_create(uint32_t header_key, uint32_t parent, uint32_t extension, const char* dirname) {
    if (debug) {
        printf("Creating dir header block: header_key=%d, parent=%d, next extension block=%d, dirname=%s\n", header_key, parent, extension, dirname);
    }
    DirectoryHeaderBlock* instance = calloc(1, sizeof(DirectoryHeaderBlock));
    if (instance == NULL) {
        log_message(LOG_ERROR, "Memory allocation failed\n");
        exit(EXIT_FAILURE);
    }

    instance->type = swap_uint32_endian(T_HEADER);
    instance->sec_type = swap_uint32_endian(ST_DIR);
    instance->header_key = swap_uint32_endian(header_key);

    instance->parent = swap_uint32_endian(parent);
    instance->extension = swap_uint32_endian(extension);

    size_t dirname_length = __min(strlen(dirname), (size_t)MAX_NAME_LENGTH);
    memcpy(instance->dirname, dirname, dirname_length);
    instance->dirname[dirname_length] = '\0';
    instance->name_len = (uint8_t)dirname_length;
    ProtectionFlags pf = {
      .is_readable = 1,
      .is_writable = 1,
      .is_executable = 1,
      .is_deletable = 1,
      .is_hold = 0,
      .is_script = 0,
      .is_pure = 0,
      .is_archived = 0};
    instance->protect = encode_protection_flags(pf);
    AmigaTime at = get_current_amiga_time();
    instance->days = swap_uint32_endian(at.days);
    instance->mins = swap_uint32_endian(at.mins);
    instance->ticks = swap_uint32_endian(at.ticks);

    uint32_t calculated_checksum = adf_normal_sum((uint8_t*)instance, CHECKSUM_POSITION_IN_COMMON_BLOCK, SECTOR_SIZE);
    instance->chksum = swap_uint32_endian(calculated_checksum);

    return instance;
}

void* LFNDirectoryHeaderBlock_create(uint32_t header_key, uint32_t parent, uint32_t extension, const char* dirname) {
    if (debug) {
        printf("Creating LFN dir header block: header_key=%d, parent=%d, next extension block=%d, dirname=%s\n", header_key, parent, extension, dirname);
    }
    LFNDirectoryHeaderBlock* instance = calloc(1, sizeof(LFNDirectoryHeaderBlock));
    if (instance == NULL) {
        log_message(LOG_ERROR, "Memory allocation failed\n");
        exit(EXIT_FAILURE);
    }

    instance->type = swap_uint32_endian(T_HEADER);
    instance->sec_type = swap_uint32_endian(ST_DIR);
    instance->header_key = swap_uint32_endian(header_key);
    instance->parent = swap_uint32_endian(parent);
    instance->extension = swap_uint32_endian(extension);

    size_t dirname_length = __min(strlen(dirname), (size_t)MAX_LFN_NAME_LENGTH);
    instance->NaC[0] = (char)dirname_length;
    memcpy(instance->NaC + 1, dirname, dirname_length);

    ProtectionFlags pf = {
      .is_readable = 1,
      .is_writable = 1,
      .is_executable = 1,
      .is_deletable = 1,
      .is_hold = 0,
      .is_script = 0,
      .is_pure = 0,
      .is_archived = 0};
    instance->protect = encode_protection_flags(pf);
    AmigaTime at = get_current_amiga_time();
    instance->days = swap_uint32_endian(at.days);
    instance->mins = swap_uint32_endian(at.mins);
    instance->ticks = swap_uint32_endian(at.ticks);
    instance->NaC[dirname_length + 1] = 0;

    uint32_t calculated_checksum = adf_normal_sum((uint8_t*)instance, CHECKSUM_POSITION_IN_COMMON_BLOCK, SECTOR_SIZE);
    instance->chksum = swap_uint32_endian(calculated_checksum);

    return instance;
}

void* CommentBlock_create(uint32_t block_sector, uint32_t entry_sector, const char* comment) {
    CommentBlock* instance = calloc(1, sizeof(CommentBlock));
    if (instance == NULL) {
        log_message(LOG_ERROR, "Memory allocation failed\n");
        exit(EXIT_FAILURE);
    }

    instance->type = swap_uint32_endian(T_COMMENT);
    instance->header_key = swap_uint32_endian(block_sector);
    instance->entry_header_key = swap_uint32_endian(entry_sector);

    size_t comment_length = __min(strlen(comment), (size_t)MAX_COMMENT_LENGTH);
    instance->comment[0] = (char)comment_length;
    if (comment_length > 0) {
        memcpy(instance->comment + 1, comment, comment_length);
    }

    uint32_t calculated_checksum = adf_normal_sum((uint8_t*)instance, CHECKSUM_POSITION_IN_COMMON_BLOCK, SECTOR_SIZE);
    instance->chksum = swap_uint32_endian(calculated_checksum);

    return instance;
}

void* RootBlock_create(char* diskname, uint32_t bitmap_sector) {
    if (debug) {
        printf("Creating rootblock\n");
    }
    RootBlock* instance = calloc(1, sizeof(RootBlock));
    if (instance == NULL) {
        log_message(LOG_ERROR, "Memory allocation failed\n");
        exit(EXIT_FAILURE);
    }
    instance->type = swap_uint32_endian(T_HEADER);
    instance->sec_type = swap_uint32_endian(ST_ROOT);
    instance->ht_size = swap_uint32_endian(0x48);

    instance->bm_pages[0] = swap_uint32_endian(bitmap_sector);
    instance->bm_flag = swap_uint32_endian(0xffffffff);

    size_t diskname_length = __min(strlen(diskname), sizeof(instance->diskname));
    memcpy(instance->diskname, diskname, diskname_length);
    instance->name_len = (uint8_t)diskname_length;

    AmigaTime at = get_current_amiga_time();

    instance->c_days = swap_uint32_endian(at.days);
    instance->c_mins = swap_uint32_endian(at.mins);
    instance->c_ticks = swap_uint32_endian(at.ticks);

    instance->r_days = swap_uint32_endian(at.days);
    instance->r_mins = swap_uint32_endian(at.mins);
    instance->r_ticks = swap_uint32_endian(at.ticks);

    instance->v_days = swap_uint32_endian(at.days);
    instance->v_mins = swap_uint32_endian(at.mins);
    instance->v_ticks = swap_uint32_endian(at.ticks);

    uint32_t calculated_checksum = adf_normal_sum((uint8_t*)instance, CHECKSUM_POSITION_IN_COMMON_BLOCK, SECTOR_SIZE);
    instance->chksum = swap_uint32_endian(calculated_checksum);

    return instance;
}

void* FileExtensionBlock_create(uint32_t* data_blocks, uint32_t header_key, uint32_t high_seq, uint32_t parent, uint32_t extension) {
    if (debug) {
        printf("Creating file extension block: header_key=%d, high_seq=%d, parent=%d, next extension block=%d\n", header_key, high_seq, parent, extension);
        printf("Hash table: ");
        for (int i = 0; i < high_seq; i++) {
            printf("%d,", data_blocks[i]);
        }
        printf("\n");
    }
    FileExtensionBlock* instance = calloc(1, sizeof(FileExtensionBlock));
    if (instance == NULL) {
        log_message(LOG_ERROR, "Memory allocation failed\n");
        exit(EXIT_FAILURE);
    }
    instance->type = swap_uint32_endian(T_LIST);
    instance->sec_type = swap_uint32_endian(ST_FILE);
    instance->header_key = swap_uint32_endian(header_key);
    instance->high_seq = swap_uint32_endian(high_seq);
    instance->parent = swap_uint32_endian(parent);
    instance->extension = swap_uint32_endian(extension);
    for (int i = 0; i < high_seq; i++) {
        instance->data_blocks[HASH_TABLE_SIZE - i - 1] = swap_uint32_endian(data_blocks[i]);
    }

    uint32_t calculated_checksum = adf_normal_sum((uint8_t*)instance, CHECKSUM_POSITION_IN_COMMON_BLOCK, SECTOR_SIZE);
    *(&instance->chksum) = swap_uint32_endian(calculated_checksum);

    return instance;
}

// Function to parse DirectoryCacheBlock from raw data
void* DirectoryCacheBlock_new(uint8_t* sector_data) {
    // Sanity check for input data
    // Allocate memory for DirectoryCacheBlock
    DirectoryCacheBlock* block = malloc(SECTOR_SIZE);
    if (!block) {
        log_message(LOG_ERROR, "Memory allocation failed\n");
        return NULL;
    }

    // Copy the fixed part of the block from raw data
    memcpy(block, sector_data, 6 * sizeof(uint32_t));

    // Move the raw_data pointer past the fixed block part
    sector_data += 6 * sizeof(uint32_t);

    // Allocate memory for DirectoryCacheBlockEntry records
    int records = swap_uint32_endian(block->records_nb);
    block->records = malloc(records * SECTOR_SIZE);
    if (!block->records) {
        log_message(LOG_ERROR, "Memory allocation for entries failed\n");
        free(block);
        return NULL;
    }

    // Parse each DirectoryCacheBlockEntry
    for (uint32_t i = 0; i < records; i++) {
        DirectoryCacheBlockEntry* entry = &block->records[i];

        // Copy the fixed part of DirectoryCacheBlockEntry
        memcpy(entry, sector_data, sizeof(uint32_t) * 5 + sizeof(uint16_t) * 3 + sizeof(uint8_t) * 2);

        sector_data += sizeof(uint32_t) * 4 + sizeof(uint16_t) * 3 + sizeof(uint8_t) * 2;

        // Allocate memory for name and copy it
        entry->name = malloc(entry->name_len + 1);  // +1 for null terminator
        if (!entry->name) {
            log_message(LOG_ERROR, "Memory allocation for name failed\n");
            free(block->records);
            free(block);
            return NULL;
        }
        memcpy(entry->name, sector_data, entry->name_len);
        entry->name[entry->name_len] = '\0';  // Null-terminate the string
        sector_data += entry->name_len + 1;

        // Allocate memory for comment and copy it
        uint8_t comm_len = (uint8_t)*(sector_data - 1);
        entry->comment = malloc(comm_len + 1);  // +1 for null terminator
        if (!entry->comment) {
            log_message(LOG_ERROR, "Memory allocation for comment failed\n");
            free(entry->name);
            free(block->records);
            free(block);
            return NULL;
        }
        memcpy(entry->comment, sector_data, comm_len);
        entry->comment[comm_len] = '\0';  // Null-terminate the string
        sector_data += comm_len;
        if ((uintptr_t)sector_data % 2 == 1) {
            sector_data += 1;
        }
    }

    return block;
}

// Free function to release allocated memory for DirectoryCacheBlock
void DirectoryCacheBlock_free(DirectoryCacheBlock* block) {
    if (block) {
        // Free each record's dynamically allocated name and comment
        for (uint32_t i = 0; i < swap_uint32_endian(block->records_nb); i++) {
            free(block->records[i].name);
            free(block->records[i].comment);
        }
        // Free the records array
        free(block->records);
        // Free the block itself
        free(block);
    }
}