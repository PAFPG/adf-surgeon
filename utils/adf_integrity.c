#include <stdio.h>
#include <string.h>
#include <time.h>

#include "memwatch.h"
#include "adf_checksums.h"
#include "adf_integrity.h"
#include "adf_links.h"
#include "blocks.h"
#include "utils.h"

static void add_problem(AdfEntryIntegrity* integrity, uint32_t sector, const char* block_type,
                        const char* field_name, const char* problem) {
    AdfIntegrityProblem entry = {0};

    entry.sector = sector;
    strncpy(entry.block_type, block_type, sizeof(entry.block_type) - 1);
    strncpy(entry.field_name, field_name, sizeof(entry.field_name) - 1);
    strncpy(entry.problem, problem, sizeof(entry.problem) - 1);
    struct_vector_push(&integrity->problems, &entry);
}

static void add_sector_problem(AdfEntryIntegrity* integrity, uint32_t sector, const char* block_type,
                               const char* field_name, const char* problem) {
    add_problem(integrity, sector, block_type, field_name, problem);
}

static bool are_amiga_date_components_valid(uint32_t days, uint32_t mins, uint32_t ticks) {
    return days < 49710 && mins < 1440 && ticks < 3000 && (days || mins || ticks);
}

static bool amiga_date_is_not_in_future(uint32_t days, uint32_t mins, uint32_t ticks) {
    time_t     now = time(NULL);
    struct tm* local_now = localtime(&now);
    DateTime   current_date;
    AmigaTime  current_amiga_time;

    if (!local_now) {
        return false;
    }

    current_date.day = local_now->tm_mday;
    current_date.month = local_now->tm_mon + 1;
    current_date.year = local_now->tm_year + 1900;
    current_date.hour = local_now->tm_hour;
    current_date.minute = local_now->tm_min;
    current_date.second = local_now->tm_sec;
    current_date.millisecond = 999;
    if (!datetime_to_amiga_time(&current_date, &current_amiga_time)) {
        return false;
    }

    return days < current_amiga_time.days ||
           (days == current_amiga_time.days && mins < current_amiga_time.mins) ||
           (days == current_amiga_time.days && mins == current_amiga_time.mins &&
            ticks <= current_amiga_time.ticks);
}

bool adf_is_amiga_date_valid(uint32_t days_be, uint32_t mins_be, uint32_t ticks_be) {
    uint32_t days = swap_uint32_endian(days_be);
    uint32_t mins = swap_uint32_endian(mins_be);
    uint32_t ticks = swap_uint32_endian(ticks_be);

    return are_amiga_date_components_valid(days, mins, ticks) &&
           amiga_date_is_not_in_future(days, mins, ticks);
}

bool adf_is_valid_ofs_data_block(const ADF_File* adf, uint32_t sector) {
    if (!adf || !adf_is_sector_num_valid_quiet(adf, sector, 2)) {
        return false;
    }

    uint8_t* sector_data = adf->data + sector * SECTOR_SIZE;
    if (!is_sector_type_data(sector_data) ||
        !adf_is_block_checksum_valid(sector_data, CHECKSUM_POSITION_IN_COMMON_BLOCK)) {
        return false;
    }

    const DataBlockOFS* block = (const DataBlockOFS*)sector_data;
    uint32_t            header_sector = swap_uint32_endian(block->header_key);
    uint32_t            sequence = swap_uint32_endian(block->seq_num);
    uint32_t            data_size = swap_uint32_endian(block->data_size);
    uint32_t            next_data = swap_uint32_endian(block->next_data);

    if (!adf_is_sector_num_valid_quiet(adf, header_sector, 2) ||
        sequence == 0 || sequence >= adf->num_sectors ||
        data_size == 0 || data_size > OFS_DATA_SIZE ||
        (next_data != 0 && !adf_is_sector_num_valid_quiet(adf, next_data, 2))) {
        return false;
    }

    uint8_t*               header_data = adf->data + header_sector * SECTOR_SIZE;
    const FileHeaderBlock* header = (const FileHeaderBlock*)header_data;
    return is_sector_type_header(header_data) &&
           is_sector_secondary_type_file_header(header_data) &&
           swap_uint32_endian(header->header_key) == header_sector;
}

