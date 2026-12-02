#include "adf_links.h"

#include <string.h>

#include "common.h"
#include "adf_operations.h"
#include "blocks.h"
#include "constants.h"
#include "utils.h"
#include "utils-file.h"

static void copy_block_string(const char* source, size_t source_length, char* destination, size_t destination_size) {
    size_t length = 0;

    while (length < source_length && source[length] != '\0') {
        ++length;
    }
    if (length >= destination_size) {
        length = destination_size - 1;
    }
    memcpy(destination, source, length);
    destination[length] = '\0';
}

static int normalize_link_path(const char* base, const char* target, char* path) {
    size_t index = 0;
    int    absolute = target[0] == '/';
    char   component[MAX_PATH_LENGTH + 1];

    path[0] = '\0';
    if (!absolute && base[0] != '\0') {
        strncpy(path, base, MAX_PATH_LENGTH);
        path[MAX_PATH_LENGTH] = '\0';
    }

    while (target[index] != '\0') {
        size_t component_length;

        while (target[index] == '/') {
            ++index;
        }
        if (target[index] == '\0') {
            break;
        }
        component_length = 0;
        while (target[index + component_length] != '\0' &&
               target[index + component_length] != '/') {
            if (component_length < MAX_PATH_LENGTH) {
                component[component_length] = target[index + component_length];
            }
            ++component_length;
        }
        if (component_length > MAX_PATH_LENGTH) {
            return FN_FAIL;
        }
        component[component_length] = '\0';

        if (strcmp(component, ".") == 0 || component[0] == '\0') {
            index += component_length;
            continue;
        }
        if (strcmp(component, "..") == 0) {
            char parent_path[MAX_PATH_LENGTH + 1];
            get_path_name_but_last(path, parent_path);
            strcpy(path, parent_path);
        } else {
            char combined_path[MAX_PATH_LENGTH + 1];
            if (path[0] == '\0') {
                if (strlen(component) > MAX_PATH_LENGTH) {
                    return FN_FAIL;
                }
                strcpy(path, component);
            } else if (!join_path(combined_path, sizeof(combined_path), path, component, '/')) {
                return FN_FAIL;
            } else {
                strcpy(path, combined_path);
            }
        }
        index += component_length;
    }

    return FN_OK;
}

static int get_link_fields(const ADF_File* adf, uint32_t sector, char* name, size_t name_size,
                           uint32_t* parent, uint32_t* hash_chain, uint32_t* real_entry,
                           char* symbolic_name, size_t symbolic_name_size) {
    int sector_type = adf_categorize_sector(adf, sector);

    if (sector_type == SECTOR_IS_DIR_HARDLINK || sector_type == SECTOR_IS_FILE_HARDLINK) {
        HardLink* link = Block_new_sector(sizeof(*link), adf, sector);
        copy_block_string(link->name, MAX_NAME_LENGTH + 1, name, name_size);
        *parent = swap_uint32_endian(link->parent);
        *hash_chain = swap_uint32_endian(link->hash_chain);
        *real_entry = swap_uint32_endian(link->real_entry);
        if (symbolic_name) symbolic_name[0] = '\0';
        free(link);
        return sector_type;
    }
    if (sector_type == SECTOR_IS_SOFTLINK) {
        SoftLink* link = Block_new_sector(sizeof(*link), adf, sector);
        copy_block_string(link->slname, link->name_len > MAX_NAME_LENGTH ? MAX_NAME_LENGTH : link->name_len,
                          name, name_size);
        if (symbolic_name) {
            copy_block_string(link->symbolic_name, sizeof(link->symbolic_name), symbolic_name, symbolic_name_size);
        }
        *parent = swap_uint32_endian(link->parent);
        *hash_chain = swap_uint32_endian(link->hash_chain);
        *real_entry = 0;
        free(link);
        return sector_type;
    }
    return SECTOR_UNRECOGNIZED;
}

int adf_get_link_alias_path(const ADF_File* adf, uint32_t sector, char* path) {
    char     name[MAX_NAME_LENGTH + 1] = {0};
    char     parent_path[MAX_PATH_LENGTH + 1] = {0};
    uint32_t parent = 0;
    uint32_t hash_chain = 0;
    uint32_t real_entry = 0;

    if (!path || !adf_is_sector_num_valid_quiet(adf, sector, 2) ||
        get_link_fields(adf, sector, name, sizeof(name), &parent, &hash_chain, &real_entry, NULL, 0) == SECTOR_UNRECOGNIZED) {
        return FN_FAIL;
    }
    if (parent != 0) {
        get_full_path(adf, parent, parent_path);
    }
    path[0] = '\0';
    if (parent_path[0] != '\0') {
        if (!join_path(path, MAX_PATH_LENGTH + 1, parent_path, name, '/')) {
            return FN_FAIL;
        }
        return FN_OK;
    }
    if (strlen(name) > MAX_PATH_LENGTH) {
        return FN_FAIL;
    }
    strcpy(path, name);
    return FN_OK;
}

