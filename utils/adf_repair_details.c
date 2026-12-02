#include "common.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "adf_repair.h"
#include "blocks.h"
#include "utils.h"

static DirectoryEntry* find_sector_owner(const ADF_File* adf, DirectoryEntries* entries, uint32_t sector) {
    DirectoryEntry* owner = DirectoryEntries_find_by_sector(entries, sector);
    if (owner || sector >= adf->num_sectors) return owner;
    const uint8_t* data = adf->data + sector * SECTOR_SIZE;
    size_t offset;
    if (!adf->is_ffs && is_sector_type_data((uint8_t*)data)) offset = offsetof(DataBlockOFS, header_key);
    else if (is_sector_type_list((uint8_t*)data) && is_sector_secondary_type_file_extension((uint8_t*)data)) offset = offsetof(FileExtensionBlock, parent);
    else return NULL;
    uint32_t header = swap_uint32_ptr_endian(data + offset);
    if (header < 2 || header >= adf->num_sectors) return NULL;
    return DirectoryEntries_find_by_sector(entries, header);
}

int adf_repair_describe_issues(const ADF_File* adf, const AdfIssueList* issues,
                               bool include_code, string_vector_t* details) {
    DirectoryEntries entries;
    DirFlags flags = {.show_sectors = 1};
    if (!adf || !issues || !details || string_vector_init(details, 16) != 0) return FN_FAIL;
    DirectoryEntries_init(&entries);
    adf_get_dir_light(adf, NULL, &entries, &flags);
    for (size_t index = 0; index < issues->size; ++index) {
        char text[MAX_PATH_LENGTH * 2 + 512];
        const AdfIssue* issue = &issues->items[index];
        adf_issue_format(adf, issue, include_code, text, sizeof(text));
        DirectoryEntry* owner = find_sector_owner(adf, &entries, adf_issue_faulty_sector(issue));
        if (owner && owner->path[0] && !strstr(text, owner->path)) {
            size_t length = strlen(text);
            snprintf(text + length, sizeof(text) - length, " (%s %s)",
                     owner->is_dir ? "directory" : "file", owner->path);
        }
        if (string_vector_push(details, text) != 0) {
            DirectoryEntries_free(&entries);
            return FN_FAIL;
        }
    }
    DirectoryEntries_free(&entries);
    return FN_OK;
}

static int date_byte(size_t offset, int type, int lnfs) {
    size_t start;
    if (type == SECTOR_IS_ROOTBLOCK) {
        return (offset >= offsetof(RootBlock, r_days) && offset < offsetof(RootBlock, r_ticks) + 4) ||
               (offset >= offsetof(RootBlock, v_days) && offset < offsetof(RootBlock, c_ticks) + 4);
    }
    if (type == SECTOR_IS_FILE_HEADER) {
        start = lnfs ? offsetof(LFNFileHeaderBlock, days) : offsetof(FileHeaderBlock, days);
    } else if (type == SECTOR_IS_DIR_HEADER) {
        start = lnfs ? offsetof(LFNDirectoryHeaderBlock, days) : offsetof(DirectoryHeaderBlock, days);
    } else return 0;
    return offset >= start && offset < start + 12;
}

int adf_repair_describe_changes(const ADF_File* adf, string_vector_t* details) {
    DirectoryEntries entries;
    DirFlags flags = {.show_sectors = 1};
    if (!adf || !adf->data || !adf->original_data || !details) return FN_FAIL;
    if (string_vector_init(details, 16) != 0) return FN_FAIL;
    DirectoryEntries_init(&entries);
    adf_get_dir_light(adf, NULL, &entries, &flags);
    for (uint32_t sector = 0; sector < adf->num_sectors; ++sector) {
        const uint8_t* before = adf->original_data + sector * SECTOR_SIZE;
        const uint8_t* after = adf->data + sector * SECTOR_SIZE;
        if (memcmp(before, after, SECTOR_SIZE) == 0) continue;
        int type = adf_categorize_sector(adf, sector);
        size_t checksum = sector < 2 ? CHECKSUM_POSITION_IN_BOOTBLOCK :
                          sector == adf->bitmap_sector ? CHECKSUM_POSITION_IN_BAM_BLOCK : CHECKSUM_POSITION_IN_COMMON_BLOCK;
        int dates = 0, sum = 0, metadata = 0;
        for (size_t offset = 0; offset < SECTOR_SIZE; ++offset) {
            if (before[offset] == after[offset]) continue;
            if (sector != 1 && offset >= checksum && offset < checksum + 4) sum = 1;
            else if (date_byte(offset, type, adf->is_lnfs)) dates = 1;
            else metadata = 1;
        }
        DirectoryEntry* owner = find_sector_owner(adf, &entries, sector);
        char description[MAX_PATH_LENGTH + 256];
        const char* kind = sector < 2 ? "Bootblock" : get_sector_category_name(type);
        snprintf(description, sizeof(description), "Sector %u - %s: %s%s%s%s%s%s%s%s",
                 sector, kind, dates ? "date" : "", dates && sum ? ", " : "",
                 sum ? "checksum" : "", metadata && (dates || sum) ? ", " : "",
                 metadata ? "metadata" : "", owner ? (owner->is_dir ? " (directory " : " (file ") : "",
                 owner ? owner->path : "", owner ? ")" : "");
        if (string_vector_push(details, description) != 0) {
            DirectoryEntries_free(&entries);
            return FN_FAIL;
        }
    }
    DirectoryEntries_free(&entries);
    return FN_OK;
}
