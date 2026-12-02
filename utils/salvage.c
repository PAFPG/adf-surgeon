#include "salvage.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "blocks.h"
#include "color.h"
#include "common.h"
#include "constants.h"
#include "globals.h"
#include "logs.h"
#ifdef __linux__
#include <unistd.h>
#define RECOVERY_SEPARATOR "/"
#else
#define RECOVERY_SEPARATOR "\\"
#endif
#include "utils.h"
#include "utils-file.h"

static bool salvage_read_name(const ADF_File* adf, uint32_t sector, bool directory, char* name, size_t capacity) {
    const uint8_t* block = adf->data + sector * SECTOR_SIZE;
    size_t offset = adf->is_lnfs
                        ? (directory ? offsetof(LFNDirectoryHeaderBlock, NaC) : offsetof(LFNFileHeaderBlock, NaC))
                        : (directory ? offsetof(DirectoryHeaderBlock, name_len) : offsetof(FileHeaderBlock, name_len));
    size_t length = block[offset];
    size_t limit = adf->is_lnfs ? MAX_LFN_NAME_LENGTH : MAX_NAME_LENGTH;
    if (length > limit || length >= capacity || memchr(block + offset + 1, '\0', length)) return false;
    memcpy(name, block + offset + 1, length);
    name[length] = '\0';
#ifdef __linux__
    if (length && !safe_output_component(name)) return false;
#endif
    return true;
}

static bool salvage_is_file_header(const ADF_File* adf, uint32_t sector) {
    uint8_t* sector_data;
    uint32_t header_key;
    uint32_t byte_size;

    if (!adf || !adf->data || !adf_is_sector_num_valid_quiet(adf, sector, 2)) {
        return false;
    }

    sector_data = adf->data + sector * SECTOR_SIZE;
    header_key = swap_uint32_ptr_endian(sector_data + offsetof(FileHeaderBlock, header_key));
    byte_size = swap_uint32_ptr_endian(sector_data + offsetof(FileHeaderBlock, byte_size));
    return is_sector_type_header(sector_data) &&
           is_sector_secondary_type_file_header(sector_data) &&
           header_key == sector &&
           byte_size <= adf->num_sectors * SECTOR_SIZE;
}

static bool salvage_collect_header_data_blocks(const ADF_File* adf, uint32_t header_sector, vector_t* data_blocks, uint32_t* data_size) {
    uint32_t* header_data_blocks;
    vector_t  extension_blocks;
    vector_init(&extension_blocks);
    uint32_t extension_sector = 0;

    if (adf->is_lnfs) {
        LFNFileHeaderBlock* header = (LFNFileHeaderBlock*)Block(adf, header_sector);
        header_data_blocks = header->data_blocks;
        *data_size = swap_uint32_endian(header->byte_size);
        extension_sector = swap_uint32_endian(header->extension);
    } else {
        FileHeaderBlock* header = (FileHeaderBlock*)Block(adf, header_sector);
        header_data_blocks = header->data_blocks;
        *data_size = swap_uint32_endian(header->byte_size);
        extension_sector = swap_uint32_endian(header->extension);
    }

    for (int32_t index = HASH_TABLE_SIZE - 1; index >= 0; index--) {
        if (header_data_blocks[index] == 0) {
            break;
        }

        uint32_t sector = swap_uint32_endian(header_data_blocks[index]);
        if (!adf_is_sector_num_valid_quiet(adf, sector, 2) ||
            (!adf->is_ffs && !is_sector_type_data(adf->data + sector * SECTOR_SIZE))) {
            vector_cleanup(&extension_blocks);
            return false;
        }
        if (vector_push_distinct(data_blocks, sector) == 0 && !vector_contains(data_blocks, sector)) {
            vector_cleanup(&extension_blocks);
            return false;
        }
    }

    while (extension_sector != 0) {
        if (!adf_is_sector_num_valid_quiet(adf, extension_sector, 2) ||
            vector_contains(&extension_blocks, extension_sector)) {
            vector_cleanup(&extension_blocks);
            return false;
        }
        vector_push(&extension_blocks, extension_sector);

        uint8_t* extension_data = adf->data + extension_sector * SECTOR_SIZE;
        if (!is_sector_type_list(extension_data) ||
            !is_sector_secondary_type_file_extension(extension_data)) {
            vector_cleanup(&extension_blocks);
            return false;
        }

        FileExtensionBlock* extension = (FileExtensionBlock*)extension_data;
        for (int32_t index = HASH_TABLE_SIZE - 1; index >= 0; index--) {
            if (extension->data_blocks[index] == 0) {
                continue;
            }

            uint32_t sector = swap_uint32_endian(extension->data_blocks[index]);
            if (!adf_is_sector_num_valid_quiet(adf, sector, 2) ||
                (!adf->is_ffs && !is_sector_type_data(adf->data + sector * SECTOR_SIZE))) {
                vector_cleanup(&extension_blocks);
                return false;
            }
            vector_push_distinct(data_blocks, sector);
        }
        extension_sector = swap_uint32_endian(extension->extension);
    }

    vector_cleanup(&extension_blocks);
    return true;
}