static bool is_used_in_bam(const ADF_File* adf, uint32_t sector) {
    return adf->bitmap_block != NULL && !adf_is_block_free_in_bitmap(adf->bitmap_block, sector);
}

static void validate_bam_sector(const ADF_File* adf, uint32_t sector, const char* block_type,
                                bool should_be_used, AdfEntryIntegrity* integrity) {
    bool is_used = is_used_in_bam(adf, sector);

    if (is_used != should_be_used) {
        integrity->bam = false;
        add_sector_problem(integrity, sector, block_type, "BAM",
                           should_be_used ? "block marked free" : "block marked used");
    }
}

static bool validate_parent(const ADF_File* adf, uint32_t header_sector, const char* header_type,
                            uint32_t parent, AdfEntryIntegrity* integrity) {
    if (parent == (uint32_t)adf->rootblock_sector) {
        return true;
    }
    if (!adf_is_sector_num_valid_quiet(adf, parent, 2)) {
        add_problem(integrity, header_sector, header_type, "parent", "sector invalid");
        return false;
    }

    int parent_type = adf_categorize_sector(adf, parent);
    if (parent_type == SECTOR_IS_DIR_HEADER || parent_type == SECTOR_IS_FILE_HEADER) {
        return true;
    }
    add_problem(integrity, header_sector, header_type, "parent", "not a directory, file header, or root block");
    return false;
}

static size_t validate_ofs_data_block(const ADF_File* adf, uint32_t sector, uint32_t header_sector,
                                      bool should_be_used, AdfEntryIntegrity* integrity) {
    if (!adf_is_sector_num_valid_quiet(adf, sector, 2) || !is_sector_type_data(adf->data + sector * SECTOR_SIZE)) {
        integrity->blocks = false;
        add_sector_problem(integrity, sector, "OFS Data Block", "type", "invalid");
        return 0;
    }

    DataBlockOFS* block = Block_new_sector(sizeof(DataBlockOFS), adf, sector);
    if (!adf_is_block_checksum_valid(adf->data + sector * SECTOR_SIZE, CHECKSUM_POSITION_IN_COMMON_BLOCK)) {
        integrity->blocks = false;
        add_sector_problem(integrity, sector, "OFS Data Block", "checksum", "invalid");
    }
    if (swap_uint32_endian(block->header_key) != header_sector) {
        integrity->blocks = false;
        add_sector_problem(integrity, sector, "OFS Data Block", "header key", "invalid");
    }
    uint32_t sequence = swap_uint32_endian(block->seq_num);
    if (sequence == 0 || sequence >= adf->num_sectors) {
        integrity->blocks = false;
        add_sector_problem(integrity, sector, "OFS Data Block", "sequence number", "invalid");
    }
    uint32_t data_size = swap_uint32_endian(block->data_size);
    if (data_size == 0 || data_size > OFS_DATA_SIZE) {
        integrity->blocks = false;
        add_sector_problem(integrity, sector, "OFS Data Block", "size", "invalid");
    }
    uint32_t next_data = swap_uint32_endian(block->next_data);
    if (next_data != 0 && !adf_is_sector_num_valid_quiet(adf, next_data, 2)) {
        integrity->blocks = false;
        add_sector_problem(integrity, sector, "OFS Data Block", "next block", "invalid");
    }
    validate_bam_sector(adf, sector, "OFS Data Block", should_be_used, integrity);
    free(block);
    return data_size;
}