static int find_path_target(const ADF_File* adf, const char* path, uint32_t excluded_sector, uint32_t* target_sector) {
    char candidate[MAX_PATH_LENGTH + 1] = {0};

    for (uint32_t sector = 2; sector < adf->num_sectors; ++sector) {
        int sector_type = adf_categorize_sector(adf, sector);
        if (sector == excluded_sector) {
            continue;
        }
        if (sector_type == SECTOR_IS_FILE_HEADER || sector_type == SECTOR_IS_DIR_HEADER) {
            get_full_path(adf, sector, candidate);
        } else if (sector_type == SECTOR_IS_DIR_HARDLINK || sector_type == SECTOR_IS_FILE_HARDLINK ||
                   sector_type == SECTOR_IS_SOFTLINK) {
            if (adf_get_link_alias_path(adf, sector, candidate) != FN_OK) {
                continue;
            }
        } else {
            continue;
        }
        if (strcmpi(candidate, path) == 0) {
            *target_sector = sector;
            return FN_OK;
        }
    }
    return FN_FAIL;
}

static int resolve_link_target_internal(const ADF_File* adf, uint32_t sector, vector_t* visited, uint32_t* target_sector) {
    char     name[MAX_NAME_LENGTH + 1] = {0};
    char     symbolic_name[MAX_PATH_LENGTH + 1] = {0};
    char     parent_path[MAX_PATH_LENGTH + 1] = {0};
    char     target_path[MAX_PATH_LENGTH + 1] = {0};
    uint32_t parent = 0;
    uint32_t hash_chain = 0;
    uint32_t real_entry = 0;
    int      sector_type;

    if (!adf_is_sector_num_valid_quiet(adf, sector, 2) || vector_find(visited, sector) != -1 ||
        visited->size >= adf->num_sectors) {
        return FN_FAIL;
    }
    if (vector_push(visited, sector) != 0) {
        return FN_FAIL;
    }

    sector_type = adf_categorize_sector(adf, sector);
    if (sector_type == SECTOR_IS_FILE_HEADER || sector_type == SECTOR_IS_DIR_HEADER) {
        *target_sector = sector;
        return FN_OK;
    }
    sector_type = get_link_fields(adf, sector, name, sizeof(name), &parent, &hash_chain, &real_entry,
                                  symbolic_name, sizeof(symbolic_name));
    if (sector_type == SECTOR_IS_DIR_HARDLINK || sector_type == SECTOR_IS_FILE_HARDLINK) {
        return resolve_link_target_internal(adf, real_entry, visited, target_sector);
    }
    if (sector_type != SECTOR_IS_SOFTLINK) {
        return FN_FAIL;
    }

    if (parent != 0) {
        get_full_path(adf, parent, parent_path);
    }
    if (normalize_link_path(parent_path, symbolic_name, target_path) != FN_OK ||
        find_path_target(adf, target_path, sector, target_sector) != FN_OK) {
        return FN_FAIL;
    }
    return resolve_link_target_internal(adf, *target_sector, visited, target_sector);
}

int adf_resolve_link_target(const ADF_File* adf, uint32_t sector, uint32_t* target_sector) {
    vector_t visited;
    int      result;

    if (!adf || !target_sector) {
        return FN_FAIL;
    }
    vector_init(&visited);
    result = resolve_link_target_internal(adf, sector, &visited, target_sector);
    vector_cleanup(&visited);
    return result;
}

