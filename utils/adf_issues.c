#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "adf_integrity.h"
#include "adf_issues.h"
#include "blocks.h"
#include "common.h"
#include "constants.h"
#include "utils.h"

#define ADF_ISSUE_MAX_BITMAP_SECTORS ((SECTOR_SIZE - sizeof(uint32_t)) * 8u + 2u)

typedef struct
{
    uint32_t target_sector;
    vector_t owners;
} AdfIssueReference;

typedef struct
{
    AdfIssueReference* items;
    size_t             size;
    size_t             capacity;
} AdfIssueReferences;

typedef struct
{
    const ADF_File*    adf;
    AdfIssueList*      issues;
    AdfIssueReferences references;
    vector_t           visited;
    int                failed;
} AdfIssueScan;

typedef struct
{
    uint32_t days;
    uint32_t mins;
    uint32_t ticks;
} AdfDateValue;

static uint32_t read_be32(const uint8_t* data) {
    return swap_uint32_ptr_endian(data);
}

static const uint8_t* sector_data(const ADF_File* adf, uint32_t sector) {
    if (!adf || !adf->data || sector >= adf->num_sectors) {
        return NULL;
    }
    return adf->data + (size_t)sector * SECTOR_SIZE;
}

static int valid_data_sector(const ADF_File* adf, uint32_t sector) {
    return sector >= 2 && sector < adf->num_sectors;
}

static int valid_root_candidate(const ADF_File* adf, uint32_t sector) {
    const uint8_t* data = sector_data(adf, sector);
    return data && read_be32(data + SECTOR_SIZE - sizeof(uint32_t)) == (uint32_t)ST_ROOT;
}

static int nonzero_bytes(const uint8_t* data, size_t offset, size_t length) {
    for (size_t index = 0; index < length; ++index) {
        if (data[offset + index] != 0) {
            return 1;
        }
    }
    return 0;
}

static int issue_is_same(const AdfIssue* issue, AdfIssueCode code, uint32_t sector,
                         uint32_t related_sector, uint32_t value) {
    return issue->code == code && issue->sector == sector &&
           issue->related_sector == related_sector && issue->value == value;
}

void adf_issue_list_init(AdfIssueList* issues) {
    if (!issues) {
        return;
    }
    issues->items = NULL;
    issues->size = 0;
    issues->capacity = 0;
}

void adf_issue_list_cleanup(AdfIssueList* issues) {
    if (!issues) {
        return;
    }
    if (issues->items) {
        free(issues->items);
    }
    issues->items = NULL;
    issues->size = 0;
    issues->capacity = 0;
}

int adf_issue_list_add(AdfIssueList* issues, AdfIssueCode code, uint32_t sector,
                       uint32_t related_sector, uint32_t value) {
    AdfIssue* next;
    size_t    next_capacity;

    if (!issues) {
        return 0;
    }
    for (size_t index = 0; index < issues->size; ++index) {
        if (issue_is_same(&issues->items[index], code, sector, related_sector, value)) {
            return 1;
        }
    }

    if (issues->size == issues->capacity) {
        next_capacity = issues->capacity == 0 ? 16 : issues->capacity * 2;
        next = realloc(issues->items, next_capacity * sizeof(*next));
        if (!next) {
            return 0;
        }
        issues->items = next;
        issues->capacity = next_capacity;
    }

    issues->items[issues->size].code = code;
    issues->items[issues->size].sector = sector;
    issues->items[issues->size].related_sector = related_sector;
    issues->items[issues->size].value = value;
    issues->items[issues->size].repairable = adf_issue_code_is_repairable(code);
    issues->size++;
    return 1;
}

static void add_issue(AdfIssueScan* scan, AdfIssueCode code, uint32_t sector,
                      uint32_t related_sector, uint32_t value) {
    if (!adf_issue_list_add(scan->issues, code, sector, related_sector, value)) {
        scan->failed = 1;
    }
}

static void references_init(AdfIssueReferences* references) {
    references->items = NULL;
    references->size = 0;
    references->capacity = 0;
}

static void references_cleanup(AdfIssueReferences* references) {
    if (!references) {
        return;
    }
    for (size_t index = 0; index < references->size; ++index) {
        vector_cleanup(&references->items[index].owners);
    }
    if (references->items) {
        free(references->items);
    }
    references->items = NULL;
    references->size = 0;
    references->capacity = 0;
}

static AdfIssueReference* find_reference(AdfIssueReferences* references, uint32_t target_sector) {
    for (size_t index = 0; index < references->size; ++index) {
        if (references->items[index].target_sector == target_sector) {
            return &references->items[index];
        }
    }
    return NULL;
}

static void track_reference(AdfIssueScan* scan, uint32_t owner_sector, uint32_t target_sector) {
    AdfIssueReference* reference;
    AdfIssueReference* next;
    size_t             next_capacity;

    if (target_sector == 0) {
        return;
    }
    reference = find_reference(&scan->references, target_sector);
    if (!reference) {
        if (scan->references.size == scan->references.capacity) {
            next_capacity = scan->references.capacity == 0 ? 16 : scan->references.capacity * 2;
            next = realloc(scan->references.items, next_capacity * sizeof(*next));
            if (!next) {
                scan->failed = 1;
                return;
            }
            scan->references.items = next;
            scan->references.capacity = next_capacity;
        }
        reference = &scan->references.items[scan->references.size++];
        reference->target_sector = target_sector;
        vector_init(&reference->owners);
    }
    if (!vector_contains(&reference->owners, owner_sector) &&
        vector_push(&reference->owners, owner_sector) != 0) {
        scan->failed = 1;
    }
}

static int mark_visited(AdfIssueScan* scan, uint32_t sector) {
    if (vector_contains(&scan->visited, sector)) {
        return 0;
    }
    if (vector_push(&scan->visited, sector) != 0) {
        scan->failed = 1;
        return 0;
    }
    return 1;
}

static int block_type(const uint8_t* data) {
    return (int)read_be32(data + offsetof(RootBlock, type));
}

static uint32_t secondary_type(const uint8_t* data) {
    return read_be32(data + SECTOR_SIZE - sizeof(uint32_t));
}

static int is_directory_data(const uint8_t* data) {
    return block_type(data) == T_HEADER && secondary_type(data) == (uint32_t)ST_DIR;
}

static int is_file_data(const uint8_t* data) {
    return block_type(data) == T_HEADER && secondary_type(data) == (uint32_t)ST_FILE;
}

static int is_file_extension_data(const uint8_t* data) {
    return block_type(data) == T_LIST && secondary_type(data) == (uint32_t)ST_FILE;
}

static void validate_common_block(AdfIssueScan* scan, uint32_t sector) {
    const uint8_t* data = sector_data(scan->adf, sector);
    uint32_t       type;
    uint32_t       sec_type;

    if (!data || !valid_data_sector(scan->adf, sector)) {
        return;
    }

    type = read_be32(data);
    sec_type = secondary_type(data);
    if ((type == T_HEADER || type == T_LIST || (type == T_DATA && !scan->adf->is_ffs)) &&
        !adf_is_block_checksum_valid((uint8_t*)data, CHECKSUM_POSITION_IN_COMMON_BLOCK)) {
        add_issue(scan, ADF_ISSUE_WRONG_CHECKSUM, sector, sector, type);
    }
    if ((type == T_HEADER || type == T_LIST) && sec_type != ST_ROOT && sec_type != ST_DIR &&
        sec_type != (uint32_t)ST_FILE && sec_type != (uint32_t)ST_LSOFT &&
        sec_type != (uint32_t)ST_LDIR && sec_type != (uint32_t)ST_LFILE) {
        add_issue(scan, ADF_ISSUE_UNKNOWN_SECTYPE, sector, sector, sec_type);
    }
}

static void validate_root_unused(AdfIssueScan* scan, uint32_t sector, const uint8_t* data) {
    int invalid = read_be32(data + offsetof(RootBlock, header_key)) != 0 ||
                  read_be32(data + offsetof(RootBlock, high_seq)) != 0 ||
                  read_be32(data + offsetof(RootBlock, first_data)) != 0 ||
                  nonzero_bytes(data, offsetof(RootBlock, UNUSED1), sizeof(((RootBlock*)0)->UNUSED1)) ||
                  nonzero_bytes(data, offsetof(RootBlock, UNUSED2), sizeof(((RootBlock*)0)->UNUSED2)) ||
                  nonzero_bytes(data, offsetof(RootBlock, UNUSED3), sizeof(((RootBlock*)0)->UNUSED3)) ||
                  read_be32(data + offsetof(RootBlock, next_hash)) != 0 ||
                  read_be32(data + offsetof(RootBlock, parent_dir)) != 0;
    if (invalid) {
        add_issue(scan, ADF_ISSUE_ROOT_UNUSED_NOT_ZERO, sector, sector, 0);
    }
}