static bool salvage_add_directory_placeholder(char components[][MAX_LFN_NAME_LENGTH + 1], size_t component_count, uint32_t sector) {
    if (component_count >= MAX_PATH_LENGTH / 2 ||
        snprintf(components[component_count], MAX_NAME_LENGTH + 1,
                 "_directory_in_block_%u", sector) >= MAX_NAME_LENGTH + 1) {
        return false;
    }
    return true;
}

static bool salvage_build_parent_path(const ADF_File* adf, uint32_t parent_sector, char* path, size_t path_size) {
    char     components[MAX_PATH_LENGTH / 2][MAX_LFN_NAME_LENGTH + 1];
    uint32_t visited[MAX_PATH_LENGTH / 2];
    size_t   component_count = 0;
    size_t   visited_count = 0;
    size_t   path_length = 0;
    uint32_t current_sector = parent_sector;

    if (!path || path_size == 0) {
        return false;
    }
    path[0] = '\0';

    while (current_sector != 0) {
        bool already_visited = false;
        for (size_t index = 0; index < visited_count; index++) {
            if (visited[index] == current_sector) {
                already_visited = true;
                break;
            }
        }

        if (already_visited || visited_count >= MAX_PATH_LENGTH / 2) {
            if (!salvage_add_directory_placeholder(components, component_count, current_sector)) {
                return false;
            }
            component_count++;
            break;
        }
        visited[visited_count++] = current_sector;

        if (!adf_is_sector_num_valid_quiet(adf, current_sector, 2)) {
            if (!salvage_add_directory_placeholder(components, component_count, current_sector)) {
                return false;
            }
            component_count++;
            break;
        }

        uint8_t* sector_data = adf->data + current_sector * SECTOR_SIZE;
        if (current_sector == (adf->is_hd ? ROOT_BLOCK_SECTOR_HD : ROOT_BLOCK_SECTOR) ||
            (is_sector_type_header(sector_data) && is_sector_secondary_type_rootblock(sector_data))) {
            break;
        }

        if (!is_sector_type_header(sector_data) ||
            !is_sector_secondary_type_dir_header(sector_data)) {
            if (!salvage_add_directory_placeholder(components, component_count, current_sector)) {
                return false;
            }
            component_count++;
            break;
        }

        char directory_name[MAX_LFN_NAME_LENGTH + 1];
        if (!salvage_read_name(adf, current_sector, true, directory_name, sizeof(directory_name))) return false;
        if (directory_name[0] == '\0') {
            if (!salvage_add_directory_placeholder(components, component_count, current_sector)) {
                return false;
            }
            component_count++;
            break;
        }

#ifdef __linux__
        const char* safe_name = directory_name;
#else
        const char* safe_name = sanitize_amiga_filename(directory_name);
#endif
        if (component_count >= MAX_PATH_LENGTH / 2 || !safe_name || safe_name[0] == '\0' ||
            strcmp(safe_name, ".") == 0 || strcmp(safe_name, "..") == 0 ||
            snprintf(components[component_count], sizeof(components[0]), "%s", safe_name) >= sizeof(components[0])) {
            if (!salvage_add_directory_placeholder(components, component_count, current_sector)) {
                return false;
            }
            component_count++;
            break;
        }
        component_count++;
        current_sector = adf->is_lnfs
                             ? swap_uint32_endian(((LFNDirectoryHeaderBlock*)sector_data)->parent)
                             : swap_uint32_endian(((DirectoryHeaderBlock*)sector_data)->parent);
    }

    for (size_t index = component_count; index > 0; index--) {
        const char* component = components[index - 1];
        int         written = snprintf(path + path_length, path_size - path_length, "%s%s",
                               path_length == 0 ? "" : RECOVERY_SEPARATOR, component);
        if (written < 0 || (size_t)written >= path_size - path_length) {
            return false;
        }
        path_length += (size_t)written;
    }

    return true;
}