static int copy_target_metadata(const ADF_File* adf, uint32_t target_sector, int collect_data, DirectoryEntry* entry) {
    int sector_type = adf_categorize_sector(adf, target_sector);

    if (sector_type == SECTOR_IS_FILE_HEADER) {
        FileHeaderBlockN* header = FileHeaderBlock_new(adf, target_sector);
        if (header == NULL) {
            return FN_FAIL;
        }
        entry->byte_size = swap_uint32_endian(header->byte_size);
        entry->first_data = swap_uint32_endian(header->first_data);
        entry->is_dir = 0;
        entry->comment[0] = '\0';
        copy_block_string(header->comment, header->comm_len, entry->comment, sizeof(entry->comment));
        entry->amiga_days = swap_uint32_endian(header->days);
        entry->amiga_mins = swap_uint32_endian(header->mins);
        entry->amiga_ticks = swap_uint32_endian(header->ticks);
        entry->amiga_protection = swap_uint32_endian(header->protect);
        datetime_to_string(header->days, header->mins, header->ticks, entry->date);
        protection_flags_to_string(header->protect, entry->protection);
        free(header);
    } else if (sector_type == SECTOR_IS_DIR_HEADER) {
        DirectoryHeaderBlockN* header = DirectoryHeaderBlock_new(adf, target_sector);
        if (header == NULL) {
            return FN_FAIL;
        }
        entry->byte_size = 0;
        entry->first_data = 0;
        entry->is_dir = 1;
        entry->comment[0] = '\0';
        copy_block_string(header->comment, header->comm_len, entry->comment, sizeof(entry->comment));
        entry->amiga_days = swap_uint32_endian(header->days);
        entry->amiga_mins = swap_uint32_endian(header->mins);
        entry->amiga_ticks = swap_uint32_endian(header->ticks);
        entry->amiga_protection = swap_uint32_endian(header->protect);
        datetime_to_string(header->days, header->mins, header->ticks, entry->date);
        protection_flags_to_string(header->protect, entry->protection);
        free(header);
    } else {
        return FN_FAIL;
    }

    vector_init(&entry->data_blocks);
    vector_init(&entry->extension_blocks);
    if (collect_data && !entry->is_dir) {
        adf_collect_data_blocks_keys(adf, target_sector, &entry->data_blocks, &entry->extension_blocks);
    }
    return FN_OK;
}

int adf_entry_is_link(const DirectoryEntry* entry) {
    return entry != NULL && entry->link_type != DIRECTORY_ENTRY_LINK_NONE;
}

uint32_t adf_entry_target_sector(const DirectoryEntry* entry) {
    if (adf_entry_is_link(entry)) {
        return entry->link_target_sector;
    }
    return entry ? entry->header_key : 0;
}

int adf_populate_link_entry(const ADF_File* adf, uint32_t sector, int collect_data, DirectoryEntry* entry) {
    char     name[MAX_NAME_LENGTH + 1] = {0};
    char     path[MAX_PATH_LENGTH + 1] = {0};
    char     target_path[MAX_PATH_LENGTH + 1] = {0};
    uint32_t parent = 0;
    uint32_t hash_chain = 0;
    uint32_t real_entry = 0;
    uint32_t target_sector = 0;
    int      sector_type;

    if (!adf || !entry) {
        return FN_FAIL;
    }
    sector_type = get_link_fields(adf, sector, name, sizeof(name), &parent, &hash_chain, &real_entry,
                                  target_path, sizeof(target_path));
    if (sector_type == SECTOR_UNRECOGNIZED || adf_resolve_link_target(adf, sector, &target_sector) != FN_OK ||
        adf_get_link_alias_path(adf, sector, path) != FN_OK) {
        return FN_FAIL;
    }
    memset(entry, 0, sizeof(*entry));
    if (copy_target_metadata(adf, target_sector, collect_data, entry) != FN_OK) {
        return FN_FAIL;
    }
    get_full_path(adf, target_sector, target_path);

    strncpy(entry->filename, name, sizeof(entry->filename) - 1);
    entry->filename[sizeof(entry->filename) - 1] = '\0';
    quote_if_space(entry->filename);
    entry->sector = sector;
    entry->header_key = sector;
    entry->parent = parent;
    entry->hash_chain = hash_chain;
    entry->is_deleted = 0;
    entry->link_target_sector = target_sector;
    strncpy(entry->link_target, target_path, sizeof(entry->link_target) - 1);
    entry->link_target[sizeof(entry->link_target) - 1] = '\0';
    strncpy(entry->path, path, sizeof(entry->path) - 1);
    entry->path[sizeof(entry->path) - 1] = '\0';
    if (sector_type == SECTOR_IS_SOFTLINK) {
        entry->link_type = DIRECTORY_ENTRY_LINK_SOFT;
    } else if (sector_type == SECTOR_IS_FILE_HARDLINK) {
        entry->link_type = DIRECTORY_ENTRY_LINK_FILE_HARD;
    } else {
        entry->link_type = DIRECTORY_ENTRY_LINK_DIR_HARD;
    }
    return FN_OK;
}