static void validate_directory_unused(AdfIssueScan* scan, uint32_t sector, const uint8_t* data) {
    int invalid;
    if (scan->adf->is_lnfs) {
        invalid = nonzero_bytes(data, offsetof(LFNDirectoryHeaderBlock, UNUSED1), sizeof(((LFNDirectoryHeaderBlock*)0)->UNUSED1)) ||
                  nonzero_bytes(data, offsetof(LFNDirectoryHeaderBlock, UNUSED2), sizeof(((LFNDirectoryHeaderBlock*)0)->UNUSED2)) ||
                  nonzero_bytes(data, offsetof(LFNDirectoryHeaderBlock, UNUSED3), sizeof(((LFNDirectoryHeaderBlock*)0)->UNUSED3)) ||
                  nonzero_bytes(data, offsetof(LFNDirectoryHeaderBlock, UNUSED4), sizeof(((LFNDirectoryHeaderBlock*)0)->UNUSED4)) ||
                  nonzero_bytes(data, offsetof(LFNDirectoryHeaderBlock, UNUSED5), sizeof(((LFNDirectoryHeaderBlock*)0)->UNUSED5)) ||
                  nonzero_bytes(data, offsetof(LFNDirectoryHeaderBlock, UNUSED6), sizeof(((LFNDirectoryHeaderBlock*)0)->UNUSED6));
    } else {
        invalid = nonzero_bytes(data, offsetof(DirectoryHeaderBlock, UNUSED1), sizeof(((DirectoryHeaderBlock*)0)->UNUSED1)) ||
                  nonzero_bytes(data, offsetof(DirectoryHeaderBlock, UNUSED2), sizeof(((DirectoryHeaderBlock*)0)->UNUSED2)) ||
                  nonzero_bytes(data, offsetof(DirectoryHeaderBlock, UNUSED3), sizeof(((DirectoryHeaderBlock*)0)->UNUSED3)) ||
                  nonzero_bytes(data, offsetof(DirectoryHeaderBlock, UNUSED4), sizeof(((DirectoryHeaderBlock*)0)->UNUSED4)) ||
                  nonzero_bytes(data, offsetof(DirectoryHeaderBlock, UNUSED5), sizeof(((DirectoryHeaderBlock*)0)->UNUSED5)) ||
                  nonzero_bytes(data, offsetof(DirectoryHeaderBlock, UNUSED6), sizeof(((DirectoryHeaderBlock*)0)->UNUSED6));
    }
    if (invalid) {
        add_issue(scan, ADF_ISSUE_USERDIR_UNUSED_NOT_ZERO, sector, sector, 0);
    }
}

static void validate_file_unused(AdfIssueScan* scan, uint32_t sector, const uint8_t* data) {
    int invalid;
    if (scan->adf->is_lnfs) {
        invalid = read_be32(data + offsetof(LFNFileHeaderBlock, data_size)) != 0 ||
                  nonzero_bytes(data, offsetof(LFNFileHeaderBlock, UNUSED1), sizeof(((LFNFileHeaderBlock*)0)->UNUSED1)) ||
                  nonzero_bytes(data, offsetof(LFNFileHeaderBlock, UNUSED2), sizeof(((LFNFileHeaderBlock*)0)->UNUSED2)) ||
                  nonzero_bytes(data, offsetof(LFNFileHeaderBlock, UNUSED3), sizeof(((LFNFileHeaderBlock*)0)->UNUSED3)) ||
                  nonzero_bytes(data, offsetof(LFNFileHeaderBlock, UNUSED4), sizeof(((LFNFileHeaderBlock*)0)->UNUSED4));
    } else {
        invalid = read_be32(data + offsetof(FileHeaderBlock, data_size)) != 0 ||
                  nonzero_bytes(data, offsetof(FileHeaderBlock, UNUSED1), sizeof(((FileHeaderBlock*)0)->UNUSED1)) ||
                  nonzero_bytes(data, offsetof(FileHeaderBlock, UNUSED2), sizeof(((FileHeaderBlock*)0)->UNUSED2)) ||
                  nonzero_bytes(data, offsetof(FileHeaderBlock, UNUSED3), sizeof(((FileHeaderBlock*)0)->UNUSED3)) ||
                  nonzero_bytes(data, offsetof(FileHeaderBlock, UNUSED4), sizeof(((FileHeaderBlock*)0)->UNUSED4)) ||
                  read_be32(data + offsetof(FileHeaderBlock, real_entry)) != 0 ||
                  nonzero_bytes(data, offsetof(FileHeaderBlock, UNUSED5), sizeof(((FileHeaderBlock*)0)->UNUSED5));
    }
    if (invalid) {
        add_issue(scan, ADF_ISSUE_FILEHEADER_UNUSED_NOT_ZERO, sector, sector, 0);
    }
}

static void validate_filelist_unused(AdfIssueScan* scan, uint32_t sector, const uint8_t* data) {
    int invalid = nonzero_bytes(data, offsetof(FileExtensionBlock, UNUSED1), sizeof(((FileExtensionBlock*)0)->UNUSED1)) ||
                  nonzero_bytes(data, offsetof(FileExtensionBlock, UNUSED2), sizeof(((FileExtensionBlock*)0)->UNUSED2)) ||
                  nonzero_bytes(data, offsetof(FileExtensionBlock, info), sizeof(((FileExtensionBlock*)0)->info)) ||
                  nonzero_bytes(data, offsetof(FileExtensionBlock, UNUSED3), sizeof(((FileExtensionBlock*)0)->UNUSED3));
    if (invalid) {
        add_issue(scan, ADF_ISSUE_FILELIST_UNUSED_NOT_ZERO, sector, sector, 0);
    }
}

static uint8_t entry_name_length(const uint8_t* data, int is_lnfs) {
    if (is_lnfs) {
        return data[offsetof(LFNFileHeaderBlock, NaC)];
    }
    return data[offsetof(FileHeaderBlock, name_len)];
}

static uint8_t entry_comment_length(const uint8_t* data, int is_lnfs) {
    if (is_lnfs) {
        size_t nac_offset = offsetof(LFNFileHeaderBlock, NaC);
        size_t name_length = data[nac_offset];
        if (name_length + 1 >= sizeof(((LFNFileHeaderBlock*)0)->NaC)) {
            return UINT8_MAX;
        }
        return data[nac_offset + name_length + 1];
    }
    return data[offsetof(FileHeaderBlock, comm_len)];
}

static uint8_t hash_name_from_sector(const uint8_t* data, int is_intl, int is_lnfs) {
    char        name[MAX_LFN_NAME_LENGTH + 1] = {0};
    const char* name_data;
    size_t      length;

    if (is_lnfs) {
        name_data = data + offsetof(LFNFileHeaderBlock, NaC) + 1;
        length = data[offsetof(LFNFileHeaderBlock, NaC)];
        if (length > MAX_LFN_NAME_LENGTH) {
            length = MAX_LFN_NAME_LENGTH;
        }
    } else {
        name_data = data + offsetof(FileHeaderBlock, filename);
        length = entry_name_length(data, 0);
        if (length > MAX_NAME_LENGTH) {
            length = MAX_NAME_LENGTH;
        }
    }
    memcpy(name, name_data, length);
    return adf_hash_name(name, is_intl);
}

static uint32_t hash_chain(const uint8_t* data) {
    if (is_directory_data(data)) {
        return read_be32(data + offsetof(DirectoryHeaderBlock, hash_chain));
    }
    return read_be32(data + offsetof(FileHeaderBlock, hash_chain));
}

static void scan_reachable_block(AdfIssueScan* scan, uint32_t sector, uint32_t expected_parent,
                                 int root_block);

static void scan_hash_table(AdfIssueScan* scan, uint32_t container_sector, const uint8_t* data,
                            int root_block, int directory_block) {
    size_t       table_offset = root_block ? offsetof(RootBlock, ht) : offsetof(DirectoryHeaderBlock, ht);
    AdfIssueCode table_loop_code = root_block ? ADF_ISSUE_ROOT_HASHTABLE_LOOP : ADF_ISSUE_USERDIR_HASHTABLE_LOOP;
    AdfIssueCode chain_loop_code = directory_block ? ADF_ISSUE_USERDIR_HASHCHAIN_LOOP : ADF_ISSUE_FILEHEADER_HASHCHAIN_LOOP;

    for (size_t bucket = 0; bucket < HASH_TABLE_SIZE; ++bucket) {
        uint32_t current = read_be32(data + table_offset + bucket * sizeof(uint32_t));
        vector_t chain_seen;
        vector_init(&chain_seen);
        if (current != 0) {
            track_reference(scan, container_sector, current);
        }

        while (current != 0) {
            const uint8_t* entry_data;
            uint32_t       next;
            uint8_t        actual_bucket;

            if (!valid_data_sector(scan->adf, current)) {
                add_issue(scan, ADF_ISSUE_BLOCK_OUT_OF_BOUNDS, container_sector, current, current);
                break;
            }
            if (vector_contains(&chain_seen, current)) {
                add_issue(scan, chain_loop_code, container_sector, current, current);
                break;
            }
            if (vector_push(&chain_seen, current) != 0) {
                scan->failed = 1;
                break;
            }
            if (current == container_sector) {
                add_issue(scan, table_loop_code, container_sector, current, current);
            }

            entry_data = sector_data(scan->adf, current);
            if (!entry_data) {
                break;
            }
            actual_bucket = hash_name_from_sector(entry_data, scan->adf->is_intl, scan->adf->is_lnfs);
            if (secondary_type(entry_data) != (uint32_t)ST_DIR &&
                secondary_type(entry_data) != (uint32_t)ST_FILE &&
                secondary_type(entry_data) != (uint32_t)ST_LSOFT &&
                secondary_type(entry_data) != (uint32_t)ST_LDIR &&
                secondary_type(entry_data) != (uint32_t)ST_LFILE) {
                add_issue(scan, ADF_ISSUE_UNKNOWN_SECTYPE, current, current, secondary_type(entry_data));
                break;
            }
            if (actual_bucket != bucket) {
                add_issue(scan, ADF_ISSUE_HASHTABLE_WRONG_HASH_VALUE, container_sector, current,
                          (uint32_t)bucket | ((uint32_t)actual_bucket << 8));
            }

            scan_reachable_block(scan, current, container_sector, 0);
            next = hash_chain(entry_data);
            if (next == current) {
                add_issue(scan, chain_loop_code, current, current, next);
                break;
            }
            if (next != 0) {
                track_reference(scan, current, next);
            }
            current = next;
        }
        vector_cleanup(&chain_seen);
    }
}