int recovery_open_output(RecoveryOutput* output, const char* path) {
    output->path = path;
#ifdef __linux__
    output->fd = open_output_directory(path ? path : ".");
    if (output->fd < 0) {
        log_message(LOG_ERROR, "Cannot safely open recovery output directory.\n");
        return FN_FAIL;
    }
#endif
    return FN_OK;
}

void recovery_close_output(RecoveryOutput* output) {
#ifdef __linux__
    close(output->fd);
#else
    (void)output;
#endif
}

static int recovery_write(const RecoveryOutput* output, char* parent_path, const char* filename,
                          mem_buffer_t data, char saved_path[MAX_PATH_LENGTH]) {
    int n = snprintf(saved_path, MAX_PATH_LENGTH, "%s%s%s%s%s", output->path ? output->path : "",
                     output->path && *output->path ? RECOVERY_SEPARATOR : "", parent_path ? parent_path : "",
                     parent_path && *parent_path ? RECOVERY_SEPARATOR : "", filename);
    if (n < 0 || n >= MAX_PATH_LENGTH) return FN_FAIL;
#ifdef __linux__
    int fd = dup(output->fd);
    if (fd < 0) return FN_FAIL;
    for (char* name = parent_path; name && *name;) {
        char* next = strchr(name, '/');
        if (next) *next++ = '\0';
        int child = open_output_directory_at(fd, name);
        close(fd);
        if (child < 0) return FN_FAIL;
        fd = child;
        name = next;
    }
    int result = write_new_file_at(fd, filename, data, NULL);
    close(fd);
    return result;
#else
    const char* unique_path = get_unique_file_name(saved_path);
    if (!unique_path || write_data_to_file(unique_path, data) != FN_OK) return FN_FAIL;
    if (unique_path != saved_path) snprintf(saved_path, MAX_PATH_LENGTH, "%s", unique_path);
    return FN_OK;
#endif
}