static void validate_file_blocks(const ADF_File* adf, uint32_t owner_header_sector,
                                 uint32_t source_sector, const char* source_type,
                                 uint32_t* data_blocks, uint32_t high_seq, AdfEntryIntegrity* integrity,
                                 bool should_be_used, size_t* block_count, size_t* data_size) {
    if (high_seq > HASH_TABLE_SIZE) {
        integrity->blocks = false;
        add_problem(integrity, source_sector, source_type, "high sequence", "exceeds data block table");
        return;
    }
    for (size_t index = HASH_TABLE_SIZE; index > HASH_TABLE_SIZE - high_seq; --index) {
        uint32_t sector = swap_uint32_endian(data_blocks[index - 1]);
        if (!adf_is_sector_num_valid_quiet(adf, sector, 2)) {
            integrity->blocks = false;
            add_problem(integrity, source_sector, source_type, "data block pointer", "invalid");
            continue;
        }
        (*block_count)++;
        if (adf->is_ffs) {
            validate_bam_sector(adf, sector, "FFS Data Block", should_be_used, integrity);
            *data_size += SECTOR_SIZE;
        } else {
            *data_size += validate_ofs_data_block(adf, sector, owner_header_sector, should_be_used, integrity);
        }
    }
}

void adf_entry_integrity_init(AdfEntryIntegrity* integrity) {
    memset(integrity, 0, sizeof(*integrity));
    integrity->file_or_dir_header = true;
    integrity->parent = true;
    integrity->date = true;
    integrity->file_extension = true;
    integrity->blocks = true;
    integrity->bam = true;
    struct_vector_init(&integrity->problems, sizeof(AdfIntegrityProblem));
}

void adf_entry_integrity_cleanup(AdfEntryIntegrity* integrity) {
    struct_vector_cleanup(&integrity->problems);
}

bool adf_entry_can_be_undeleted(const DirectoryEntry* entry, const AdfEntryIntegrity* integrity) {
    return entry->is_deleted && !adf_entry_is_link(entry) && integrity->file_or_dir_header && integrity->parent &&
           (entry->is_dir || (integrity->file_extension && integrity->blocks));
}

bool adf_entry_can_be_relocated(const DirectoryEntry* entry, const AdfEntryIntegrity* integrity) {
    return entry->is_deleted && !adf_entry_is_link(entry) && integrity->file_or_dir_header && !integrity->parent &&
           (entry->is_dir || (integrity->file_extension && integrity->blocks));
}