static void collect_data_table(AdfIssueScan* scan, uint32_t owner_sector, const uint8_t* data,
                               uint32_t high_seq, int extension, vector_t* data_blocks) {
    size_t       table_offset = extension ? offsetof(FileExtensionBlock, data_blocks) : offsetof(FileHeaderBlock, data_blocks);
    size_t       start;
    AdfIssueCode invalid_code = extension ? ADF_ISSUE_INVALID_FILE_EXT_HASH_SECTOR : ADF_ISSUE_INVALID_FILE_HEADER_HASH_SECTOR;
    uint32_t     actual_high_seq = 0;

    for (size_t index = 0; index < HASH_TABLE_SIZE; ++index) {
        if (read_be32(data + table_offset + index * sizeof(uint32_t)) != 0) {
            actual_high_seq = (uint32_t)(HASH_TABLE_SIZE - index);
            break;
        }
    }
    if (high_seq != actual_high_seq) {
        add_issue(scan, ADF_ISSUE_FILEHEADER_WRONG_HIGHSEQ, owner_sector, owner_sector, high_seq);
        high_seq = actual_high_seq;
    }

    start = HASH_TABLE_SIZE - high_seq;
    for (size_t index = HASH_TABLE_SIZE; index > start; --index) {
        uint32_t target = read_be32(data + table_offset + (index - 1) * sizeof(uint32_t));
        if (!valid_data_sector(scan->adf, target)) {
            add_issue(scan, invalid_code, owner_sector, owner_sector, target);
            continue;
        }
        if (!vector_contains(data_blocks, target) && vector_push(data_blocks, target) != 0) {
            scan->failed = 1;
        }
    }
}

static void scan_ofs_data_chain(AdfIssueScan* scan, uint32_t header_sector, uint32_t first_data) {
    vector_t chain_seen;
    uint32_t current = first_data;
    vector_init(&chain_seen);

    while (current != 0) {
        const uint8_t* data;
        uint32_t       next;
        if (!valid_data_sector(scan->adf, current)) {
            add_issue(scan, ADF_ISSUE_INVALID_OFS_NEXT_DATA_SECTOR, header_sector, current, current);
            break;
        }
        if (vector_contains(&chain_seen, current)) {
            add_issue(scan, ADF_ISSUE_OFS_DATA_BLOCK_LOOP, header_sector, current, current);
            break;
        }
        if (vector_push(&chain_seen, current) != 0) {
            scan->failed = 1;
            break;
        }
        data = sector_data(scan->adf, current);
        if (!data || block_type(data) != T_DATA) {
            add_issue(scan, ADF_ISSUE_INVALID_OFS_NEXT_DATA_SECTOR, header_sector, current,
                      data ? (uint32_t)block_type(data) : 0);
            break;
        }
        if (read_be32(data + offsetof(DataBlockOFS, header_key)) != 0 &&
            read_be32(data + offsetof(DataBlockOFS, header_key)) != header_sector) {
            add_issue(scan, ADF_ISSUE_OFS_DATA_HEADER_MISMATCH, header_sector, current,
                      read_be32(data + offsetof(DataBlockOFS, header_key)));
        }
        next = read_be32(data + offsetof(DataBlockOFS, next_data));
        if (next == current) {
            add_issue(scan, ADF_ISSUE_OFS_DATA_BLOCK_LOOP, header_sector, current, next);
            break;
        }
        current = next;
    }
    vector_cleanup(&chain_seen);
}

static void validate_data_blocks(AdfIssueScan* scan, uint32_t header_sector, const vector_t* data_blocks,
                                 uint32_t byte_size) {
    size_t         total_data_size = 0;
    uint32_t       first_data = data_blocks->size > 0 ? data_blocks->data[0] : 0;
    const uint8_t* header = sector_data(scan->adf, header_sector);
    uint32_t       header_first_data = read_be32(header + offsetof(FileHeaderBlock, first_data));

    if (byte_size > 0 && !valid_data_sector(scan->adf, header_first_data)) {
        add_issue(scan, scan->adf->is_ffs ? ADF_ISSUE_FILEHEADER_WRONG_FIRSTDATA : ADF_ISSUE_INVALID_OFS_FIRST_DATA_SECTOR,
                  header_sector, header_sector, header_first_data);
    } else if (header_first_data != 0 && first_data != 0 && header_first_data != first_data) {
        add_issue(scan, ADF_ISSUE_FILEHEADER_WRONG_FIRSTDATA, header_sector, header_first_data, first_data);
    }

    for (size_t index = 0; index < data_blocks->size; ++index) {
        uint32_t       sector = data_blocks->data[index];
        const uint8_t* data = sector_data(scan->adf, sector);
        uint32_t       next_data;
        if (!data) {
            continue;
        }
        if (!scan->adf->is_ffs) {
            uint32_t header_key = read_be32(data + offsetof(DataBlockOFS, header_key));
            uint32_t sequence = read_be32(data + offsetof(DataBlockOFS, seq_num));
            uint32_t data_size = read_be32(data + offsetof(DataBlockOFS, data_size));
            uint32_t expected_next = index + 1 < data_blocks->size ? data_blocks->data[index + 1] : 0;

            validate_common_block(scan, sector);
            if (block_type(data) != T_DATA) {
                add_issue(scan, ADF_ISSUE_FILEDATA_TYPE_NOT_T_DATA, header_sector, sector, block_type(data));
                continue;
            }
            if (header_key != 0 && header_key != header_sector) {
                add_issue(scan, ADF_ISSUE_FILEDATA_WRONG_HEADER, header_sector, sector, header_key);
            }
            if (sequence != index + 1) {
                add_issue(scan, ADF_ISSUE_FILEDATA_WRONG_SEQNUM, header_sector, sector, sequence);
            }
            if (data_size == 0 || data_size > OFS_DATA_SIZE) {
                add_issue(scan, ADF_ISSUE_FILEDATA_WRONG_DATASIZE, header_sector, sector, data_size);
            } else {
                total_data_size += data_size;
            }
            next_data = read_be32(data + offsetof(DataBlockOFS, next_data));
            if (next_data != expected_next) {
                add_issue(scan, ADF_ISSUE_FILEDATA_WRONG_NEXTDATA, header_sector, sector, next_data);
            }
            if (expected_next == 0 && next_data != 0) {
                add_issue(scan, ADF_ISSUE_FILEDATA_REMAINING_NEXTDATA, header_sector, sector, next_data);
            }
            if (next_data != 0 && !valid_data_sector(scan->adf, next_data)) {
                add_issue(scan, ADF_ISSUE_INVALID_OFS_NEXT_DATA_SECTOR, header_sector, sector, next_data);
            }
        }
    }

    if (scan->adf->is_ffs) {
        size_t expected_blocks = ((size_t)byte_size + SECTOR_SIZE - 1) / SECTOR_SIZE;
        if (data_blocks->size != expected_blocks) {
            add_issue(scan, ADF_ISSUE_FILEHEADER_WRONG_BYTESIZE, header_sector, header_sector,
                      (uint32_t)data_blocks->size);
        }
    } else if (total_data_size != byte_size) {
        add_issue(scan, ADF_ISSUE_FILEHEADER_WRONG_BYTESIZE, header_sector, header_sector,
                  (uint32_t)total_data_size);
    }

    if (!scan->adf->is_ffs && valid_data_sector(scan->adf, header_first_data)) {
        scan_ofs_data_chain(scan, header_sector, header_first_data);
    }
}

static void scan_file_extensions(AdfIssueScan* scan, uint32_t header_sector, uint32_t extension,
                                 vector_t* data_blocks) {
    vector_t extensions;
    vector_init(&extensions);

    while (extension != 0) {
        const uint8_t* data;
        uint32_t       next_extension;
        if (!valid_data_sector(scan->adf, extension)) {
            add_issue(scan, ADF_ISSUE_INVALID_FILE_EXTENSION_SECTOR, header_sector, extension, extension);
            break;
        }
        if (vector_contains(&extensions, extension)) {
            add_issue(scan, ADF_ISSUE_INVALID_FILE_EXTENSION_SECTOR, header_sector, extension, extension);
            break;
        }
        if (vector_push(&extensions, extension) != 0) {
            scan->failed = 1;
            break;
        }
        data = sector_data(scan->adf, extension);
        if (!data) {
            break;
        }
        validate_common_block(scan, extension);
        if (block_type(data) != T_LIST) {
            add_issue(scan, ADF_ISSUE_FILELIST_TYPE_NOT_T_LIST, extension, extension, block_type(data));
        }
        if (secondary_type(data) != (uint32_t)ST_FILE) {
            add_issue(scan, ADF_ISSUE_FILELIST_SECTYPE_NOT_ST_FILE, extension, extension, secondary_type(data));
        }
        if (read_be32(data + offsetof(FileExtensionBlock, header_key)) != extension) {
            add_issue(scan, ADF_ISSUE_FILELIST_WRONG_OWNKEY, extension, extension,
                      read_be32(data + offsetof(FileExtensionBlock, header_key)));
        }
        if (read_be32(data + offsetof(FileExtensionBlock, parent)) != header_sector) {
            add_issue(scan, ADF_ISSUE_FILELIST_WRONG_PARENT, extension, header_sector,
                      read_be32(data + offsetof(FileExtensionBlock, parent)));
        }
        validate_filelist_unused(scan, extension, data);
        collect_data_table(scan, extension, data, read_be32(data + offsetof(FileExtensionBlock, high_seq)), 1, data_blocks);
        next_extension = read_be32(data + offsetof(FileExtensionBlock, extension));
        if (next_extension == extension) {
            add_issue(scan, ADF_ISSUE_INVALID_FILE_EXTENSION_SECTOR, header_sector, extension, next_extension);
            break;
        }
        extension = next_extension;
    }
    vector_cleanup(&extensions);
}

static void validate_entry_date(AdfIssueScan* scan, uint32_t sector, const uint8_t* data, int is_dir) {
    size_t offset = scan->adf->is_lnfs
                        ? (is_dir ? offsetof(LFNDirectoryHeaderBlock, days) : offsetof(LFNFileHeaderBlock, days))
                        : (is_dir ? offsetof(DirectoryHeaderBlock, days) : offsetof(FileHeaderBlock, days));
    uint32_t days = read_be32(data + offset);
    uint32_t mins = read_be32(data + offset + 4);
    uint32_t ticks = read_be32(data + offset + 8);
    if ((days || mins || ticks) && !adf_is_amiga_date_valid(swap_uint32_endian(days),
            swap_uint32_endian(mins), swap_uint32_endian(ticks))) {
        add_issue(scan, ADF_ISSUE_INVALID_DATE, sector, sector, 0);
    }
}