static int salvage_save_file(const ADF_File* adf, uint32_t header_sector, const RecoveryOutput* output, uint8_t* buffer, size_t buffer_size) {
    uint8_t* sector_data = adf->data + header_sector * SECTOR_SIZE;
    char     amiga_filename[MAX_LFN_NAME_LENGTH + 1];
    char     filename[MAX_LFN_NAME_LENGTH + 1];
    char     parent_path[MAX_PATH_LENGTH];
    char     output_path[MAX_PATH_LENGTH];

    if (!salvage_read_name(adf, header_sector, false, amiga_filename, sizeof(amiga_filename))) return FN_FAIL;
    if (!*amiga_filename) snprintf(amiga_filename, sizeof(amiga_filename), "file_$%u", header_sector);
#ifdef __linux__
    const char* safe_filename = amiga_filename;
#else
    const char* safe_filename = sanitize_amiga_filename(amiga_filename);
#endif
    if (!safe_filename || snprintf(filename, sizeof(filename), "%s", safe_filename) >= sizeof(filename)) {
        return FN_FAIL;
    }

    uint32_t parent_sector = adf->is_lnfs
                                 ? swap_uint32_endian(((LFNFileHeaderBlock*)sector_data)->parent)
                                 : swap_uint32_endian(((FileHeaderBlock*)sector_data)->parent);
    if (!salvage_build_parent_path(adf, parent_sector, parent_path, sizeof(parent_path))) {
        return FN_FAIL;
    }

    if (recovery_write(output, parent_path, filename, mem_buffer_borrow(buffer, buffer_size), output_path) != FN_OK) {
        return FN_FAIL;
    }

    if (show_messages) {
        printf("Recovered file \"%s%s%s\" to \"%s%s%s\" (%zu bytes).\n",
               C_FIL, amiga_filename, C_RST, C_FIL, output_path, C_RST, buffer_size);
    }
    return FN_OK;
}

static int salvage_extract_file_header(const ADF_File* adf, uint32_t header_sector, const RecoveryOutput* output, vector_t* recovered_sectors) {
    vector_t data_blocks;
    vector_init(&data_blocks);
    uint32_t data_size = 0;
    uint8_t* buffer = NULL;
    int      result = FN_FAIL;

    if (!salvage_collect_header_data_blocks(adf, header_sector, &data_blocks, &data_size)) {
        goto cleanup;
    }

    uint32_t data_block_size = adf->is_ffs ? SECTOR_SIZE : OFS_DATA_SIZE;
    uint32_t expected_blocks = (data_size + data_block_size - 1) / data_block_size;
    if (data_blocks.size != expected_blocks) {
        goto cleanup;
    }

    if (data_size > 0) {
        buffer = (uint8_t*)calloc(data_size, sizeof(uint8_t));
        if (!buffer) {
            goto cleanup;
        }

        size_t bytes_extracted = 0;
        if (adf_extract_data_sectors_to_buffer_dt(adf, buffer, &data_blocks, data_size, header_sector, 1, &bytes_extracted) != FN_OK ||
            bytes_extracted == 0) {
            goto cleanup;
        }
        data_size = (uint32_t)bytes_extracted;
    }

    if (salvage_save_file(adf, header_sector, output, buffer, data_size) != FN_OK) {
        log_message(LOG_ERROR, "Could not safely save recovered file from sector %u.\n", header_sector);
        result = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }
    vector_add_array_distinct(recovered_sectors, &data_blocks);
    result = FN_OK;

cleanup:
    if (buffer) {
        free(buffer);
    }
    vector_cleanup(&data_blocks);
    return result;
}

static void salvage_collect_orphan_data(const ADF_File* adf, const vector_t* recovered_sectors, FileOrphans* orphans) {
    for (uint32_t sector = 2; sector < adf->num_sectors; sector++) {
        uint8_t* sector_data = adf->data + sector * SECTOR_SIZE;
        if (vector_contains(recovered_sectors, sector) ||
            !is_sector_type_data(sector_data) ||
            !adf_is_block_checksum_valid(sector_data, CHECKSUM_POSITION_IN_COMMON_BLOCK)) {
            continue;
        }

        DataBlockOFS* data_block = (DataBlockOFS*)sector_data;
        uint32_t      seq_num = swap_uint32_endian(data_block->seq_num);
        uint32_t      data_size = swap_uint32_endian(data_block->data_size);
        if (seq_num == 0 || seq_num >= adf->num_sectors || data_size == 0 || data_size > OFS_DATA_SIZE) {
            continue;
        }

        OrphanOFSDataBlock orphan_block = {
          .sector = sector,
          .header_key = swap_uint32_endian(data_block->header_key),
          .seq_num = seq_num,
          .data_size = data_size,
          .next_data = swap_uint32_endian(data_block->next_data)};
        FileOrphan* orphan = FileOrphans_find_or_create(orphans, &orphan_block);
        FileOrphan_add_data_block(orphan, &orphan_block);
    }
}