void adf_validate_directory_entry_integrity(const ADF_File* adf, const DirectoryEntry* entry, AdfEntryIntegrity* integrity) {
    uint32_t header_sector;

    adf_entry_integrity_init(integrity);
    if (!adf_is_sector_num_valid_quiet(adf, entry->sector, 2)) {
        integrity->file_or_dir_header = false;
        add_problem(integrity, entry->sector, "Entry Header", "sector", "invalid");
        return;
    }

    bool should_be_used = !entry->is_deleted;
    header_sector = entry->sector;
    if (adf_entry_is_link(entry)) {
        int target_type;

        if (!adf_is_sector_num_valid_quiet(adf, entry->link_target_sector, 2)) {
            integrity->file_or_dir_header = false;
            add_problem(integrity, entry->sector, "Link", "target", "invalid");
            return;
        }
        if (!adf_is_block_checksum_valid(adf->data + entry->sector * SECTOR_SIZE, CHECKSUM_POSITION_IN_COMMON_BLOCK)) {
            integrity->file_or_dir_header = false;
            add_problem(integrity, entry->sector, "Link", "checksum", "invalid");
        }
        validate_bam_sector(adf, entry->sector, "Link", should_be_used, integrity);

        header_sector = entry->link_target_sector;
        target_type = adf_categorize_sector(adf, header_sector);
        if ((entry->is_dir && target_type != SECTOR_IS_DIR_HEADER) ||
            (!entry->is_dir && target_type != SECTOR_IS_FILE_HEADER)) {
            integrity->file_or_dir_header = false;
            add_problem(integrity, header_sector, "Link", "target type", "invalid");
            return;
        }
    }
    if (entry->is_dir) {
        DirectoryHeaderBlockN* header = DirectoryHeaderBlock_new(adf, header_sector);
        if (header == NULL) {
            integrity->file_or_dir_header = false;
            add_problem(integrity, header_sector, "Directory Header", "type", "invalid");
            return;
        }
        uint32_t days = header->days;
        uint32_t mins = header->mins;
        uint32_t ticks = header->ticks;
        validate_bam_sector(adf, header_sector, "Directory Header", should_be_used, integrity);
        if (!adf_is_block_checksum_valid(adf->data + header_sector * SECTOR_SIZE, CHECKSUM_POSITION_IN_COMMON_BLOCK)) {
            integrity->file_or_dir_header = false;
            add_problem(integrity, header_sector, "Directory Header", "checksum", "invalid");
        }
        if (!adf_is_amiga_date_valid(days, mins, ticks)) {
            integrity->date = false;
            add_problem(integrity, header_sector, "Directory Header", "date", "invalid");
        }
        integrity->parent = validate_parent(adf, header_sector, "Directory Header", swap_uint32_endian(header->parent), integrity);
        free(header);
        return;
    }

    FileHeaderBlockN* header = FileHeaderBlock_new(adf, header_sector);
    if (header == NULL) {
        integrity->file_or_dir_header = false;
        add_problem(integrity, header_sector, "File Header", "type", "invalid");
        return;
    }
    uint32_t days = header->days;
    uint32_t mins = header->mins;
    uint32_t ticks = header->ticks;
    validate_bam_sector(adf, header_sector, "File Header", should_be_used, integrity);
    uint32_t high_seq = swap_uint32_endian(header->high_seq);
    uint32_t byte_size = swap_uint32_endian(header->byte_size);
    size_t   block_count = 0;
    size_t   data_size = 0;
    if (!adf_is_block_checksum_valid(adf->data + header_sector * SECTOR_SIZE, CHECKSUM_POSITION_IN_COMMON_BLOCK)) {
        integrity->file_or_dir_header = false;
        add_problem(integrity, header_sector, "File Header", "checksum", "invalid");
    }
    if (byte_size >= CYLINDER_SIZE * CYLINDERS * (adf->is_hd ? 2 : 1)) {
        integrity->file_or_dir_header = false;
        add_problem(integrity, header_sector, "File Header", "file size", "invalid");
    }
    if (!adf_is_amiga_date_valid(days, mins, ticks)) {
        integrity->date = false;
        add_problem(integrity, header_sector, "File Header", "date", "invalid");
    }
    integrity->parent = validate_parent(adf, header_sector, "File Header", swap_uint32_endian(header->parent), integrity);
    if (byte_size > 0 && !adf_is_sector_num_valid_quiet(adf, swap_uint32_endian(header->first_data), 2)) {
        integrity->blocks = false;
        add_problem(integrity, header_sector, "File Header", "first data block", "invalid");
    }
    validate_file_blocks(adf, header_sector, header_sector, "File Header",
                         header->data_blocks, high_seq, integrity, should_be_used, &block_count, &data_size);

    uint32_t extension = swap_uint32_endian(header->extension);
    free(header);
    size_t extension_count = 0;
    while (extension != 0) {
        if (extension_count++ >= adf->num_sectors || !adf_is_sector_num_valid_quiet(adf, extension, 2) || adf_categorize_sector(adf, extension) != SECTOR_IS_FILE_EXTENSION_BLOCK) {
            integrity->file_extension = false;
            add_problem(integrity, header_sector, "File Header", "extension", "invalid");
            break;
        }
        FileExtensionBlock* block = Block_new_sector(sizeof(FileExtensionBlock), adf, extension);
        if (!adf_is_block_checksum_valid(adf->data + extension * SECTOR_SIZE, CHECKSUM_POSITION_IN_COMMON_BLOCK) ||
            swap_uint32_endian(block->parent) != header_sector) {
            integrity->file_extension = false;
            add_sector_problem(integrity, extension, "File Extension", "checksum or parent", "invalid");
        }
        validate_bam_sector(adf, extension, "File Extension", should_be_used, integrity);
        validate_file_blocks(adf, header_sector, extension, "File Extension",
                             block->data_blocks, swap_uint32_endian(block->high_seq), integrity, should_be_used, &block_count, &data_size);
        extension = swap_uint32_endian(block->extension);
        free(block);
    }
    if ((adf->is_ffs && block_count != ((size_t)byte_size + SECTOR_SIZE - 1) / SECTOR_SIZE) || (!adf->is_ffs && data_size != byte_size)) {
        integrity->blocks = false;
        add_problem(integrity, header_sector, "File Header", "file size", "does not match referenced data blocks");
    }
}