static void scan_file_header(AdfIssueScan* scan, uint32_t sector, uint32_t expected_parent,
                             const uint8_t* data) {
    vector_t data_blocks;
    uint32_t byte_size = read_be32(data + offsetof(FileHeaderBlock, byte_size));
    uint32_t extension = read_be32(data + offsetof(FileHeaderBlock, extension));
    uint32_t parent = read_be32(data + offsetof(FileHeaderBlock, parent));
    uint32_t high_seq = read_be32(data + offsetof(FileHeaderBlock, high_seq));

    if (scan->adf->is_lnfs) {
        track_reference(scan, sector, read_be32(data + offsetof(LFNFileHeaderBlock, comment_block)));
    }

    if (block_type(data) != T_HEADER) {
        add_issue(scan, ADF_ISSUE_FILEHEADER_TYPE_NOT_T_HEADER, sector, sector, block_type(data));
    }
    if (read_be32(data + offsetof(FileHeaderBlock, header_key)) != sector) {
        add_issue(scan, ADF_ISSUE_FILEHEADER_WRONG_OWNKEY, sector, sector,
                  read_be32(data + offsetof(FileHeaderBlock, header_key)));
    }
    if (expected_parent != 0 && parent != expected_parent) {
        add_issue(scan, ADF_ISSUE_FILEHEADER_WRONG_PARENT, sector, expected_parent, parent);
    }
    if (entry_name_length(data, scan->adf->is_lnfs) > (scan->adf->is_lnfs ? MAX_LFN_NAME_LENGTH : MAX_NAME_LENGTH)) {
        add_issue(scan, ADF_ISSUE_FILEHEADER_NAME_TOO_LONG, sector, sector,
                  entry_name_length(data, scan->adf->is_lnfs));
    }
    if (entry_comment_length(data, scan->adf->is_lnfs) > MAX_COMMENT_LENGTH) {
        add_issue(scan, ADF_ISSUE_FILEHEADER_COMMENT_TOO_LONG, sector, sector,
                  entry_comment_length(data, scan->adf->is_lnfs));
    }
    validate_file_unused(scan, sector, data);
    validate_entry_date(scan, sector, data, 0);

    vector_init(&data_blocks);
    collect_data_table(scan, sector, data, high_seq, 0, &data_blocks);
    scan_file_extensions(scan, sector, extension, &data_blocks);
    validate_data_blocks(scan, sector, &data_blocks, byte_size);
    vector_cleanup(&data_blocks);
}

static void scan_directory_header(AdfIssueScan* scan, uint32_t sector, uint32_t expected_parent,
                                  const uint8_t* data) {
    uint32_t parent = read_be32(data + offsetof(DirectoryHeaderBlock, parent));

    if (scan->adf->is_lnfs) {
        track_reference(scan, sector, read_be32(data + offsetof(LFNDirectoryHeaderBlock, comment_block)));
    }

    if (block_type(data) != T_HEADER) {
        add_issue(scan, ADF_ISSUE_USERDIR_TYPE_NOT_T_HEADER, sector, sector, block_type(data));
    }
    if (read_be32(data + offsetof(DirectoryHeaderBlock, header_key)) != sector) {
        add_issue(scan, ADF_ISSUE_USERDIR_WRONG_OWNKEY, sector, sector,
                  read_be32(data + offsetof(DirectoryHeaderBlock, header_key)));
    }
    if (expected_parent != 0 && parent != expected_parent) {
        add_issue(scan, ADF_ISSUE_USERDIR_WRONG_PARENT, sector, expected_parent, parent);
    }
    if (entry_name_length(data, scan->adf->is_lnfs) > (scan->adf->is_lnfs ? MAX_LFN_NAME_LENGTH : MAX_NAME_LENGTH)) {
        add_issue(scan, ADF_ISSUE_USERDIR_NAME_TOO_LONG, sector, sector,
                  entry_name_length(data, scan->adf->is_lnfs));
    }
    if (entry_comment_length(data, scan->adf->is_lnfs) > MAX_COMMENT_LENGTH) {
        add_issue(scan, ADF_ISSUE_USERDIR_COMMENT_TOO_LONG, sector, sector,
                  entry_comment_length(data, scan->adf->is_lnfs));
    }
    if (!scan->adf->is_ffs && read_be32(data + offsetof(DirectoryHeaderBlock, extension)) != 0) {
        add_issue(scan, ADF_ISSUE_USERDIR_EXTENSION_NOT_ZERO, sector, sector,
                  read_be32(data + offsetof(DirectoryHeaderBlock, extension)));
    }
    validate_directory_unused(scan, sector, data);
    validate_entry_date(scan, sector, data, 1);
    scan_hash_table(scan, sector, data, 0, 1);
}

static void scan_root_block(AdfIssueScan* scan, uint32_t sector, const uint8_t* data) {
    uint32_t bitmap_sector = read_be32(data + offsetof(RootBlock, bm_pages));
    if (block_type(data) != T_HEADER) {
        add_issue(scan, ADF_ISSUE_ROOT_TYPE_NOT_T_HEADER, sector, sector, block_type(data));
    }
    if (read_be32(data + offsetof(RootBlock, ht_size)) != HASH_TABLE_SIZE) {
        add_issue(scan, ADF_ISSUE_ROOT_WRONG_HTSIZE, sector, sector,
                  read_be32(data + offsetof(RootBlock, ht_size)));
    }
    if (data[offsetof(RootBlock, name_len)] > MAX_NAME_LENGTH) {
        add_issue(scan, ADF_ISSUE_ROOT_NAME_TOO_LONG, sector, sector,
                  data[offsetof(RootBlock, name_len)]);
    }
    if (read_be32(data + offsetof(RootBlock, bm_flag)) != UINT32_MAX) {
        add_issue(scan, ADF_ISSUE_BAM_FLAG, sector, sector,
                  read_be32(data + offsetof(RootBlock, bm_flag)));
    }
    if ((((const RootBlock*)data)->c_days != 0 || ((const RootBlock*)data)->c_mins != 0 ||
         ((const RootBlock*)data)->c_ticks != 0) &&
        !adf_is_amiga_date_valid(((const RootBlock*)data)->c_days, ((const RootBlock*)data)->c_mins,
                                 ((const RootBlock*)data)->c_ticks)) {
        add_issue(scan, ADF_ISSUE_INVALID_DATE, sector, sector, 1);
    }
    if ((((const RootBlock*)data)->v_days != 0 || ((const RootBlock*)data)->v_mins != 0 ||
         ((const RootBlock*)data)->v_ticks != 0) &&
        !adf_is_amiga_date_valid(((const RootBlock*)data)->v_days, ((const RootBlock*)data)->v_mins,
                                 ((const RootBlock*)data)->v_ticks)) {
        add_issue(scan, ADF_ISSUE_INVALID_DATE, sector, sector, 2);
    }
    if ((((const RootBlock*)data)->r_days != 0 || ((const RootBlock*)data)->r_mins != 0 ||
         ((const RootBlock*)data)->r_ticks != 0) &&
        !adf_is_amiga_date_valid(((const RootBlock*)data)->r_days, ((const RootBlock*)data)->r_mins,
                                 ((const RootBlock*)data)->r_ticks)) {
        add_issue(scan, ADF_ISSUE_INVALID_DATE, sector, sector, 3);
    }
    validate_root_unused(scan, sector, data);

    if (!valid_data_sector(scan->adf, bitmap_sector)) {
        add_issue(scan, ADF_ISSUE_BAM_POINTER, sector, sector, bitmap_sector);
    } else {
        const uint8_t* bam_data = sector_data(scan->adf, bitmap_sector);
        track_reference(scan, sector, bitmap_sector);
        if (read_be32(bam_data) != adf_bitmap_sum(bam_data)) {
            add_issue(scan, ADF_ISSUE_BAM_CHECKSUM, bitmap_sector, bitmap_sector, read_be32(bam_data));
        }
        if (scan->adf->bitmap_block && scan->adf->bitmap_sector == bitmap_sector) {
            if (adf_is_block_free_in_bitmap((uint32_t*)bam_data, sector)) {
                add_issue(scan, ADF_ISSUE_BAM_ALLOCATION_MISMATCH, sector, bitmap_sector, 0);
            }
            if (adf_is_block_free_in_bitmap((uint32_t*)bam_data, bitmap_sector)) {
                add_issue(scan, ADF_ISSUE_BAM_ALLOCATION_MISMATCH, bitmap_sector, bitmap_sector, 0);
            }
        }
    }
    scan_hash_table(scan, sector, data, 1, 0);
}

static void scan_reachable_block(AdfIssueScan* scan, uint32_t sector, uint32_t expected_parent,
                                 int root_block) {
    const uint8_t* data;
    if (!valid_data_sector(scan->adf, sector)) {
        add_issue(scan, ADF_ISSUE_BLOCK_OUT_OF_BOUNDS, expected_parent, sector, sector);
        return;
    }
    if (!mark_visited(scan, sector)) {
        return;
    }
    data = sector_data(scan->adf, sector);
    if (!data) {
        return;
    }
    validate_common_block(scan, sector);
    if (root_block) {
        scan_root_block(scan, sector, data);
    } else if (secondary_type(data) == (uint32_t)ST_DIR) {
        scan_directory_header(scan, sector, expected_parent, data);
    } else if (secondary_type(data) == (uint32_t)ST_FILE) {
        scan_file_header(scan, sector, expected_parent, data);
    } else if (secondary_type(data) != (uint32_t)ST_LSOFT &&
               secondary_type(data) != (uint32_t)ST_LDIR &&
               secondary_type(data) != (uint32_t)ST_LFILE) {
        add_issue(scan, ADF_ISSUE_UNKNOWN_SECTYPE, sector, sector, secondary_type(data));
    }
}