int recovery_save_orphan(const RecoveryOutput* output, const ADF_File* adf, const FileOrphan* orphan,
                         uint8_t* buffer, char filename[MAX_PATH_LENGTH], char saved_path[MAX_PATH_LENGTH]) {
    const char* base = get_last_path_component(adf->filename);
    const char* dot = strrchr(base, '.');
    size_t length = dot ? (size_t)(dot - base) : strlen(base);
    if (length >= MAX_PATH_LENGTH || orphan->size > orphan->max_seq) return FN_FAIL;
    size_t missing = orphan->max_seq - orphan->size;
    int n = missing ? snprintf(filename, MAX_PATH_LENGTH, "%.*s__file_$%x-(%s%zu blks missing).dat",
                               (int)length, base, orphan->header_key, orphan->is_exact ? "" : "+", missing)
                    : snprintf(filename, MAX_PATH_LENGTH, "%.*s__file_$%x.dat", (int)length, base, orphan->header_key);
    if (n < 0 || n >= MAX_PATH_LENGTH) return FN_FAIL;
    return recovery_write(output, NULL, filename, mem_buffer_borrow(buffer, orphan->file_size), saved_path);
}

int adf_salvage(const ADF_File* adf, char* output_dir) {
    if (!adf || !adf->data) {
        return FN_FAIL;
    }

    RecoveryOutput output;
    if (recovery_open_output(&output, output_dir) != FN_OK) return ERRORLEVEL_FILE_ACCESS_ERROR;
    int result = FN_OK;
    vector_t recovered_sectors;
    vector_init(&recovered_sectors);
    FileOrphans orphans;
    FileOrphans_init(&orphans);
    int recovered_files = 0;

    for (uint32_t sector = 2; sector < adf->num_sectors; sector++) {
        if (!salvage_is_file_header(adf, sector)) continue;
        int status = salvage_extract_file_header(adf, sector, &output, &recovered_sectors);
        if (status == ERRORLEVEL_FILE_ACCESS_ERROR) {
            result = status;
            goto cleanup;
        }
        if (status == FN_OK) recovered_files++;
    }

    salvage_collect_orphan_data(adf, &recovered_sectors, &orphans);
    for (size_t index = 0; index < orphans.size; index++) {
        FileOrphan* orphan = &orphans.file_orphans[index];
        FileOrphan_process(orphan);
        uint8_t* buffer = NULL;
        if (adf_extract_file_orphan_to_buffer_dt(adf, orphan, &buffer) == FN_OK) {
            char filename[MAX_PATH_LENGTH], saved_path[MAX_PATH_LENGTH];
            if (recovery_save_orphan(&output, adf, orphan, buffer, filename, saved_path) != FN_OK) {
                log_message(LOG_ERROR, "Could not safely save orphan from header %u.\n", orphan->header_key);
                result = ERRORLEVEL_FILE_ACCESS_ERROR;
            } else {
                recovered_files++;
                if (show_messages) printf("Recovered file \"%s%s%s\" to \"%s%s%s\" (%zu bytes).\n",
                                          C_FIL, filename, C_RST, C_FIL, saved_path, C_RST, (size_t)orphan->file_size);
            }
        }
        if (buffer) free(buffer);
        if (result != FN_OK) break;
    }

cleanup:
    recovery_close_output(&output);
    if (show_messages) {
        printf("Salvaged %d file(s).\n", recovered_files);
    }

    FileOrphans_free(&orphans);
    vector_cleanup(&recovered_sectors);
    return result;
}
