#include <stdio.h>
#include <string.h>

#include "../utils/adf_extract.h"
#include "../utils/adf_operations.h"
#include "../utils/blocks.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/utils-file.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_EXTRACT_ADF "extract-adf"
#define CMD_EXTRACT_ADF_PARAMS "<adf> [output_dir]"
#define CMD_EXTRACT_ADF_PARAMS_VALUES \
    "  " PARAM_ADF                    \
    "  [output_dir] = destination directory (defaults to the ADF filename without extension)\n"
#define CMD_EXTRACT_ADF_DESC "Extract the full ADF directory tree"
#define CMD_EXTRACT_ADF_EXAMPLE                                    \
    "  " CMD_EXTRACT_ADF                                           \
    " disk.adf files - extract all files from disk.adf to files\n" \
    "  " CMD_EXTRACT_ADF " disk.adf - extract all files from disk.adf to disk"

typedef struct
{
    size_t directories;
    size_t files;
} ExtractionSummary;

static LocalFileMetadata entry_metadata(const DirectoryEntry* entry) {
    LocalFileMetadata metadata = {.modification_time = {.days = entry->amiga_days, .mins = entry->amiga_mins, .ticks = entry->amiga_ticks},
                                  .protection = decode_protection_flags(entry->amiga_protection)};
    return metadata;
}

static bool get_root_metadata(const ADF_File* adf, LocalFileMetadata* metadata) {
    RootBlock* rootblock = Block_new_sector(sizeof(RootBlock), adf, adf->rootblock_sector);
    if (!rootblock) {
        return false;
    }

    metadata->modification_time.days = swap_uint32_endian(rootblock->r_days);
    metadata->modification_time.mins = swap_uint32_endian(rootblock->r_mins);
    metadata->modification_time.ticks = swap_uint32_endian(rootblock->r_ticks);
    metadata->protection.is_writable = true;
    free(rootblock);
    return true;
}

static bool extract_file_entry(const ADF_File* adf, const DirectoryEntry* entry, const ExtractDirectory* parent) {
    LocalFileMetadata metadata = entry_metadata(entry);
    mem_buffer_t buffer = mem_buffer_init();
    size_t block_count;
    bool ok = adf_read_extract_data(adf, entry->sector, false, -1, &buffer, &block_count) == FN_OK &&
              extract_directory_write(parent, entry->filename, buffer, &metadata);
    mem_buffer_free(&buffer);
    return ok;
}

static int extract_directory_tree(const ADF_File* adf, const char* output_directory) {
    DirectoryEntries entries;
    ExtractDirectory** directory_by_sector = NULL;
    ExtractionSummary summary = {0};
    LocalFileMetadata root_metadata = {0};
    int               result = FN_FAIL;

    DirectoryEntries_init(&entries);
    if (adf_extract_entries(adf, &entries) != FN_OK) {
        log_message(LOG_ERROR, "Unable to extract tree: invalid entry, link, unsafe name or collision.\n");
        goto cleanup;
    }

    for (size_t index = 0; index < entries.size; index++) {
        if (entries.array[index].is_dir) {
            summary.directories++;
        } else {
            summary.files++;
        }
    }

    if (test_run) {
        if (show_messages) {
            printf("Would extract %zu directories and %zu files to %s.\n", summary.directories, summary.files, output_directory);
        }
        result = FN_OK;
        goto cleanup;
    }

    directory_by_sector = calloc(adf->num_sectors, sizeof(*directory_by_sector));
    if (!directory_by_sector) goto cleanup;
    ExtractDirectory root;
    if (!extract_directory_create(&root, NULL, output_directory)) {
        log_message(LOG_ERROR, "Unable to create extraction root: %s\n", output_directory);
        goto cleanup;
    }

    directory_by_sector[adf->rootblock_sector] = &root;
    for (size_t index = 0; index < entries.size; index++) {
        const DirectoryEntry* entry = &entries.array[index];
        ExtractDirectory* parent = directory_by_sector[entry->parent];
        if (entry->is_dir) {
            ExtractDirectory* dir = malloc(sizeof(*dir));
            if (!dir || !extract_directory_create(dir, parent, entry->filename)) {
                if (dir) free(dir);
                log_message(LOG_ERROR, "Unable to create extracted directory: %s\n", entry->path);
                goto cleanup;
            }
            directory_by_sector[entry->sector] = dir;
        } else if (!extract_file_entry(adf, entry, parent)) {
            log_message(LOG_ERROR, "Unable to extract ADF file: %s\n", entry->path);
            goto cleanup;
        }
    }

    for (size_t index = 0; index < entries.size; index++) {
        const DirectoryEntry* entry = &entries.array[index];
        if (!entry->is_dir) continue;
        LocalFileMetadata metadata = entry_metadata(entry);
        if (!extract_directory_metadata(directory_by_sector[entry->sector], &metadata)) {
            log_message(LOG_ERROR, "Unable to restore metadata for extracted directory: %s\n", entry->path);
            goto cleanup;
        }
    }

    if (!get_root_metadata(adf, &root_metadata) ||
        !extract_directory_metadata(&root, &root_metadata)) {
        log_message(LOG_ERROR, "Unable to restore metadata for extracted root directory: %s\n", output_directory);
        goto cleanup;
    }

    if (show_messages) {
        printf("Extracted %zu directories and %zu files to %s.\n", summary.directories, summary.files, output_directory);
    }
    result = FN_OK;

cleanup:
    if (directory_by_sector) {
        for (size_t i = 0; i < adf->num_sectors; ++i) {
            if (!directory_by_sector[i]) continue;
            extract_directory_close(directory_by_sector[i]);
            if (i != (size_t)adf->rootblock_sector) free(directory_by_sector[i]);
        }
        free(directory_by_sector);
    }
    DirectoryEntries_free(&entries);
    return result;
}

static int execute(int params_count, char* params[]) {
    int       errorlevel = ERRORLEVEL_OK;
    ADF_File* adf = NULL;
    char      output_directory[MAX_PATH_LENGTH];

    errorlevel = validate_param_count_full(params_count, 3, CMD_EXTRACT_ADF, CMD_EXTRACT_ADF_PARAMS, CMD_EXTRACT_ADF_PARAMS_VALUES, CMD_EXTRACT_ADF_DESC, CMD_EXTRACT_ADF_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (params_count > 4 || (params_count == 4 && params[3][0] == '-')) {
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    adf = image_read(params[2]);
    errorlevel = validate_dos_adf(adf, params[2], false);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (params_count > 3) {
        if (snprintf(output_directory, sizeof(output_directory), "%s", params[3]) >= sizeof(output_directory)) {
            log_message(LOG_ERROR, "Output directory path is too long.\n");
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
    } else if (!get_default_extraction_directory(params[2], output_directory, sizeof(output_directory))) {
        log_message(LOG_ERROR, "Unable to derive the default output directory.\n");
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    if (extract_directory_tree(adf, output_directory) != FN_OK) {
        errorlevel = ERRORLEVEL_EXTRACT_ERROR;
    }

cleanup:
    if (adf) adf_free(adf);
    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(extract_adf, EXTRACT_ADF, 2, false, "fs", "extract-all");