static int decoded_amiga_date_is_valid(const AdfDateValue* date) {
    return (date->days != 0 || date->mins != 0 || date->ticks != 0) &&
           adf_is_amiga_date_valid(swap_uint32_endian(date->days),
                                   swap_uint32_endian(date->mins),
                                   swap_uint32_endian(date->ticks));
}

static int decoded_amiga_date_is_after(const AdfDateValue* date, const AdfDateValue* other) {
    return date->days > other->days ||
           (date->days == other->days && date->mins > other->mins) ||
           (date->days == other->days && date->mins == other->mins && date->ticks > other->ticks);
}

static void validate_root_date_relations(AdfIssueScan* scan, uint32_t root_sector) {
    const uint8_t* root_data = sector_data(scan->adf, root_sector);
    AdfDateValue   root_r;
    AdfDateValue   root_v;
    int            root_r_valid;
    int            root_v_valid;

    if (!root_data) {
        return;
    }

    root_r.days = read_be32(root_data + offsetof(RootBlock, r_days));
    root_r.mins = read_be32(root_data + offsetof(RootBlock, r_mins));
    root_r.ticks = read_be32(root_data + offsetof(RootBlock, r_ticks));
    root_v.days = read_be32(root_data + offsetof(RootBlock, v_days));
    root_v.mins = read_be32(root_data + offsetof(RootBlock, v_mins));
    root_v.ticks = read_be32(root_data + offsetof(RootBlock, v_ticks));
    root_r_valid = (root_r.days == 0 && root_r.mins == 0 && root_r.ticks == 0) ||
                   decoded_amiga_date_is_valid(&root_r);
    root_v_valid = (root_v.days == 0 && root_v.mins == 0 && root_v.ticks == 0) ||
                   decoded_amiga_date_is_valid(&root_v);

    for (uint32_t sector = 2; sector < scan->adf->num_sectors; ++sector) {
        const uint8_t* data;
        size_t         parent_offset;
        AdfDateValue   date;

        if (!vector_contains(&scan->visited, sector)) {
            continue;
        }
        data = sector_data(scan->adf, sector);
        if (!data || (!is_directory_data(data) && !is_file_data(data))) {
            continue;
        }

        if (scan->adf->is_lnfs) {
            parent_offset = is_directory_data(data) ? offsetof(LFNDirectoryHeaderBlock, parent) : offsetof(LFNFileHeaderBlock, parent);
            date.days = read_be32(data + (is_directory_data(data) ? offsetof(LFNDirectoryHeaderBlock, days) : offsetof(LFNFileHeaderBlock, days)));
            date.mins = read_be32(data + (is_directory_data(data) ? offsetof(LFNDirectoryHeaderBlock, mins) : offsetof(LFNFileHeaderBlock, mins)));
            date.ticks = read_be32(data + (is_directory_data(data) ? offsetof(LFNDirectoryHeaderBlock, ticks) : offsetof(LFNFileHeaderBlock, ticks)));
        } else {
            parent_offset = is_directory_data(data) ? offsetof(DirectoryHeaderBlock, parent) : offsetof(FileHeaderBlock, parent);
            date.days = read_be32(data + (is_directory_data(data) ? offsetof(DirectoryHeaderBlock, days) : offsetof(FileHeaderBlock, days)));
            date.mins = read_be32(data + (is_directory_data(data) ? offsetof(DirectoryHeaderBlock, mins) : offsetof(FileHeaderBlock, mins)));
            date.ticks = read_be32(data + (is_directory_data(data) ? offsetof(DirectoryHeaderBlock, ticks) : offsetof(FileHeaderBlock, ticks)));
        }
        if (!decoded_amiga_date_is_valid(&date)) {
            continue;
        }

        if (root_v_valid && decoded_amiga_date_is_after(&date, &root_v)) {
            add_issue(scan, ADF_ISSUE_INVALID_DATE, root_sector, sector, 2);
        }

        if (!scan->adf->is_lnfs && read_be32(data + parent_offset) == root_sector && root_r_valid &&
            decoded_amiga_date_is_after(&date, &root_r)) {
            add_issue(scan, ADF_ISSUE_INVALID_DATE, root_sector, sector, 3);
        }
    }
}

static uint32_t find_root_candidate(AdfIssueScan* scan, uint32_t boot_pointer) {
    uint32_t standard = scan->adf->is_hd ? ROOT_BLOCK_SECTOR_HD : ROOT_BLOCK_SECTOR;
    if (valid_root_candidate(scan->adf, boot_pointer)) {
        return boot_pointer;
    }
    if (scan->adf->rootblock_sector >= 2 &&
        valid_root_candidate(scan->adf, (uint32_t)scan->adf->rootblock_sector)) {
        return (uint32_t)scan->adf->rootblock_sector;
    }
    if (valid_root_candidate(scan->adf, standard)) {
        return standard;
    }
    return 0;
}

static int is_empty_nonbootable_bootblock(const uint8_t* bootblock) {
    if (memcmp(bootblock, "DOS", 3) != 0) {
        return 0;
    }
    for (size_t offset = 4; offset < SECTOR_SIZE; ++offset) {
        if (bootblock[offset] != 0) {
            return 0;
        }
    }
    return is_sector_empty((uint8_t*)(bootblock + SECTOR_SIZE));
}

static void scan_boot_and_root(AdfIssueScan* scan) {
    const uint8_t* bootblock = sector_data(scan->adf, 0);
    uint32_t       boot_pointer;
    uint32_t       root_sector;
    int            dos_bootblock;
    int            empty_nonbootable;

    if (!bootblock || scan->adf->num_sectors < 2) {
        add_issue(scan, ADF_ISSUE_BLOCK_OUT_OF_BOUNDS, 0, 0, (uint32_t)scan->adf->num_sectors);
        return;
    }
    boot_pointer = read_be32(bootblock + 8);
    dos_bootblock = memcmp(bootblock, "DOS", 3) == 0;
    empty_nonbootable = is_empty_nonbootable_bootblock(bootblock);
    if (!empty_nonbootable && dos_bootblock &&
        !adf_is_bootblock_checksum_correct((uint8_t*)bootblock)) {
        add_issue(scan, ADF_ISSUE_BOOTBLOCK_CHECKSUM, 0, 0, read_be32(bootblock + 4));
    }
    if (!empty_nonbootable && dos_bootblock && !valid_data_sector(scan->adf, boot_pointer)) {
        add_issue(scan, ADF_ISSUE_BOOTBLOCK_ROOT_POINTER, 0, boot_pointer, boot_pointer);
    }
    root_sector = find_root_candidate(scan, boot_pointer);
    if (root_sector == 0) {
        add_issue(scan, ADF_ISSUE_ROOTBLOCK_NOT_FOUND, 0, boot_pointer, boot_pointer);
        return;
    }
    scan_reachable_block(scan, root_sector, 0, 1);
    validate_root_date_relations(scan, root_sector);
}

static void emit_duplicate_references(AdfIssueScan* scan) {
    for (size_t index = 0; index < scan->references.size; ++index) {
        const AdfIssueReference* reference = &scan->references.items[index];
        if (reference->owners.size < 2) {
            continue;
        }
        add_issue(scan, ADF_ISSUE_BLOCK_REFERRED_TWICE, reference->target_sector,
                  reference->target_sector, (uint32_t)reference->owners.size);
        for (size_t owner_index = 0; owner_index < reference->owners.size; ++owner_index) {
            add_issue(scan, ADF_ISSUE_BLOCK_REFERRED_TWICE_ALL_REFS,
                      reference->owners.data[owner_index], reference->target_sector,
                      (uint32_t)reference->owners.size);
        }
    }
}

static void emit_bam_reference_issues(AdfIssueScan* scan) {
    const uint8_t* bam_data;
    uint32_t       bitmap_sector;
    size_t         bitmap_capacity;

    if (scan->adf->rootblock_sector < 2 || !scan->adf->bitmap_block ||
        !valid_data_sector(scan->adf, scan->adf->bitmap_sector)) {
        return;
    }
    bam_data = sector_data(scan->adf, scan->adf->bitmap_sector);
    bitmap_capacity = ADF_ISSUE_MAX_BITMAP_SECTORS;
    bitmap_sector = scan->adf->bitmap_sector;
    if (!bam_data) {
        return;
    }
    for (size_t index = 0; index < scan->references.size; ++index) {
        const AdfIssueReference* reference = &scan->references.items[index];
        if (reference->target_sector >= bitmap_capacity || !valid_data_sector(scan->adf, reference->target_sector)) {
            continue;
        }
        if (adf_is_block_free_in_bitmap((uint32_t*)bam_data, reference->target_sector)) {
            add_issue(scan, ADF_ISSUE_BAM_ALLOCATION_MISMATCH, reference->target_sector,
                      bitmap_sector, 0);
        }
    }
}

static void emit_legacy_entry_issues(AdfIssueScan* scan) {
    DirectoryEntries entries;
    DirFlags         flags = {0};
    if (scan->adf->rootblock_sector < 2) {
        return;
    }
    DirectoryEntries_init(&entries);
    adf_get_dir_light(scan->adf, NULL, &entries, &flags);
    for (size_t index = 0; index < entries.size; ++index) {
        AdfEntryIntegrity integrity;
        adf_validate_directory_entry_integrity(scan->adf, &entries.array[index], &integrity);
        for (size_t problem_index = 0; problem_index < integrity.problems.size; ++problem_index) {
            const AdfIntegrityProblem* problem = struct_vector_get(&integrity.problems, problem_index);
            AdfIssueCode               code = ADF_ISSUE_UNKNOWN_SECTYPE;
            if (strcmp(problem->field_name, "date") == 0) {
                code = ADF_ISSUE_INVALID_DATE;
            } else if (strcmp(problem->field_name, "BAM") == 0) {
                code = ADF_ISSUE_BAM_ALLOCATION_MISMATCH;
            } else if (strcmp(problem->field_name, "sector") == 0 ||
                       strcmp(problem->field_name, "data block pointer") == 0 ||
                       strcmp(problem->field_name, "next block") == 0) {
                code = ADF_ISSUE_BLOCK_OUT_OF_BOUNDS;
            } else {
                continue;
            }
            add_issue(scan, code, problem->sector, entries.array[index].sector, 0);
        }
        adf_entry_integrity_cleanup(&integrity);
    }
    DirectoryEntries_free(&entries);
}

int adf_detect_issues(const ADF_File* adf, AdfIssueList* issues) {
    AdfIssueScan scan;
    if (!adf || !issues || !adf->data || adf->num_sectors == 0) {
        return FN_FAIL;
    }

    adf_issue_list_init(issues);
    memset(&scan, 0, sizeof(scan));
    scan.adf = adf;
    scan.issues = issues;
    references_init(&scan.references);
    vector_init(&scan.visited);

    scan_boot_and_root(&scan);
    emit_duplicate_references(&scan);
    emit_bam_reference_issues(&scan);

    vector_cleanup(&scan.visited);
    references_cleanup(&scan.references);
    return scan.failed ? FN_FAIL : FN_OK;
}

bool adf_issue_code_is_repairable(AdfIssueCode code) {
    switch (code) {
        case ADF_ISSUE_WRONG_CHECKSUM:
        case ADF_ISSUE_ROOT_HASHTABLE_LOOP:
        case ADF_ISSUE_ROOT_WRONG_HTSIZE:
        case ADF_ISSUE_ROOT_UNUSED_NOT_ZERO:
        case ADF_ISSUE_ROOT_NAME_TOO_LONG:
        case ADF_ISSUE_USERDIR_HASHTABLE_LOOP:
        case ADF_ISSUE_USERDIR_HASHCHAIN_LOOP:
        case ADF_ISSUE_USERDIR_NAME_TOO_LONG:
        case ADF_ISSUE_USERDIR_COMMENT_TOO_LONG:
        case ADF_ISSUE_USERDIR_WRONG_PARENT:
        case ADF_ISSUE_USERDIR_EXTENSION_NOT_ZERO:
        case ADF_ISSUE_USERDIR_UNUSED_NOT_ZERO:
        case ADF_ISSUE_FILEHEADER_HASHCHAIN_LOOP:
        case ADF_ISSUE_FILEHEADER_NAME_TOO_LONG:
        case ADF_ISSUE_FILEHEADER_COMMENT_TOO_LONG:
        case ADF_ISSUE_FILEHEADER_WRONG_PARENT:
        case ADF_ISSUE_FILEHEADER_WRONG_FIRSTDATA:
        case ADF_ISSUE_FILEHEADER_UNUSED_NOT_ZERO:
        case ADF_ISSUE_FILEHEADER_WRONG_HIGHSEQ:
        case ADF_ISSUE_FILELIST_UNUSED_NOT_ZERO:
        case ADF_ISSUE_FILELIST_WRONG_PARENT:
        case ADF_ISSUE_FILEDATA_WRONG_NEXTDATA:
        case ADF_ISSUE_FILEDATA_WRONG_SEQNUM:
        case ADF_ISSUE_FILEDATA_REMAINING_NEXTDATA:
        case ADF_ISSUE_INVALID_OFS_FIRST_DATA_SECTOR:
        case ADF_ISSUE_INVALID_OFS_NEXT_DATA_SECTOR:
        case ADF_ISSUE_OFS_DATA_BLOCK_LOOP:
        case ADF_ISSUE_HASHTABLE_WRONG_HASH_VALUE:
        case ADF_ISSUE_BAM_ALLOCATION_MISMATCH:
        case ADF_ISSUE_BOOTBLOCK_CHECKSUM:
        case ADF_ISSUE_BOOTBLOCK_ROOT_POINTER:
        case ADF_ISSUE_BAM_CHECKSUM:
        case ADF_ISSUE_BAM_FLAG:
        case ADF_ISSUE_INVALID_DATE:
            return true;
        default:
            return false;
    }
}

const char* adf_issue_code_name(AdfIssueCode code) {
    switch (code) {
        case ADF_ISSUE_BLOCK_OUT_OF_BOUNDS:
            return "BLOCK_OUT_OF_BOUNDS";
        case ADF_ISSUE_WRONG_CHECKSUM:
            return "WRONG_CHECKSUM";
        case ADF_ISSUE_BLOCK_REFERRED_TWICE:
            return "BLOCK_REFERRED_TWICE";
        case ADF_ISSUE_UNKNOWN_SECTYPE:
            return "UNKNOWN_SECTYPE";
        case ADF_ISSUE_ROOT_TYPE_NOT_T_HEADER:
            return "ROOT_TYPE_NOT_T_HEADER";
        case ADF_ISSUE_ROOT_HASHTABLE_LOOP:
            return "ROOT_HASHTABLE_LOOP";
        case ADF_ISSUE_ROOT_NAME_TOO_LONG:
            return "ROOT_NAME_TOO_LONG";
        case ADF_ISSUE_ROOT_WRONG_HTSIZE:
            return "ROOT_WRONG_HTSIZE";
        case ADF_ISSUE_ROOT_UNUSED_NOT_ZERO:
            return "ROOT_UNUSED_NOT_ZERO";
        case ADF_ISSUE_USERDIR_TYPE_NOT_T_HEADER:
            return "USERDIR_TYPE_NOT_T_HEADER";
        case ADF_ISSUE_USERDIR_HASHTABLE_LOOP:
            return "USERDIR_HASHTABLE_LOOP";
        case ADF_ISSUE_USERDIR_HASHCHAIN_LOOP:
            return "USERDIR_HASHCHAIN_LOOP";
        case ADF_ISSUE_USERDIR_NAME_TOO_LONG:
            return "USERDIR_NAME_TOO_LONG";
        case ADF_ISSUE_USERDIR_COMMENT_TOO_LONG:
            return "USERDIR_COMMENT_TOO_LONG";
        case ADF_ISSUE_USERDIR_WRONG_OWNKEY:
            return "USERDIR_WRONG_OWNKEY";
        case ADF_ISSUE_USERDIR_WRONG_PARENT:
            return "USERDIR_WRONG_PARENT";
        case ADF_ISSUE_USERDIR_EXTENSION_NOT_ZERO:
            return "USERDIR_EXTENSION_NOT_ZERO";
        case ADF_ISSUE_USERDIR_UNUSED_NOT_ZERO:
            return "USERDIR_UNUSED_NOT_ZERO";
        case ADF_ISSUE_FILEHEADER_TYPE_NOT_T_HEADER:
            return "FILEHEADER_TYPE_NOT_T_HEADER";
        case ADF_ISSUE_FILEHEADER_HASHCHAIN_LOOP:
            return "FILEHEADER_HASHCHAIN_LOOP";
        case ADF_ISSUE_FILEHEADER_NAME_TOO_LONG:
            return "FILEHEADER_NAME_TOO_LONG";
        case ADF_ISSUE_FILEHEADER_COMMENT_TOO_LONG:
            return "FILEHEADER_COMMENT_TOO_LONG";
        case ADF_ISSUE_FILEHEADER_WRONG_OWNKEY:
            return "FILEHEADER_WRONG_OWNKEY";
        case ADF_ISSUE_FILEHEADER_WRONG_FIRSTDATA:
            return "FILEHEADER_WRONG_FIRSTDATA";
        case ADF_ISSUE_FILEHEADER_WRONG_PARENT:
            return "FILEHEADER_WRONG_PARENT";
        case ADF_ISSUE_FILEHEADER_WRONG_BYTESIZE:
            return "FILEHEADER_WRONG_BYTESIZE";
        case ADF_ISSUE_FILEHEADER_UNUSED_NOT_ZERO:
            return "FILEHEADER_UNUSED_NOT_ZERO";
        case ADF_ISSUE_FILEHEADER_WRONG_HIGHSEQ:
            return "FILEHEADER_WRONG_HIGHSEQ";
        case ADF_ISSUE_FILELIST_TYPE_NOT_T_LIST:
            return "FILELIST_TYPE_NOT_T_LIST";
        case ADF_ISSUE_FILELIST_SECTYPE_NOT_ST_FILE:
            return "FILELIST_SECTYPE_NOT_ST_FILE";
        case ADF_ISSUE_FILELIST_WRONG_OWNKEY:
            return "FILELIST_WRONG_OWNKEY";
        case ADF_ISSUE_FILELIST_WRONG_PARENT:
            return "FILELIST_WRONG_PARENT";
        case ADF_ISSUE_FILELIST_UNUSED_NOT_ZERO:
            return "FILELIST_UNUSED_NOT_ZERO";
        case ADF_ISSUE_FILEDATA_WRONG_NEXTDATA:
            return "FILEDATA_WRONG_NEXTDATA";
        case ADF_ISSUE_FILEDATA_TYPE_NOT_T_DATA:
            return "FILEDATA_TYPE_NOT_T_DATA";
        case ADF_ISSUE_FILEDATA_WRONG_HEADER:
            return "FILEDATA_WRONG_HEADER";
        case ADF_ISSUE_FILEDATA_WRONG_SEQNUM:
            return "FILEDATA_WRONG_SEQNUM";
        case ADF_ISSUE_FILEDATA_WRONG_DATASIZE:
            return "FILEDATA_WRONG_DATASIZE";
        case ADF_ISSUE_FILEDATA_REMAINING_NEXTDATA:
            return "FILEDATA_REMAINING_NEXTDATA";
        case ADF_ISSUE_HASHTABLE_WRONG_HASH_VALUE:
            return "HASHTABLE_WRONG_HASH_VALUE";
        case ADF_ISSUE_BLOCK_REFERRED_TWICE_ALL_REFS:
            return "BLOCK_REFERRED_TWICE_ALL_REFS";
        case ADF_ISSUE_INVALID_FILE_HEADER_HASH_SECTOR:
            return "INVALID_FILE_HEADER_HASH_SECTOR";
        case ADF_ISSUE_INVALID_FILE_EXT_HASH_SECTOR:
            return "INVALID_FILE_EXT_HASH_SECTOR";
        case ADF_ISSUE_INVALID_FILE_EXTENSION_SECTOR:
            return "INVALID_FILE_EXTENSION_SECTOR";
        case ADF_ISSUE_INVALID_OFS_FIRST_DATA_SECTOR:
            return "INVALID_OFS_FIRST_DATA_SECTOR";
        case ADF_ISSUE_INVALID_OFS_NEXT_DATA_SECTOR:
            return "INVALID_OFS_NEXT_DATA_SECTOR";
        case ADF_ISSUE_OFS_DATA_BLOCK_LOOP:
            return "OFS_DATA_BLOCK_LOOP";
        case ADF_ISSUE_OFS_DATA_HEADER_MISMATCH:
            return "OFS_DATA_HEADER_MISMATCH";
        case ADF_ISSUE_OFS_HASH_TO_NEXTDATA_FALLBACK:
            return "OFS_HASH_TO_NEXTDATA_FALLBACK";
        case ADF_ISSUE_FILE_EXTRACT_FAILED:
            return "FILE_EXTRACT_FAILED";
        case ADF_ISSUE_FILE_EXTRACT_EMPTY_RESULT:
            return "FILE_EXTRACT_EMPTY_RESULT";
        case ADF_ISSUE_INVALID_DATE:
            return "INVALID_DATE";
        case ADF_ISSUE_BAM_ALLOCATION_MISMATCH:
            return "BAM_ALLOCATION_MISMATCH";
        case ADF_ISSUE_BOOTBLOCK_CHECKSUM:
            return "BOOTBLOCK_CHECKSUM";
        case ADF_ISSUE_BOOTBLOCK_ROOT_POINTER:
            return "BOOTBLOCK_ROOT_POINTER";
        case ADF_ISSUE_ROOTBLOCK_NOT_FOUND:
            return "ROOTBLOCK_NOT_FOUND";
        case ADF_ISSUE_BAM_POINTER:
            return "BAM_POINTER";
        case ADF_ISSUE_BAM_CHECKSUM:
            return "BAM_CHECKSUM";
        case ADF_ISSUE_BAM_FLAG:
            return "BAM_FLAG";
        default:
            return "UNKNOWN";
    }
}

const char* adf_issue_code_description(AdfIssueCode code) {
    switch (code) {
        case ADF_ISSUE_BLOCK_OUT_OF_BOUNDS:
            return "block pointer is outside the image";
        case ADF_ISSUE_WRONG_CHECKSUM:
            return "block checksum is invalid";
        case ADF_ISSUE_BLOCK_REFERRED_TWICE:
            return "block is referenced by multiple owners";
        case ADF_ISSUE_UNKNOWN_SECTYPE:
            return "block secondary type is unknown";
        case ADF_ISSUE_ROOT_HASHTABLE_LOOP:
        case ADF_ISSUE_USERDIR_HASHTABLE_LOOP:
        case ADF_ISSUE_USERDIR_HASHCHAIN_LOOP:
        case ADF_ISSUE_FILEHEADER_HASHCHAIN_LOOP:
            return "hash table or hash chain loops";
        case ADF_ISSUE_HASHTABLE_WRONG_HASH_VALUE:
            return "entry is in the wrong hash bucket";
        case ADF_ISSUE_FILEDATA_WRONG_NEXTDATA:
            return "data block next pointer is inconsistent";
        case ADF_ISSUE_FILEDATA_TYPE_NOT_T_DATA:
            return "file data block has the wrong primary type";
        case ADF_ISSUE_FILEDATA_WRONG_HEADER:
            return "data block header pointer is inconsistent";
        case ADF_ISSUE_FILEDATA_WRONG_SEQNUM:
            return "data block sequence number is inconsistent";
        case ADF_ISSUE_FILEDATA_WRONG_DATASIZE:
            return "OFS data size is invalid";
        case ADF_ISSUE_FILEHEADER_WRONG_BYTESIZE:
            return "file size does not match referenced data";
        case ADF_ISSUE_INVALID_FILE_EXTENSION_SECTOR:
            return "file extension pointer is invalid";
        case ADF_ISSUE_INVALID_OFS_FIRST_DATA_SECTOR:
            return "OFS first data pointer is invalid";
        case ADF_ISSUE_INVALID_OFS_NEXT_DATA_SECTOR:
            return "OFS next data pointer is invalid";
        case ADF_ISSUE_OFS_DATA_BLOCK_LOOP:
            return "OFS data chain loops";
        case ADF_ISSUE_OFS_DATA_HEADER_MISMATCH:
            return "OFS data block belongs to another file";
        case ADF_ISSUE_INVALID_DATE:
            return "Amiga date is invalid";
        case ADF_ISSUE_BAM_ALLOCATION_MISMATCH:
            return "BAM allocation does not match a referenced block";
        case ADF_ISSUE_BOOTBLOCK_CHECKSUM:
            return "bootblock checksum is invalid";
        case ADF_ISSUE_BOOTBLOCK_ROOT_POINTER:
            return "bootblock rootblock pointer is invalid";
        case ADF_ISSUE_ROOTBLOCK_NOT_FOUND:
            return "rootblock could not be located";
        case ADF_ISSUE_BAM_POINTER:
            return "BAM pointer is invalid";
        case ADF_ISSUE_BAM_CHECKSUM:
            return "BAM checksum is invalid";
        case ADF_ISSUE_BAM_FLAG:
            return "BAM validity flag is invalid";
        case ADF_ISSUE_BLOCK_REFERRED_TWICE_ALL_REFS:
            return "block references another owner's block";
        case ADF_ISSUE_ROOT_TYPE_NOT_T_HEADER:
            return "rootblock has the wrong primary type";
        case ADF_ISSUE_ROOT_NAME_TOO_LONG:
            return "disk name is too long";
        case ADF_ISSUE_ROOT_WRONG_HTSIZE:
            return "rootblock hash table size is wrong";
        case ADF_ISSUE_ROOT_UNUSED_NOT_ZERO:
            return "rootblock reserved field is not zero";
        case ADF_ISSUE_USERDIR_TYPE_NOT_T_HEADER:
            return "directory block has the wrong primary type";
        case ADF_ISSUE_USERDIR_NAME_TOO_LONG:
            return "directory name is too long";
        case ADF_ISSUE_USERDIR_COMMENT_TOO_LONG:
            return "directory comment is too long";
        case ADF_ISSUE_USERDIR_WRONG_OWNKEY:
            return "directory self-pointer is wrong";
        case ADF_ISSUE_USERDIR_WRONG_PARENT:
            return "directory parent pointer is wrong";
        case ADF_ISSUE_USERDIR_EXTENSION_NOT_ZERO:
            return "directory extension field is not zero";
        case ADF_ISSUE_USERDIR_UNUSED_NOT_ZERO:
            return "directory reserved field is not zero";
        case ADF_ISSUE_FILEHEADER_TYPE_NOT_T_HEADER:
            return "file header has the wrong primary type";
        case ADF_ISSUE_FILEHEADER_NAME_TOO_LONG:
            return "file name is too long";
        case ADF_ISSUE_FILEHEADER_COMMENT_TOO_LONG:
            return "file comment is too long";
        case ADF_ISSUE_FILEHEADER_WRONG_OWNKEY:
            return "file header self-pointer is wrong";
        case ADF_ISSUE_FILEHEADER_WRONG_FIRSTDATA:
            return "file first data pointer is wrong";
        case ADF_ISSUE_FILEHEADER_WRONG_PARENT:
            return "file parent pointer is wrong";
        case ADF_ISSUE_FILEHEADER_WRONG_HIGHSEQ:
            return "file data block count is wrong";
        case ADF_ISSUE_FILEHEADER_UNUSED_NOT_ZERO:
            return "file header reserved field is not zero";
        case ADF_ISSUE_FILELIST_TYPE_NOT_T_LIST:
            return "file extension block has the wrong primary type";
        case ADF_ISSUE_FILELIST_SECTYPE_NOT_ST_FILE:
            return "file extension block has the wrong secondary type";
        case ADF_ISSUE_FILELIST_WRONG_OWNKEY:
            return "file extension self-pointer is wrong";
        case ADF_ISSUE_FILELIST_WRONG_PARENT:
            return "file extension parent pointer is wrong";
        case ADF_ISSUE_FILELIST_UNUSED_NOT_ZERO:
            return "file extension reserved field is not zero";
        case ADF_ISSUE_FILEDATA_REMAINING_NEXTDATA:
            return "last data block still points to a next block";
        case ADF_ISSUE_INVALID_FILE_HEADER_HASH_SECTOR:
            return "file header hash pointer is invalid";
        case ADF_ISSUE_INVALID_FILE_EXT_HASH_SECTOR:
            return "file extension hash pointer is invalid";
        case ADF_ISSUE_OFS_HASH_TO_NEXTDATA_FALLBACK:
            return "OFS hash pointer was read as a next-data pointer";
        case ADF_ISSUE_FILE_EXTRACT_FAILED:
            return "file contents could not be extracted";
        case ADF_ISSUE_FILE_EXTRACT_EMPTY_RESULT:
            return "file extraction produced no data";
        default:
            return "filesystem issue detected";
    }
}

/* Issues raised while walking a file record the owning header in `sector` and
 * the offending block in `related_sector`; everything else reports the same
 * sector twice. */
static bool issue_is_owned_by_container(AdfIssueCode code) {
    switch (code) {
        case ADF_ISSUE_FILEDATA_TYPE_NOT_T_DATA:
        case ADF_ISSUE_FILEDATA_WRONG_HEADER:
        case ADF_ISSUE_FILEDATA_WRONG_SEQNUM:
        case ADF_ISSUE_FILEDATA_WRONG_DATASIZE:
        case ADF_ISSUE_FILEDATA_WRONG_NEXTDATA:
        case ADF_ISSUE_FILEDATA_REMAINING_NEXTDATA:
        case ADF_ISSUE_INVALID_OFS_NEXT_DATA_SECTOR:
        case ADF_ISSUE_OFS_DATA_BLOCK_LOOP:
        case ADF_ISSUE_OFS_DATA_HEADER_MISMATCH:
        case ADF_ISSUE_INVALID_FILE_EXTENSION_SECTOR:
        case ADF_ISSUE_FILELIST_WRONG_PARENT:
        case ADF_ISSUE_BLOCK_OUT_OF_BOUNDS:
        case ADF_ISSUE_HASHTABLE_WRONG_HASH_VALUE:
        case ADF_ISSUE_BLOCK_REFERRED_TWICE_ALL_REFS:
        case ADF_ISSUE_ROOT_HASHTABLE_LOOP:
        case ADF_ISSUE_USERDIR_HASHTABLE_LOOP:
        case ADF_ISSUE_USERDIR_HASHCHAIN_LOOP:
        case ADF_ISSUE_FILEHEADER_HASHCHAIN_LOOP:
            return true;
        default:
            return false;
    }
}

uint32_t adf_issue_faulty_sector(const AdfIssue* issue) {
    return issue_is_owned_by_container(issue->code) ? issue->related_sector : issue->sector;
}

/* Which rootblock date a ADF_ISSUE_INVALID_DATE `value` refers to. */
static const char* invalid_date_field_name(uint32_t value) {
    switch (value) {
        case 1:
            return "creation date";
        case 2:
            return "last modification date";
        case 3:
            return "last root alteration date";
        default:
            return "date";
    }
}

/* Spells out `value` for the codes where it carries a meaning, into a
 * parenthesised fragment (empty when the raw number would say nothing). */
static void format_issue_value(const AdfIssue* issue, char* detail, size_t detail_size) {
    detail[0] = '\0';

    switch (issue->code) {
        case ADF_ISSUE_FILEDATA_TYPE_NOT_T_DATA:
        case ADF_ISSUE_FILELIST_TYPE_NOT_T_LIST:
        case ADF_ISSUE_ROOT_TYPE_NOT_T_HEADER:
        case ADF_ISSUE_USERDIR_TYPE_NOT_T_HEADER:
        case ADF_ISSUE_FILEHEADER_TYPE_NOT_T_HEADER:
            snprintf(detail, detail_size, "found type 0x%08X", issue->value);
            break;
        case ADF_ISSUE_UNKNOWN_SECTYPE:
        case ADF_ISSUE_FILELIST_SECTYPE_NOT_ST_FILE:
            snprintf(detail, detail_size, "found subtype 0x%08X", issue->value);
            break;
        case ADF_ISSUE_WRONG_CHECKSUM:
        case ADF_ISSUE_BOOTBLOCK_CHECKSUM:
        case ADF_ISSUE_BAM_CHECKSUM:
            snprintf(detail, detail_size, "stored 0x%08X", issue->value);
            break;
        case ADF_ISSUE_FILEDATA_WRONG_HEADER:
        case ADF_ISSUE_FILEDATA_WRONG_NEXTDATA:
        case ADF_ISSUE_FILEDATA_REMAINING_NEXTDATA:
        case ADF_ISSUE_INVALID_OFS_NEXT_DATA_SECTOR:
        case ADF_ISSUE_INVALID_OFS_FIRST_DATA_SECTOR:
        case ADF_ISSUE_FILEHEADER_WRONG_FIRSTDATA:
        case ADF_ISSUE_FILEHEADER_WRONG_OWNKEY:
        case ADF_ISSUE_FILEHEADER_WRONG_PARENT:
        case ADF_ISSUE_USERDIR_WRONG_OWNKEY:
        case ADF_ISSUE_USERDIR_WRONG_PARENT:
        case ADF_ISSUE_FILELIST_WRONG_OWNKEY:
        case ADF_ISSUE_FILELIST_WRONG_PARENT:
        case ADF_ISSUE_INVALID_FILE_EXTENSION_SECTOR:
        case ADF_ISSUE_BAM_POINTER:
        case ADF_ISSUE_BOOTBLOCK_ROOT_POINTER:
        case ADF_ISSUE_ROOTBLOCK_NOT_FOUND:
            snprintf(detail, detail_size, "points to %u", issue->value);
            break;
        case ADF_ISSUE_FILEDATA_WRONG_SEQNUM:
        case ADF_ISSUE_FILEHEADER_WRONG_HIGHSEQ:
            snprintf(detail, detail_size, "found %u", issue->value);
            break;
        case ADF_ISSUE_FILEDATA_WRONG_DATASIZE:
        case ADF_ISSUE_FILEHEADER_WRONG_BYTESIZE:
            snprintf(detail, detail_size, "%u bytes", issue->value);
            break;
        case ADF_ISSUE_ROOT_NAME_TOO_LONG:
        case ADF_ISSUE_USERDIR_NAME_TOO_LONG:
        case ADF_ISSUE_FILEHEADER_NAME_TOO_LONG:
        case ADF_ISSUE_USERDIR_COMMENT_TOO_LONG:
        case ADF_ISSUE_FILEHEADER_COMMENT_TOO_LONG:
            snprintf(detail, detail_size, "%u characters", issue->value);
            break;
        case ADF_ISSUE_ROOT_WRONG_HTSIZE:
            snprintf(detail, detail_size, "%u entries", issue->value);
            break;
        case ADF_ISSUE_BLOCK_REFERRED_TWICE:
        case ADF_ISSUE_BLOCK_REFERRED_TWICE_ALL_REFS:
            snprintf(detail, detail_size, "%u owners", issue->value);
            break;
        case ADF_ISSUE_BLOCK_OUT_OF_BOUNDS:
            snprintf(detail, detail_size, "block %u", issue->value);
            break;
        default:
            /* The remaining codes carry no meaningful value (often just 0). */
            break;
    }
}

/* Resolves a file/directory header sector to its Amiga path, so the reader
 * sees "s/startup-sequence" rather than a bare block number. Returns false
 * when the sector is not an entry header (or no ADF was supplied). */
static bool resolve_entry_path(const ADF_File* adf, uint32_t sector, char* path, size_t path_size) {
    char resolved[MAX_PATH_LENGTH] = {0};

    if (adf == NULL) {
        return false;
    }

    int sector_type = adf_categorize_sector(adf, sector);
    if (sector_type != SECTOR_IS_FILE_HEADER && sector_type != SECTOR_IS_DIR_HEADER) {
        return false;
    }

    get_full_path(adf, sector, resolved);
    if (resolved[0] == '\0') {
        return false;
    }

    /* A damaged header yields a placeholder parent or a control-character name,
     * and a bare sector number says more than that garbage would. Accented
     * names are legitimate, so only C0/DEL codes disqualify a path. */
    if (strstr(resolved, MARK_DELETED) != NULL) {
        return false;
    }
    for (const char* character = resolved; *character != '\0'; ++character) {
        if ((unsigned char)*character < 0x20 || (unsigned char)*character == 0x7F) {
            return false;
        }
    }

    snprintf(path, path_size, "%s", resolved);
    return true;
}

void adf_issue_format(const ADF_File* adf, const AdfIssue* issue, bool include_code,
                      char* text, size_t text_size) {
    char        detail[96] = {0};
    char        path[MAX_PATH_LENGTH] = {0};
    const char* description = adf_issue_code_description(issue->code);
    uint32_t    faulty_sector = adf_issue_faulty_sector(issue);
    bool        root_date_relation = issue->code == ADF_ISSUE_INVALID_DATE &&
                              issue->related_sector != issue->sector;
    size_t length;

    /* INVALID_DATE encodes which date failed rather than a value, so it names
     * the field instead of using the generic description. */
    if (issue->code == ADF_ISSUE_INVALID_DATE) {
        snprintf(text, text_size, "Sector %u - %s is invalid",
                 faulty_sector, invalid_date_field_name(issue->value));
    } else {
        snprintf(text, text_size, "Sector %u - %s", faulty_sector, description);
    }

    format_issue_value(issue, detail, sizeof(detail));

    /* Name the entry the issue belongs to: the faulty block itself when it is
     * a header, otherwise the container that owns it. */
    char owner[MAX_PATH_LENGTH + 64] = {0};
    if (root_date_relation && resolve_entry_path(adf, issue->related_sector, path, sizeof(path))) {
        snprintf(owner, sizeof(owner), "newer entry %s (sector %u)", path, issue->related_sector);
    } else if (root_date_relation) {
        snprintf(owner, sizeof(owner), "newer entry at sector %u", issue->related_sector);
    } else if (resolve_entry_path(adf, faulty_sector, path, sizeof(path))) {
        snprintf(owner, sizeof(owner), "%s", path);
    } else if (issue_is_owned_by_container(issue->code) && issue->sector != faulty_sector) {
        if (resolve_entry_path(adf, issue->sector, path, sizeof(path))) {
            snprintf(owner, sizeof(owner), "in %s", path);
        } else {
            snprintf(owner, sizeof(owner), "owner %u", issue->sector);
        }
    }

    length = strlen(text);
    if (detail[0] != '\0' && owner[0] != '\0') {
        snprintf(text + length, text_size - length, " (%s, %s)", detail, owner);
    } else if (detail[0] != '\0') {
        snprintf(text + length, text_size - length, " (%s)", detail);
    } else if (owner[0] != '\0') {
        snprintf(text + length, text_size - length, " (%s)", owner);
    }

    if (include_code) {
        length = strlen(text);
        snprintf(text + length, text_size - length, " [%s]", adf_issue_code_name(issue->code));
    }
}
