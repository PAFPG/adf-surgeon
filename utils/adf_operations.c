#include "adf_operations.h"
#include "adf_print_sector_details.h"
#include "adf_integrity.h"
#include "adf_links.h"
#include "adf_sector_usage.h"
#include "salvage.h"

#include <ctype.h>
#include <math.h>
#include <stddef.h>  // for offsetof
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "blocks.h"
#include "bootblocks.h"
#include "color.h"
#include "common.h"
#include "constants.h"
#include "eadf.h"
#include "file_database.h"
#include "entities/hash_table.h"
#include "entities/orphan_entry.h"
#include "globals.h"
#include "hashes/ascii.h"
#include "hashes/crc32.h"
#include "hashes/entropy.h"
#include "lfn.h"
#include "pl_enc.h"
#include "utils.h"
#include "utils-file.h"
#include "version_parse.h"
#include "logs.h"
#include "archives/dms/dms.h"
#include "print.h"

// Helper function to check if an entry is a directory
int is_directory(const DirectoryEntry* entry) {
    return entry->is_dir || strchr(entry->path, '/') != NULL;
}

// Comparator function for qsort
int compare_filenames(const void* a, const void* b) {
    DirectoryEntry* entry_a = (DirectoryEntry*)a;
    DirectoryEntry* entry_b = (DirectoryEntry*)b;

    // Separate directories and files
    int is_dir_a = is_directory(entry_a);
    int is_dir_b = is_directory(entry_b);

    // Group directories first, then files
    if (is_dir_a != is_dir_b) {
        return is_dir_b - is_dir_a;  // Directories before files
    }

    // If both are in the same group (both directories or both files), compare case-insensitively
    return strcmpi(entry_a->path, entry_b->path);  // Use the built-in case-insensitive comparison
}

void free_vector(void* value) {
    vector_t* list = (vector_t*)value;
    vector_cleanup(list);
    free(value);
}

int track_identifier_cmp(const void* a, const void* b) {
    const Track_Identifier* ti1 = (const Track_Identifier*)a;
    const Track_Identifier* ti2 = (const Track_Identifier*)b;
    if (ti1->cylinder == ti2->cylinder && ti1->track == ti2->track) {
        return 0;
    }
    return 1;
}

bool add_unique_track_dt(struct_vector_t* unique_tracks, uint8_t cylinder, uint8_t track) {
    Track_Identifier t = {
      .cylinder = cylinder,
      .track = track};
    return (bool)struct_vector_push_distinct(unique_tracks, &t, track_identifier_cmp);
}

int is_extended_adf(uint8_t* data) {
    // Check for "UAE-1ADF" magic (55 41 45 2D 31 41 44 46)
    const uint8_t magic[] = {0x55, 0x41, 0x45, 0x2D, 0x31, 0x41, 0x44, 0x46};
    return memcmp(data, magic, sizeof(magic)) == 0;
}

// Function to free memory allocated for the ADF file structure
void adf_free(ADF_File* adf) {
    if (adf) {
        if (adf->data != NULL) {
            free(adf->data);
        }
        if (adf->original_data != NULL) {
            free(adf->original_data);
        }
        if (adf->filename != NULL) {
            free(adf->filename);
        }
        free(adf);
    }
}

void adf_restore(const ADF_File* adf) {
    if (!adf->data || !adf->original_data) {
        return;
    }
    memcpy(adf->data, adf->original_data, adf->filesize);
}

ADF_File* adf_create_from_buffer(mem_buffer_t source, char* filename) {
    uint8_t* buffer = source.data;
    size_t   size = source.size;

    if (!buffer || size < SECTOR_SIZE) {
        log_message(LOG_ERROR, ERROR_INVALID_ADF_FILE);
        return NULL;
    }

    if (is_extended_adf(buffer)) {
        mem_buffer_t decoded = eadf_decode_to_adf(source);
        ADF_File*    adf;
        if (!decoded.data) {
            log_message(LOG_ERROR, "Unable to recover standard Amiga sectors from Extended ADF.\n");
            return NULL;
        }
        adf = adf_create_from_buffer(decoded, filename);
        mem_buffer_free(&decoded);
        if (adf) {
            adf->is_converted = true;
            adf->is_extended = true;
            adf->is_read_only = true;
        }
        return adf;
    }

    if ((size != NUM_SECTORS * SECTOR_SIZE) && show_verbose_messages) {
        log_message(LOG_WARNING, "ADF has nonstandard size %u (too short or too long), some operations will not work properly.\n", size);
    }

    if ((size == NUM_SECTORS_HD * SECTOR_SIZE) && show_verbose_messages) {
        log_message(LOG_WARNING, "HD ADF detected.\n");
    }

    uint8_t* data = malloc(size);
    uint8_t* original_data = malloc(size);
    if (!data) {
        log_message(LOG_ERROR, ERROR_MEMORY_ALLOCATION_FAILED);
        return NULL;
    }

    if (!original_data) {
        log_message(LOG_ERROR, ERROR_MEMORY_ALLOCATION_FAILED);
        free(data);
        return NULL;
    }

    ADF_File* adf = calloc(1, sizeof(ADF_File));
    if (!adf) {
        free(data);
        free(original_data);
        return NULL;
    }

    memcpy(data, buffer, size);
    memcpy(original_data, buffer, size);

    adf->data = data;
    adf->original_data = original_data;

    bool extension = get_file_extension(filename);

    adf_fill_fields(adf, filename, size, 0, 0);

    return adf;
}

bool has_correct_ofs_data_blocks(ADF_File* adf) {
    for (size_t sector = 2; sector < adf->num_sectors; ++sector) {
        if (adf_is_valid_ofs_data_block(adf, (uint32_t)sector)) {
            return 1;
        }
    }
    return 0;
}

void adf_fill_fields(ADF_File* adf, const char* filename, size_t file_size, int is_aligned, int quiet) {
    if (!adf || !filename || file_size == 0) {
        return;
    }

    adf->is_extended = is_extended_adf(adf->data);
    adf->is_underdump = 0;
    adf->is_overdump = 0;
    adf->is_read_only = false;  // Default to false, will be set later if needed
    adf->is_converted = false;
    if (!is_aligned) {
        adf->filename = strdup(filename);
        adf->original_file_extension = get_file_extension(filename);
    }
    adf->filesize = file_size;

    if (!is_aligned) {
        adf->num_sectors = file_size / SECTOR_SIZE;
        adf->original_num_sectors = adf->num_sectors;
    } else {
        // store original num_sectors for track comparison
        adf->original_num_sectors = adf->num_sectors;
        adf->num_sectors = file_size / SECTOR_SIZE;
    }

    adf->is_hd = adf->num_sectors >= NUM_SECTORS_HD;
    adf->is_underdump = adf->is_hd ? file_size < NUM_SECTORS_HD * SECTOR_SIZE : file_size < NUM_SECTORS * SECTOR_SIZE;
    adf->is_overdump = adf->is_hd ? file_size > NUM_SECTORS_HD * SECTOR_SIZE : file_size > NUM_SECTORS * SECTOR_SIZE;
    adf->is_read_only = is_adf_read_only(filename);

    BootBlock* bb = Block_new_sector(sizeof(BootBlock), adf, 0);
    Bootblock_getDiskTypeFlags(bb, &adf->is_ffs, &adf->is_intl, &adf->is_dirc, &adf->is_lnfs, &adf->is_nodos);
    adf->is_bootable = !adf->is_nodos && adf_is_bootblock_checksum_correct(adf->data);
    free(bb);

    if (!adf->is_nodos) {
        bool has_ofs_blocks = has_correct_ofs_data_blocks(adf);

        if (adf->is_ffs && has_ofs_blocks) {
            if (show_verbose_messages) {
                printf("Bootblock type is FFS but disk has OFS Data Blocks! Probably BootBlock is wrong!\n");
            }
            adf->is_ffs = 0;
        } else if (!adf->is_ffs && !has_ofs_blocks) {
            bool has_file_data = false;
            for (uint32_t sector = 2; sector < adf->num_sectors; ++sector) {
                uint8_t* sector_data = adf->data + sector * SECTOR_SIZE;
                if (is_sector_type_header(sector_data) &&
                    is_sector_secondary_type_file_header(sector_data) &&
                    adf_is_block_checksum_valid(sector_data, CHECKSUM_POSITION_IN_COMMON_BLOCK) &&
                    read_sector_long(adf, sector, offsetof(FileHeaderBlock, byte_size)) > 0 &&
                    adf_is_sector_num_valid(adf, read_sector_long(adf, sector, offsetof(FileHeaderBlock, data_blocks) + (HASH_TABLE_SIZE - 1) * sizeof(uint32_t)), 2)) {
                    has_file_data = true;
                    break;
                }
            }
            if (has_file_data) {
                if (show_verbose_messages) {
                    printf("Bootblock type is OFS but disk don't have any OFS Data Blocks! Probably BootBlock is wrong!\n");
                }
                adf->is_ffs = 1;
            }
        }
    }

    uint32_t rootblock_sector = adf_get_rootblock_sector(adf, quiet);
    if (!adf_is_sector_num_valid(adf, rootblock_sector, 2)) {
        if (show_verbose_messages) {
            log_message(LOG_ERROR, "Rootblock not found, probably not a DOS disk.\n");
        }
        rootblock_sector = -1;
    }
    adf->rootblock_sector = rootblock_sector;

    int bitmap_sector = bam != -1 ? bam : adf_find_bam_sector(adf, quiet);

    if (bitmap_sector >= 2 && bitmap_sector < (int)adf->num_sectors) {
        adf->bitmap_block = (uint32_t*)(adf->data + bitmap_sector * SECTOR_SIZE);
        adf->bitmap_sector = bitmap_sector;
    } else {
        adf->bitmap_block = NULL;
        adf->bitmap_sector = bitmap_sector;
    }
}

ADF_File* dms_read(const char* dms_path) {
    ADF_File* adf = NULL;

    // Read file to buffer
    FILE* file = fopen(dms_path, "rb");
    if (!file) {
        goto cleanup;
    }

    // Get the file size
    fseek(file, 0, SEEK_END);
    long file_size = ftell(file);
    fseek(file, 0, SEEK_SET);

    if (file_size / SECTOR_SIZE < 2) {
        log_message(LOG_ERROR, ERROR_INVALID_ADF_FILE);
        goto cleanup;
    }

    // Allocate memory for the entire data file
    uint8_t* data = calloc(file_size, sizeof(uint8_t));
    if (!data) {
        fclose(file);
        log_message(LOG_ERROR, ERROR_MEMORY_ALLOCATION_FAILED);
        goto cleanup;
    }

    // Read the entire file into memory
    fread(data, 1, file_size, file);

    fclose(file);

    mem_buffer_t unpacked_image = mem_buffer_init();
    mem_buffer_t dms_input = mem_buffer_borrow(data, file_size);

    uint16_t result = extractDMS(&dms_input, &unpacked_image);
    if (result != NO_PROBLEM) {
        errMsg(result, NULL, NULL);
        goto cleanup;
    } else {
        adf = adf_create_from_buffer(unpacked_image, (char*)dms_path);
        adf->is_converted = true;
    }

cleanup:
    if (data) {
        free(data);
        data = NULL;
    }
    mem_buffer_free(&unpacked_image);

    return adf;
}

ADF_File* adf_read(const char* filename) {
#ifdef __linux__
    return load_raw_image(filename);
#else
    FILE* file = fopen(filename, "rb");
    if (!file) {
        return NULL;
    }

    // Get the file size
    fseek(file, 0, SEEK_END);
    long file_size = ftell(file);
    fseek(file, 0, SEEK_SET);

    if (file_size / SECTOR_SIZE < 2) {
        log_message(LOG_ERROR, ERROR_INVALID_ADF_FILE);
        return NULL;
    }

    // Allocate memory for the entire ADF file
    uint8_t* data = malloc(file_size);
    uint8_t* original_data = malloc(file_size);
    if (!data || !original_data) {
        fclose(file);
        log_message(LOG_ERROR, ERROR_MEMORY_ALLOCATION_FAILED);
        return NULL;
    }

    // Read the entire file into memory
    fread(data, 1, file_size, file);

    // Make copy - to compare later for changes
    memcpy(original_data, data, file_size);

    fclose(file);

    if (is_extended_adf(data)) {
        mem_buffer_t decoded = eadf_decode_to_adf(mem_buffer_borrow(data, file_size));
        ADF_File*    adf;
        free(data);
        free(original_data);
        if (!decoded.data) {
            log_message(LOG_ERROR, "Unable to recover standard Amiga sectors from Extended ADF.\n");
            return NULL;
        }
        adf = adf_create_from_buffer(decoded, (char*)filename);
        mem_buffer_free(&decoded);
        if (adf) {
            adf->is_converted = true;
            adf->is_extended = true;
            adf->is_read_only = true;
        }
        return adf;
    }

    if ((file_size != NUM_SECTORS * SECTOR_SIZE) && show_verbose_messages) {
        log_message(LOG_WARNING, "ADF has nonstandard size %u (too short or too long), some operations will not work properly.\n", file_size);
    }

    if ((file_size == NUM_SECTORS_HD * SECTOR_SIZE) && show_verbose_messages) {
        log_message(LOG_WARNING, "HD ADF detected.\n");
    }

    // Create the ADF_File structure
    ADF_File* adf = calloc(1, sizeof(ADF_File));
    if (!adf) {
        free(data);
        free(original_data);
        log_message(LOG_ERROR, ERROR_MEMORY_ALLOCATION_FAILED);
        return NULL;
    }

    adf->data = data;
    adf->original_data = original_data;

    adf_fill_fields(adf, filename, file_size, 0, 0);

    return adf;
#endif
}

void adf_align_data(ADF_File* adf) {
    if (!adf) {
        return;
    }

    // Align the data to the 901120 bytes (standard ADF size)
    size_t aligned_size = NUM_SECTORS * SECTOR_SIZE;

    if (adf->filesize == aligned_size) {
        return;
    }

    uint8_t* aligned_data = calloc(aligned_size, sizeof(uint8_t));
    uint8_t* original_aligned_data = calloc(aligned_size, sizeof(uint8_t));
    if (!aligned_data || !original_aligned_data) {
        log_message(LOG_ERROR, ERROR_MEMORY_ALLOCATION_FAILED);
        free(aligned_data);
        free(original_aligned_data);
        return;
    }

    // Copy the original data (max. 901120 bytes) to the aligned buffer
    memcpy(aligned_data, adf->data, adf->filesize > aligned_size ? aligned_size : adf->filesize);
    // Copy also to original_data
    memcpy(original_aligned_data, aligned_data, aligned_size);
    free(adf->data);
    free(adf->original_data);
    adf->data = aligned_data;
    adf->original_data = original_aligned_data;

    adf_fill_fields(adf, adf->filename, aligned_size, 1, 1);
}

bool is_file_extension_handled_by_image_read(const char* extension) {
    if (!extension) return false;
#ifdef __linux__
    return strcmpi(extension, ".adf") == 0;
#else
    return strcmpi(extension, ".adf") == 0 ||
           strcmpi(extension, ".eadf") == 0 ||
           strcmpi(extension, ".dms") == 0 ||
           strcmpi(extension, ".ipf") == 0;
#endif
}

ADF_File* image_read(const char* path) {
#ifdef __linux__
    return adf_read(path);
#else
    const char* image_extension;

    if (!path) return NULL;
    if (!file_exists(path)) return NULL;

    image_extension = strrchr(path, '.');
    if (!is_file_extension_handled_by_image_read(image_extension)) {
        log_message(LOG_ERROR, "Unsupported image format\n");
        return NULL;
    }

    if (strcmpi(image_extension, ".adf") == 0 || strcmpi(image_extension, ".eadf") == 0) {
        return adf_read(path);
    } else if (strcmpi(image_extension, ".dms") == 0) {
        return dms_read(path);
    } else if (strcmpi(image_extension, ".ipf") == 0) {
        return ipf_read(path);
    }

    return NULL;
#endif
}

static int write_image_to_path(const char* path, const ADF_File* adf, size_t size) {
#ifdef __linux__
    (void)size;
    return save_new_image(path, adf);
#else
    FILE* file = fopen(path, "wb");
    if (!file) {
        log_message(LOG_ERROR, "Unable to open file %s for writing\n", path);
        return FN_FAIL;
    }
    bool written = fwrite(adf->data, 1, size, file) == size;
    if (!written) log_message(LOG_ERROR, "Failed to write sector data to file\n");
    return fclose(file) == 0 && written ? FN_OK : FN_FAIL;
#endif
}

static int write_image_file(const ADF_File* adf, int force) {
#ifdef __linux__
    if (out) return write_image_to_path(out, adf, adf->filesize);
    if (!force && !is_adf_dirty(adf)) return FN_OK;
    return replace_raw_image(adf, !no_backup);
#else
    char adf_full_path[MAX_PATH_LENGTH] = {0};

    // A read-only source file can still be used when writing to a separate
    // --out path. Extended ADF remains read-only because its decoded standard
    // ADF buffer cannot be written back without losing format-specific data.
    if (adf->is_read_only && (out == NULL || adf->is_extended)) {
        log_message(LOG_ERROR, "This image format is read-only.\n");
        return FN_FAIL;
    }

    if (!force) {
        if (!is_adf_dirty(adf)) {
            if (show_verbose_messages) {
                printf("Save to ADF file will be skipped.\n");
            }
            return FN_OK;
        }
    }

    if (!adf->is_converted) {
        if (!no_backup && out == NULL) {
            create_backup_copy(adf);
        }

        // Clear read only attribute if set
        if (out == NULL && clear_read_only_attribute(adf->filename) != 0) {
            log_message(LOG_ERROR, "Unable to clear read-only attribute and write changes to %s\n", adf->filename);
            return FN_FAIL;
        }
    }
    // If the image is converted (e.g. from DMS or ADZ), we need to write to a new ADF file
    if (adf->is_converted) {
        replace_file_extension(adf->filename, ".adf", adf_full_path);
    } else {
        strncpy(adf_full_path, adf->filename, sizeof(adf_full_path) - 1);
    }

    char* dest_file = out == NULL ? adf_full_path : out;
    int   result = write_image_to_path(dest_file, adf, (size_t)SECTOR_SIZE * adf->num_sectors);
    if (result == FN_OK && show_verbose_messages) {
        printf("Changes have been successfully written to the %s file.\n", dest_file);
    }
    return result;
#endif
}

int adf_write_image(const ADF_File* adf, int force) {
    if (test_run) return FN_OK;
    return write_image_file(adf, force);
}

int adf_write_extracted_image(const ADF_File* adf) {
    if (test_run) {
        return FN_FAIL;
    }

    return write_image_to_path(out == NULL ? adf->filename : out, adf, adf->filesize);
}

int adf_write(const ADF_File* adf) {
    return adf_write_image(adf, 0);
}

int adf_force_write(const ADF_File* adf) {
    return adf_write_image(adf, 1);
}

int adf_copy_sectors(const ADF_File* source_adf, ADF_File* dest_adf, vector_t* source_sectors) {
    // Copy sectors one by one
    for (size_t i = 0; i < source_sectors->size; ++i) {
        if (show_verbose_messages) {
            printf("Copying sector %d\n", i);
        }
        uint32_t source_sector = source_sectors->data[i];

        // Ensure source sector is valid
        if (!adf_is_sector_num_valid(source_adf, source_sector, 0) && source_sector < dest_adf->num_sectors) {
            log_message(LOG_ERROR, "Sector value wrong!\n");
            return FN_FAIL;
        }

        // Calculate byte offsets of source and destination sectors
        size_t offset = source_sector * SECTOR_SIZE;

        // Copy sector data from source to destination using memcpy
        memcpy(dest_adf->data + offset, source_adf->data + offset, SECTOR_SIZE);
    }
    return FN_OK;
}

void adf_wipe_sectors_dt(const ADF_File* adf, vector_t* sectors) {
    vector_t bootblock_sectors;
    vector_init(&bootblock_sectors);
    adf_get_bootblock_sectors(adf, &bootblock_sectors);

    // Wipe each sector
    for (size_t i = 0; i < sectors->size; ++i) {
        if (vector_find(&bootblock_sectors, sectors->data[i]) == -1) {
            adf_wipe_sector(adf, sectors->data[i]);
        }
    }

    vector_cleanup(&bootblock_sectors);
}

void adf_wipe_sector(const ADF_File* adf, const uint32_t sector) {
    // Ensure sector is within bounds
    if (!adf_is_sector_num_valid(adf, sector, 0)) {
        return;
    }

    // Calculate byte offset of the sector
    size_t offset = sector * SECTOR_SIZE;

    // Fill the sector with zeros using memset
    memset(adf->data + offset, 0, SECTOR_SIZE);
}

void adf_wipe_disk(const ADF_File* adf) {
    // Fill the whole image with zeros using memset
    memset(adf->data, 0, adf->filesize);
}

void str_to_upper(const char* const input, char* const output, size_t length, int intl) {
    for (int i = 0; i < length; i++) {
        output[i] = intl ? adf_intl_toupper(input[i]) : adf_toupper(input[i]);
    }
    output[length] = '\0';
}

void get_string_with_length(char* data, size_t length, uint8_t max_length, char* string) {
    // Read the label length from the sector data
    if (length > max_length) {
        length = max_length;  // Limit label length to maximum
    }

    // Copy the label from the sector data using memcpy
    if (length > 0) {
        memcpy(string, data, length);
    }
    string[length] = '\0';  // Null-terminate the string
}

void get_string_artifact(
    char*   data,        // Pointer to memory location containing the string
    size_t  length,      // Length of the string to "replace" with '_'
    uint8_t max_length,  // Maximum allowed length for the string
    char*   string       // Buffer to store the resulting string
) {
    size_t end_index = 0;

    // Find the null terminator within max_length
    while (end_index < max_length && data[end_index] != '\0') {
        end_index++;
    }

    if (end_index == length) {
        string[0] = '\0';
        return;
    }

    // Copy the string up to the null terminator or max_length
    memcpy(string, data, end_index);

    // Null-terminate the copied string
    string[end_index] = '\0';

    // Replace the first "length" characters with '_'
    for (size_t i = 0; i < length && i < end_index; i++) {
        string[i] = '_';
    }
}

DiskLabels adf_get_disk_labels(const ADF_File* adf, int apply_quotes) {
    DiskLabels labels = {"", ""};

    RootBlock* rb = Block_new_sector_verify(sizeof(RootBlock), adf, adf->rootblock_sector, SECTOR_IS_ROOTBLOCK);
    if (rb != NULL) {
        // Process disklabel
        get_string_with_length(rb->diskname, rb->name_len, MAX_NAME_LENGTH, labels.label);
        if (apply_quotes) {
            quote_if_space(labels.label);
        }

        // Process previousdisklabel
        get_string_artifact(rb->diskname, rb->name_len, MAX_NAME_LENGTH, labels.old_label);
        if (strlen(labels.old_label) > 0 && apply_quotes) {
            quote_if_space(labels.old_label);
        }

        free(rb);
    }

    return labels;
}

void adf_set_label(const ADF_File* adf, char* label) {
    if (adf->rootblock_sector != -1) {
        RootBlock* rb = Block_new_sector(sizeof(RootBlock), adf, adf->rootblock_sector);
        uint8_t    label_length = __min(strlen(label), MAX_NAME_LENGTH);
        strncpy(rb->diskname, label, label_length);
        rb->name_len = label_length;
        adf_update_block(adf, adf->rootblock_sector, rb);
        free(rb);
    }
}

int adf_set_root_metadata(ADF_File* adf, const char* label, const AmigaTime* timestamp) {
    if (!adf || !label || !timestamp || adf->rootblock_sector == -1) {
        return FN_FAIL;
    }

    RootBlock* rootblock = Block_new_sector(sizeof(RootBlock), adf, adf->rootblock_sector);
    if (!rootblock) {
        return FN_FAIL;
    }

    size_t label_length = __min(strlen(label), sizeof(rootblock->diskname));
    memset(rootblock->diskname, 0, sizeof(rootblock->diskname));
    memcpy(rootblock->diskname, label, label_length);
    rootblock->name_len = (uint8_t)label_length;

    rootblock->c_days = swap_uint32_endian(timestamp->days);
    rootblock->c_mins = swap_uint32_endian(timestamp->mins);
    rootblock->c_ticks = swap_uint32_endian(timestamp->ticks);
    rootblock->v_days = swap_uint32_endian(timestamp->days);
    rootblock->v_mins = swap_uint32_endian(timestamp->mins);
    rootblock->v_ticks = swap_uint32_endian(timestamp->ticks);
    rootblock->r_days = swap_uint32_endian(timestamp->days);
    rootblock->r_mins = swap_uint32_endian(timestamp->mins);
    rootblock->r_ticks = swap_uint32_endian(timestamp->ticks);

    adf_update_block(adf, adf->rootblock_sector, rootblock);
    free(rootblock);
    return FN_OK;
}

void adf_write_data_to_sectors(FILE* file, ADF_File* adf, uint32_t start_sector) {
    // Calculate the offset in the sector data
    size_t offset = start_sector * SECTOR_SIZE;

    // Seek to the start of the file data
    fseek(file, 0, SEEK_SET);

    // Allocate buffer to read file data
    uint8_t* buffer = (uint8_t*)malloc(SECTOR_SIZE * sizeof(uint8_t));
    if (!buffer) {
        log_message(LOG_ERROR, ERROR_MEMORY_ALLOCATION_FAILED);
        return;
    }

    // Write file data to sectors starting from the given sector
    while (1) {
        // Read data from the file
        size_t bytes_read = fread(buffer, sizeof(uint8_t), SECTOR_SIZE, file);

        // Copy data to sectors
        if (bytes_read > 0) {
            if (offset < adf->num_sectors * SECTOR_SIZE) {
                size_t bytes_to_copy = (offset + bytes_read <= adf->num_sectors * SECTOR_SIZE) ? bytes_read : (adf->num_sectors * SECTOR_SIZE - offset);
                memcpy(adf->data + offset, buffer, bytes_to_copy);
                offset += bytes_to_copy;
            } else {
                break;  // Stop if reached end of sectors
            }
        } else {
            break;  // Stop if end of file
        }
    }

    free(buffer);
}

int adf_read_data_from_sectors(const ADF_File* adf, char* output_file, vector_t* sectors) {
    size_t data_size = SECTOR_SIZE * sizeof(uint8_t) * sectors->size;
    // Allocate buffer to store data read from sectors
    uint8_t* buffer = (uint8_t*)calloc(sizeof(uint8_t), data_size);
    if (!buffer) {
        log_message(LOG_ERROR, ERROR_MEMORY_ALLOCATION_FAILED);
        return FN_FAIL;
    }

    // Write data from sectors to the output file
    for (uint32_t i = 0; i < sectors->size; ++i) {
        uint32_t sector = sectors->data[i];

        if (adf_is_sector_num_valid(adf, sector, 0)) {
            // Calculate the offset in the sector data
            size_t offset = sector * SECTOR_SIZE;

            // Copy data from sector to buffer
            memcpy(buffer + SECTOR_SIZE * i, adf->data + offset, SECTOR_SIZE);

            // Write buffer data to output file
            if (show_verbose_messages) {
                printf("Exporting sector %d...\n", sector);
            }
        } else {
            log_message(LOG_ERROR, "Sector %u is out of range\n", sector);
            free(buffer);
            return FN_FAIL;
        }
    }

    int result = write_data_to_file(output_file, mem_buffer_borrow(buffer, data_size));
    if (result == FN_OK) {
        printf("Sector(s) saved to \"%s\" (%zu bytes).\n", output_file, data_size);
    }

    free(buffer);
    return result;
}

bool adf_search_sector(const uint8_t* sector_data, const uint8_t* search_data, const size_t search_size, const bool starts_with) {
    if (!sector_data || !search_data || search_size > SECTOR_SIZE) {
        log_message(LOG_ERROR, "Invalid sector or search data\n");
        return false;
    }

    int match_offset = adf_search_sector_with_offset(sector_data, search_data, search_size);
    return match_offset >= 0 && (!starts_with || match_offset == 0);
}

int adf_search_sector_with_offset(const uint8_t* sector_data, const uint8_t* search_data, const size_t search_size) {
    if (!sector_data || !search_data || search_size > SECTOR_SIZE) {
        log_message(LOG_ERROR, "Invalid sector or search data\n");
        return -1;
    }

    if (search_size == 0) {
        return 0;
    }

    return os_memmem_search(sector_data, SECTOR_SIZE, search_data, search_size);
}

bool adf_search_buffer(const mem_buffer_t* buffer, const uint8_t* search_data, const size_t search_size) {
    if (!buffer) return false;

    if (os_memmem_search(buffer->data, buffer->size, search_data, search_size) != -1) {
        return true;  // Found match
    }

    return false;  // Not found
}

int adf_search_buffer_offset(const mem_buffer_t* buffer, const uint8_t* search_data, const size_t search_size) {
    if (!buffer) return -1;
    return os_memmem_search(buffer->data, buffer->size, search_data, search_size);
}

int does_sector_starts_with(const uint8_t* sector_data, const char* needle) {
    if (!sector_data) {
        log_message(LOG_ERROR, "Invalid sector data\n");
        return false;
    }

    // Check if the sector data matches the pattern for a bad sector
    size_t pattern_length = strlen(needle);

    if (memcmp(sector_data, needle, pattern_length) == 0) {
        return true;
    }

    return false;
}

int adf_is_bad_sector(const uint8_t* sector_data) {
    return does_sector_starts_with(sector_data, BAD_SECTOR_PATTERN);
}

int adf_is_dms_err_sector(const uint8_t* sector_data) {
    return does_sector_starts_with(sector_data, DMSERR_SECTOR_PATTERN);
}

int adf_is_wrong_mfm_decoded_sector(const uint8_t* sector_data) {
    return does_sector_starts_with(sector_data, WRONG_MFM_DECODED_PATTERN);
}

size_t adf_list_bad_sectors_dt(const ADF_File* adf, const bool show_tracks) {
    size_t bad_sectors_count = 0;

    // Iterate through each sector
    for (size_t sector = 0; sector < adf->num_sectors; ++sector) {
        int bad_sector_type = get_bad_sector_type(adf, sector);
        if (bad_sector_type != SECTOR_UNRECOGNIZED) {
            print_sector(sector, bad_sectors_count, show_tracks ? PRINT_MODE_TRACKS_WITH_SECTOR : PRINT_MODE_SECTOR, "%s%s%s\n", C_BAD, get_sector_category_name(bad_sector_type), C_RST);
            bad_sectors_count++;
        }
    }

    return bad_sectors_count;
}

size_t adf_search_and_wipe(const ADF_File* adf, uint8_t* search_data, size_t search_data_length, const bool starts_with) {
    size_t   matches = 0;
    vector_t bootblock_sectors;
    vector_init(&bootblock_sectors);
    adf_get_bootblock_sectors(adf, &bootblock_sectors);

    // Perform search in each sector
    for (uint32_t sector = 0; sector < adf->num_sectors; ++sector) {
        size_t offset = sector * SECTOR_SIZE;
        if (adf_search_sector(adf->data + offset, search_data, search_data_length, starts_with)) {
            if (vector_find(&bootblock_sectors, sector) != -1) {
                continue;
            }
            adf_wipe_sector(adf, sector);
            print_sector(sector, matches, PRINT_MODE_SECTOR, "Found match and wiped\n");
            matches++;
        }
    }

    vector_cleanup(&bootblock_sectors);
    return matches;
}

size_t adf_compare(const ADF_File* adf1, const ADF_File* adf2, int show_details, int only_diff) {
    if (adf1->num_sectors != adf2->num_sectors) {
        log_message(LOG_ERROR, "Different number of sectors in ADFs\n");
        return SIZE_MAX;
    }

    size_t different_sectors = 0;

    // Compare each sector of both ADF files
    for (size_t sector = 0; sector < adf1->num_sectors; ++sector) {
        // Calculate the offset in the sector data
        size_t offset = sector * SECTOR_SIZE;
        if (memcmp(adf1->data + offset, adf2->data + offset, SECTOR_SIZE) != 0) {
            if (show_details && show_messages) {
                print_block_diff_details(adf1, sector, adf2, sector, only_diff, -1);
            } else {
                print_sector(sector, different_sectors, PRINT_MODE_SECTOR, "not identical  [x]\n");
            }
            different_sectors++;  // Found a difference
        }
    }

    return different_sectors;
}

size_t adf_find_duplicated_tracks(const ADF_File* adf, const bool skip_empty) {
    size_t same_tracks = 0;

    // Initialize hash table for sector CRCs
    HashTable* hash_table = hash_init();

    const size_t sectors_per_track = SECTORS_PER_TRACK * (adf->is_hd ? 2 : 1);
    const size_t track_size = sectors_per_track * SECTOR_SIZE;
    for (size_t track = 0; track < adf->num_sectors / sectors_per_track; ++track) {
        size_t track_offset = track * track_size;

        if (skip_empty) {
            size_t sector = 0;
            while (sector < sectors_per_track && is_sector_empty(adf->data + track_offset + sector * SECTOR_SIZE)) ++sector;
            if (sector == sectors_per_track) continue;
        }

        uint32_t  key = calculate_crc32(mem_buffer_borrow(adf->data + track_offset, track_size));
        vector_t* group;
        // Probe past other byte sequences with the same CRC instead of hiding their groups.
        while ((group = hash_find(hash_table, key)) != NULL &&
               memcmp(adf->data + track_offset, adf->data + group->data[0] * track_size, track_size) != 0) {
            ++key;
        }
        if (!group) {
            group = vector_create();
            hash_add(hash_table, key, group);
        }
        vector_push(group, track);
    }

    // Iterate over hash table to count repeated CRCs and log duplicate sectors
    for (size_t i = 0; i < hash_table->bucket_count; ++i) {
        HashTableEntry* entry = hash_table->buckets[i];
        while (entry) {
            vector_t* track_list = (vector_t*)entry->value;
            if (track_list->size > 1) {
                size_t track_count = 0;
                // Multiple sectors share this CRC
                same_tracks += (track_list->size);
                for (size_t j = 0; j < track_list->size; ++j) {
                    int c_cylinder, c_track;
                    total_track_to_cylinder_track(track_list->data[j], &c_cylinder, &c_track);
                    print_cylinder_track_message("Duplicated track T%d.%d\n", "T%d.%d", track_count++, c_cylinder, c_track);
                }
                if (raw2 && (entry->next || i + 1 < hash_table->bucket_count)) {
                    printf("\n");
                }
            }
            entry = entry->next;
        }
    }

    hash_free_with_iterator(hash_table, free_vector);
    return same_tracks;
}

size_t adf_find_duplicated_sectors(const ADF_File* adf, const bool skip_empty) {
    size_t same_sectors = 0;

    // Initialize hash table for sector CRCs
    HashTable* hash_table = hash_init();

    // Populate hash table with sector CRCs
    for (size_t sector = 0; sector < adf->num_sectors; ++sector) {
        size_t offset = sector * SECTOR_SIZE;

        if (skip_empty && is_sector_empty(&(adf->data[offset]))) {
            continue;
        }

        uint32_t  key = calculate_crc32(mem_buffer_borrow(adf->data + offset, SECTOR_SIZE));
        vector_t* group;
        while ((group = hash_find(hash_table, key)) != NULL &&
               memcmp(adf->data + offset, adf->data + (size_t)group->data[0] * SECTOR_SIZE, SECTOR_SIZE) != 0) {
            ++key;
        }
        if (!group) {
            group = vector_create();
            hash_add(hash_table, key, group);
        }
        vector_push(group, sector);
    }

    // Iterate over hash table to count repeated CRCs and log duplicate sectors
    for (size_t i = 0; i < hash_table->bucket_count; ++i) {
        HashTableEntry* entry = hash_table->buckets[i];
        while (entry) {
            vector_t* sector_list = (vector_t*)entry->value;
            if (sector_list->size > 1) {
                size_t sector_count = 0;
                // Multiple sectors share this CRC
                same_sectors += (sector_list->size);
                if (show_messages) {
                    uint32_t idx = 1;
                    uint32_t first_sector = sector_list->data[0];
                    // skip sectors 0 & 1 if there are more in the list
                    while (idx < sector_list->size && first_sector < 2) {
                        first_sector = sector_list->data[idx++];
                    }
                    int sector_type = adf_categorize_sector_nondos(adf, first_sector);
                    printf("Duplicated sectors (%s): [", get_sector_category_name(sector_type));
                }
                for (size_t j = 0; j < sector_list->size; ++j) {
                    if (show_messages) {
                        if (j > 0) {
                            printf(",");
                        }
                    }
                    print_sector(sector_list->data[j], sector_count++, PRINT_MODE_SECTOR_VALUE);
                }
                if (show_messages) {
                    printf("]\n");
                } else if (raw2 && (entry->next || i + 1 < hash_table->bucket_count)) {
                    printf("\n");
                }
            }
            entry = entry->next;
        }
    }

    hash_free_with_iterator(hash_table, free_vector);
    return same_sectors;
}

int adf_fix_bad_sectors(const ADF_File* adf1, const ADF_File* adf2) {
    if (adf1->num_sectors != adf2->num_sectors) {
        log_message(LOG_ERROR, "Different number of sectors\n");
        return FN_FAIL;
    }

    size_t fixed_sectors = 0;

    // Compare each sector of both ADF files
    for (size_t sector = 0; sector < adf1->num_sectors; ++sector) {
        // Calculate the offset in the sector data
        size_t offset = sector * SECTOR_SIZE;
        if (get_bad_sector_type(adf2, sector) != SECTOR_UNRECOGNIZED) {
            if (!get_bad_sector_type(adf1, sector) != SECTOR_UNRECOGNIZED) {
                print_sector(sector, fixed_sectors, PRINT_MODE_SECTOR, "Bad sector -> FIXED\n");
                // Copy sector data from source to destination using memcpy
                memcpy(adf2->data + offset, adf1->data + offset, SECTOR_SIZE);
                fixed_sectors++;
            } else if (show_messages) {
                int cylinder, head;
                sector_to_cylinder_track(sector, &cylinder, &head);
                printf("Sector %4u / T%02d.%d: Bad sector -> not fixable\n", sector, cylinder, head);
            }
        }
    }

    return fixed_sectors;
}

size_t adf_compare_sectors(const ADF_File* adf1, const ADF_File* adf2, vector_t* sectors_to_compare, vector_t* sectors_to_compare_2,
                           uint32_t num_sectors, int show_details, int only_diff, int block_type) {
    size_t different_sectors = 0;

    for (uint32_t i = 0; i < num_sectors; ++i) {
        uint32_t sector = sectors_to_compare->data[i];
        uint32_t sector_2 = sectors_to_compare_2->data[i];

        if (sector < adf1->num_sectors && sector_2 < adf2->num_sectors) {
            // Calculate the offset in the sector data
            size_t offset = sector * SECTOR_SIZE;
            size_t offset_2 = sector_2 * SECTOR_SIZE;

            // Compare data from both ADF files sector by sector
            if (memcmp(adf1->data + offset, adf2->data + offset_2, SECTOR_SIZE) != 0) {
                if (!quiet && !show_details) {
                    if (raw) {
                        printf("%u\n", sector);
                    } else if (raw2) {
                        if (different_sectors > 0) {
                            printf(",");
                        }
                        printf("%u", sector);
                    } else {
                        printf("Sector %4u and %4u: not identical  [x]\n", sector, sector_2);
                    }
                }
                different_sectors++;  // Found a difference
            }
            if (show_details && show_messages) {
                print_block_diff_details(adf1, sector, adf2, sector_2, only_diff, block_type);
            }

        } else {
            if (!quiet) {
                log_message(LOG_ERROR, "Sector %u is out of range\n", sector);
            }
        }
    }
    return different_sectors;
}

int adf_fill_sectors(const ADF_File* adf, vector_t* sectors, const char* fill_data, size_t fill_data_length) {
    // Calculate the number of repetitions needed to fill the sector completely
    size_t repetitions = SECTOR_SIZE / fill_data_length;

    // Calculate the remaining space in the sector
    size_t remaining_space = SECTOR_SIZE % fill_data_length;

    for (uint32_t i = 0; i < sectors->size; ++i) {
        uint32_t sector = sectors->data[i];

        // Ensure sector is within bounds
        if (!adf_is_sector_num_valid(adf, sector, 0)) {
            return FN_FAIL;
        }

        // Calculate byte offset of the sector
        size_t offset = sector * SECTOR_SIZE;

        // Fill the sector with the string repeated until the sector is almost completely filled
        for (size_t i = 0; i < repetitions; ++i) {
            memcpy(adf->data + offset + (i * fill_data_length), fill_data, fill_data_length);
        }

        // Fill the remaining space in the sector with a portion of the string
        if (remaining_space > 0) {
            memcpy(adf->data + offset + (repetitions * fill_data_length), fill_data, remaining_space);
        }
    }
    return FN_OK;
}

ADF_File* adf_create(const char* filename, const bool create_hd) {
    // Allocate memory for the ADF_File struct
    ADF_File* adf = (ADF_File*)calloc(1, sizeof(ADF_File));
    if (!adf) {
        log_message(LOG_ERROR, "Failed to allocate memory for ADF file\n");
        return NULL;
    }

    adf->filename = strdup(filename);

    // Initialize the number of sectors
    adf->num_sectors = create_hd ? NUM_SECTORS_HD : NUM_SECTORS;

    // Allocate memory for the ADF data and its clean snapshot.
    adf->data = (uint8_t*)calloc(adf->num_sectors, SECTOR_SIZE);
    adf->original_data = (uint8_t*)calloc(adf->num_sectors, SECTOR_SIZE);
    if (!adf->data || !adf->original_data) {
        log_message(LOG_ERROR, "Failed to allocate memory for ADF data\n");
        free(adf->data);
        free(adf->original_data);
        free(adf);  // Free previously allocated memory for ADF_File struct
        return NULL;
    }

    return adf;
}

ADF_File* adf_create_shell(const char* filename) {
    // Allocate memory for the ADF_File struct
    ADF_File* adf = (ADF_File*)calloc(1, sizeof(ADF_File));
    if (!adf) {
        log_message(LOG_ERROR, "Failed to allocate memory for ADF file\n");
        return NULL;
    }

    adf->filename = strdup(filename);

    return adf;
}

int adf_is_sector_offset_valid(uint32_t offset) {
    int result = offset < SECTOR_SIZE ? 1 : 0;
    if (!result && debug) {
        log_message(LOG_ERROR, "Sector offset incorrect (%d)\n", offset);
    }
    return result;
}

int adf_is_sector_num_valid(const ADF_File* adf, uint32_t sector, uint32_t min_sector) {
    return adf_is_sector_num_valid_gen(adf, sector, min_sector, 0);
}

int adf_is_sector_num_valid_quiet(const ADF_File* adf, uint32_t sector, uint32_t min_sector) {
    return adf_is_sector_num_valid_gen(adf, sector, min_sector, 1);
}

int adf_is_sector_num_valid_gen(const ADF_File* adf, uint32_t sector, uint32_t min_sector, int quiet) {
    int result = sector >= min_sector && sector < adf->num_sectors ? 1 : 0;
    if (!result && debug && !quiet) {
        log_message(LOG_ERROR, "Sector number incorrect (%d)\n", sector);
    }
    return result;
}

int adf_is_seq_num_valid(const ADF_File* adf, uint32_t seq_num) {
    int result = seq_num > 0 && seq_num < adf->num_sectors ? 1 : 0;
    if (!result && debug) {
        log_message(LOG_ERROR, "Sequence number incorrect (%d)\n", seq_num);
    }
    return result;
}

int adf_is_next_data_sector_valid(const ADF_File* adf, uint32_t next) {
    int result = (next == 0 || next >= 2) && next < adf->num_sectors ? 1 : 0;
    if (!result && debug) {
        log_message(LOG_ERROR, "Next data sector incorrect (%d)\n", next);
    }
    return result;
}

int adf_is_data_size_valid(const ADF_File* adf, uint32_t size) {
    int result = adf->is_ffs
                     ? (size > 0 && size <= SECTOR_SIZE ? 1 : 0)
                     : (size > 0 && size <= OFS_DATA_SIZE ? 1 : 0);
    if (!result && debug) {
        log_message(LOG_ERROR, "Block data size incorrect (%d)\n", size);
    }
    return result;
}

int adf_is_ofs_data_block_size_valid(const ADF_File* adf, uint32_t data_size) {
    int result = data_size > 0 && data_size <= OFS_DATA_SIZE ? 1 : 0;
    if (!result && debug) {
        log_message(LOG_ERROR, "OFS data size incorrect (%d)\n", data_size);
    }
    return result;
}

int adf_is_byte_size_valid(const ADF_File* adf, uint32_t byte_size) {
    int result = byte_size < CYLINDER_SIZE * CYLINDERS * (adf->is_hd ? 2 : 1) ? 1 : 0;
    if (!result && debug) {
        log_message(LOG_ERROR, "Byte size incorrect (%d)\n", byte_size);
    }
    return result;
}

uint32_t read_sector_long(const ADF_File* adf, uint32_t sector, uint32_t offset) {
    if (!adf_is_sector_num_valid(adf, sector, 0)) {
        return 0;
    }
    if (!adf_is_sector_offset_valid(offset)) {
        return 0;
    }
    return swap_uint32_ptr_endian(adf->data + (sector * SECTOR_SIZE) + offset);
}

int adf_get_rootblock_sector(const ADF_File* adf, int quiet) {
    // Check bootblock for ROOTBLOCK sector - usually 880
    // ROOTBLOCK offset in bootblock = 8h
    uint32_t rootblock_sector = read_sector_long(adf, 0, 8);

    if (debug && !quiet) {
        printf("Bootblock's pointer to rootblock is %u\n", rootblock_sector);
    }

    if (adf_is_sector_num_valid_quiet(adf, rootblock_sector, 2)) {
        int sector_type = adf_categorize_sector(adf, rootblock_sector);
        if (sector_type == SECTOR_IS_ROOTBLOCK) {
            return rootblock_sector;
        }
    }

    int root = adf->is_hd ? ROOT_BLOCK_SECTOR_HD : ROOT_BLOCK_SECTOR;

    if (rootblock_sector != root && adf_is_sector_num_valid(adf, root, 2)) {
        int sector_type = adf_categorize_sector(adf, root);
        if (sector_type == SECTOR_IS_ROOTBLOCK) {
            return root;
        }
    }

    return FN_FAIL;
}

int adf_get_bam_sector(const ADF_File* adf, const uint32_t rootblock_sector, int quiet) {
    uint32_t bam_sector = read_sector_long(adf, rootblock_sector, SECTOR_SIZE - 196);
    uint32_t bam_sector_2 = read_sector_long(adf, rootblock_sector, SECTOR_SIZE - 192);

    // assign function pointer based on quiet flag
    int (*is_sector_num_valid_func)(const ADF_File*, uint32_t, uint32_t) = quiet ? adf_is_sector_num_valid_quiet : adf_is_sector_num_valid;

    if (is_sector_num_valid_func(adf, bam_sector, 2)) {
        if (debug && !quiet) {
            printf("BAM found at sector %u\n", bam_sector);
        }
        return bam_sector;
    } else if (is_sector_num_valid_func(adf, bam_sector_2, 2)) {
        if (debug && !quiet) {
            printf("BAM found at sector %u\n", bam_sector_2);
        }
        return bam_sector_2;
    } else if (debug && !quiet) {
        log_message(LOG_ERROR, "BAM sector pointer in rootblock invalid - probably NoDOS disk\n");
    }

    return FN_FAIL;
}

int adf_find_bam_sector(const ADF_File* adf, int quiet) {
    if (adf->rootblock_sector != -1) {
        return adf_get_bam_sector(adf, adf->rootblock_sector, quiet);
    } else if (show_verbose_messages) {
        log_message(LOG_ERROR, "Rootblock pointer invalid, NoDOS disk ?\n");
    }
    return FN_FAIL;
}

void adf_show_bam(const ADF_File* adf) {
    if (!adf->bitmap_sector) {
        return;
    }

    print_block_bam(adf, adf->bitmap_sector);
}

bool adf_is_bootblock_checksum_correct(uint8_t* bootblock) {
    uint32_t calculated_checksum = adf_bootblock_sum(bootblock);
    uint32_t calculated_checksum_be = swap_uint32_endian(calculated_checksum);
    uint32_t bootblock_checksum = *(uint32_t*)(bootblock + CHECKSUM_POSITION_IN_BOOTBLOCK);
    return bootblock_checksum == calculated_checksum_be;
}

bool adf_is_bam_checksum_correct(const ADF_File* adf) {
    if (!adf->bitmap_block) {
        return false;
    }
    uint32_t stored_checksum = swap_uint32_ptr_endian((uint8_t*)&adf->bitmap_block[CHECKSUM_POSITION_IN_BAM_BLOCK]);
    uint32_t calculated_checksum = adf_bitmap_sum((uint8_t*)adf->bitmap_block);
    return stored_checksum == calculated_checksum;
}

void adf_fix_bitmap_checksum(uint32_t* bitmap_block) {
    uint32_t calculated_checksum = adf_bitmap_sum((uint8_t*)(bitmap_block));
    uint32_t checksum_be = swap_uint32_endian(calculated_checksum);
    *bitmap_block = checksum_be;
}

void adf_fix_bootblock_checksum(uint8_t* bootblock) {
    uint32_t  calculated_checksum = adf_bootblock_sum(bootblock);
    uint32_t  checksum_be = swap_uint32_endian(calculated_checksum);
    uint32_t* bootblock_checksum = (uint32_t*)(bootblock + CHECKSUM_POSITION_IN_BOOTBLOCK);
    *bootblock_checksum = checksum_be;
}

void adf_fix_block_checksum(uint8_t* block, uint8_t checksum_position) {
    uint8_t* stored_checksum_ptr = &block[checksum_position];
    uint32_t stored_checksum = swap_uint32_ptr_endian(&block[checksum_position]);
    uint32_t calculated_checksum = adf_normal_sum(block, checksum_position, SECTOR_SIZE);

    uint32_t  calculated_checksum_be = swap_uint32_endian(calculated_checksum);
    uint32_t* checksum_long = (uint32_t*)(block + checksum_position);
    if (debug) {
        printf("Stored data sector checksum: %08lx\n", stored_checksum);
        printf("Calulated data sector checksum: %08lx\n", calculated_checksum);
        printf("Calulated data sector checksum be: %08lx\n", calculated_checksum_be);
    }
    if (stored_checksum != calculated_checksum) {
        if (show_verbose_messages) {
            printf("Fixing data sector checksum.\n");
        }
        *checksum_long = calculated_checksum_be;
    }
}

bool adf_is_block_checksum_valid(uint8_t* block, uint8_t checksum_position) {
    uint32_t stored_checksum = swap_uint32_ptr_endian(&block[checksum_position]);
    uint32_t calculated_checksum = adf_normal_sum(block, checksum_position, SECTOR_SIZE);

    return stored_checksum == calculated_checksum;
}

bool adf_is_block_free_in_bitmap(uint32_t* bitmap_block, uint32_t block_num) {
    uint32_t* bitmap = (uint32_t*)(bitmap_block + 1);
    // Determine the status of the block
    int long_num = (block_num - 2) / 32;
    int bit_num = ((block_num - 2) % 32);
    return is_bit_set(bitmap[long_num], bit_num);
}

void adf_set_bam_dt(const ADF_File* adf, vector_t* sectors, const bool set) {
    if (!adf->bitmap_sector) {
        return;
    }

    vector_t bootblock_sectors;
    vector_init(&bootblock_sectors);
    if (!set) {
        adf_get_bootblock_sectors(adf, &bootblock_sectors);
    }

    uint32_t* bitmap = (uint32_t*)(adf->bitmap_block + 1);

    for (uint32_t i = 0; i < sectors->size; ++i) {
        uint32_t sector = sectors->data[i];

        if (!set && vector_find(&bootblock_sectors, sector) != -1) {
            continue;
        }

        // Ensure sector is within bounds
        if (!adf_is_sector_num_valid(adf, sector, 2)) {
            vector_cleanup(&bootblock_sectors);
            return;
        }

        int long_num = (sector - 2) / 32;
        int bit_num = ((sector - 2) % 32);

        // If the bit is set, the block is free, a cleared bit means an allocated block.
        // . (1) - free
        // x (0) - allocated
        set_long_bit(&bitmap[long_num], bit_num, !set);
    }
    adf_fix_bitmap_checksum(adf->bitmap_block);
    vector_cleanup(&bootblock_sectors);
}

void adf_set_bam_buffer_dt(uint32_t* bam_buffer, vector_t* sectors, const bool set) {
    if (!bam_buffer) {
        return;
    }

    uint32_t* bitmap = bam_buffer + 1;

    for (uint32_t i = 0; i < sectors->size; ++i) {
        uint32_t sector = sectors->data[i];

        int long_num = (sector - 2) / 32;
        int bit_num = ((sector - 2) % 32);

        // If the bit is set, the block is free, a cleared bit means an allocated block.
        // . (1) - free
        // x (0) - allocated
        set_long_bit(&bitmap[long_num], bit_num, !set);
    }
    adf_fix_bitmap_checksum(bam_buffer);
}

void adf_set_bam_block(const ADF_File* adf, uint32_t sector, const bool set) {
    vector_t sectors;
    vector_init(&sectors);
    vector_push_distinct(&sectors, sector);
    adf_set_bam_dt(adf, &sectors, set);
    vector_cleanup(&sectors);
}

size_t adf_print_bam_sectors(const ADF_File* adf, vector_t* sectors) {
    if (!adf->bitmap_sector) {
        return 0;
    }

    size_t    free_sectors = 0;
    size_t    used_sectors = 0;
    size_t    counter = 0;
    uint32_t* bitmap = (uint32_t*)(adf->bitmap_block + 1);

    for (uint32_t i = 0; i < sectors->size; ++i) {
        uint32_t sector = sectors->data[i];
        // Ensure sector is within bounds
        if (!adf_is_sector_num_valid(adf, sector, 2)) {
            return 0;
        }

        int long_num = (sector - 2) / 32;
        int bit_num = ((sector - 2) % 32);

        // If the bit is set, the block is free, a cleared bit means an allocated block.
        // . (1) - free
        // x (0) - allocated
        uint32_t value = bitmap[long_num];
        bool     is_free = is_bit_set(value, bit_num);

        if (is_free) {
            free_sectors++;
        } else {
            used_sectors++;
        }

        print_sector(sector, counter, PRINT_MODE_SECTOR, "%s%s%s\n", is_free ? C_GOOD : C_FIL, is_free ? "FREE" : "USED", C_RST);
        counter++;
    }
    return used_sectors;
}

int adf_rebuild_bam(const ADF_File* adf) {
    if (!adf->bitmap_sector || !adf->rootblock_sector) {
        return FN_FAIL;
    }

    BitmapAllocationBlock* b = Block_new_sector_verify(sizeof(BitmapAllocationBlock), adf, adf->bitmap_sector, SECTOR_IS_BAM);
    if (!b) {
        if (show_messages) {
            log_message(LOG_ERROR, "Unable to read/verify BAM block at sector %d\n", adf->bitmap_sector);
        }
        return FN_FAIL;
    }

    ADF_File* adf_copy = adf_create_from_buffer(mem_buffer_borrow(adf->data, adf->filesize), adf->filename);

    // Clear all bits (mark all sectors as free)
    memset((uint8_t*)b, 0xFF, SECTOR_SIZE);

    // Mark reserved sectors as used
    vector_t sectors;
    vector_init(&sectors);
    vector_push_distinct(&sectors, adf->rootblock_sector);
    vector_push_distinct(&sectors, adf->bitmap_sector);
    adf_get_bootblock_sectors(adf, &sectors);

    // Get directory for list of all used sectors
    DirectoryEntries entries;
    DirectoryEntries_init(&entries);
    DirFlags dir_flags = {
      .show_sectors = 1};

    adf_get_dir_light(adf, NULL, &entries, &dir_flags);

    size_t total_used_sectors = 2;  // Start with 2 for rootblock and bam
    // Mark all used sectors from directory entries
    for (size_t i = 0; i < entries.size; ++i) {
        DirectoryEntry* entry = &entries.array[i];
        if (entry->header_key != 0 && adf_is_sector_num_valid(adf, entry->header_key, 2)) {
            vector_push_distinct(&sectors, entry->header_key);
            total_used_sectors++;
        }
        if (entry->link_type != DIRECTORY_ENTRY_LINK_NONE &&
            entry->link_target_sector != 0 &&
            adf_is_sector_num_valid(adf, entry->link_target_sector, 2)) {
            vector_push_distinct(&sectors, entry->link_target_sector);
        }
        for (size_t j = 0; j < entry->data_blocks.size; ++j) {
            uint32_t data_block = entry->data_blocks.data[j];
            if (data_block != 0 && adf_is_sector_num_valid(adf, data_block, 2)) {
                vector_push_distinct(&sectors, data_block);
                total_used_sectors++;
            }
        }
        for (size_t j = 0; j < entry->extension_blocks.size; ++j) {
            uint32_t ext_block = entry->extension_blocks.data[j];
            if (ext_block != 0 && adf_is_sector_num_valid(adf, ext_block, 2)) {
                vector_push_distinct(&sectors, ext_block);
                total_used_sectors++;
            }
        }
    }

    for (uint32_t sector = adf->num_sectors;
         sector < 2 + (SECTOR_SIZE / sizeof(uint32_t) - 1) * 32;
         ++sector) {
        vector_push_distinct(&sectors, sector);
    }
    adf_set_bam_buffer_dt((uint32_t*)b, &sectors, true);

    Block_write(b, SECTOR_SIZE, &adf->data[adf->bitmap_sector * SECTOR_SIZE]);
    vector_cleanup(&sectors);

    RootBlock* rb = Block_new_sector_verify(sizeof(RootBlock), adf, adf->rootblock_sector, SECTOR_IS_ROOTBLOCK);
    if (!rb) {
        goto cleanup;
    }
    rb->bm_flag = 0xFFFFFFFF;  // Set to 0xFFFFFFFF to indicate BAM is valid
    Block_write(rb, SECTOR_SIZE, &adf->data[adf->rootblock_sector * SECTOR_SIZE]);
    adf_fix_block_checksum(&adf->data[adf->rootblock_sector * SECTOR_SIZE], CHECKSUM_POSITION_IN_COMMON_BLOCK);

    if (show_messages) {
        printf("%*sBefore rebuild%sAfter rebuild\n", 47, " ", DIR_SEPARATOR);
        print_block_bam_diff(adf_copy, adf, adf_copy->bitmap_sector, adf->bitmap_sector);
        print_bam_rebuild_changes(adf_copy, adf);
    }

cleanup:
    DirectoryEntries_free(&entries);
    if (b) {
        free(b);
    }
    if (rb) {
        free(rb);
    }
    adf_free(adf_copy);

    return FN_OK;
}

// ADF format reference: docs/adf_info.txt (Laurent Clévy), section 4.2.3.

/*
 * NormalSum
 *
 * buf = where the block is stored
 * offset = checksum place (in bytes)
 * bufLen = buffer length (in bytes)
 */
uint32_t adf_normal_sum(const uint8_t* const buf, const int offset, const int buf_len) {
    uint32_t new_sum = 0;
    size_t   i;

    for (i = 0; i < (buf_len / 4); i++) {
        if (i != (offset / 4)) {  // skip old checksum
            new_sum += swap_uint32_ptr_endian(buf + i * 4);
        }
    }
    new_sum = (uint32_t)(-(int32_t)new_sum); /* WARNING */

    return new_sum;
}

/*
 * adfBitmapSum
 *
 */
uint32_t adf_bitmap_sum(const uint8_t* const buf) {
    uint32_t new_sum = 0;
    int      i;

    for (i = 1; i < 128; i++) {
        new_sum -= swap_uint32_ptr_endian(buf + i * 4);
    }
    return new_sum;
}

/*
 * adfBootSum
 *
 */
uint32_t adf_bootblock_sum(const uint8_t* const buf) {
    uint32_t d = 0, new_sum = 0, i;

    for (i = 0; i < 256; i++) {
        if (i != 1) {
            d = swap_uint32_ptr_endian(buf + i * 4);
            if ((0xffffffff - new_sum) < d)
                new_sum++;
            new_sum += d;
        }
    }
    new_sum = ~new_sum;

    return new_sum;
}

uint8_t adf_intl_toupper(const uint8_t c) {
    return (c >= 'a' && c <= 'z') || (c >= 224 && c <= 254 && c != 247) ? c - ('a' - 'A') : c;
}

uint8_t adf_toupper(const uint8_t c) {
    return (c >= 'a' && c <= 'z') ? c - ('a' - 'A') : c;
}

uint8_t adf_hash_name(char* name, int use_intl) {
    uint32_t hash, l; /* sizeof(int)>=2 */
    int      i;

    l = hash = strlen(name);
    for (i = 0; i < l; i++) {
        hash = hash * 13;
        if (use_intl) {
            hash = hash + adf_intl_toupper(name[i]); /* not case sensitive */
        } else {
            hash = hash + adf_toupper(name[i]); /* not case sensitive */
        }
        hash = hash & 0x7ff;
    }
    hash = hash % HASH_TABLE_SIZE; /* 0 < hash < 71
                                    * in the case of 512 byte blocks */
    return (hash);
}

bool adf_is_header_key_deleted(const ADF_File* adf, vector_t* all_headers, uint32_t header_key) {
    return vector_find(all_headers, header_key) == -1;
}

void process_hash_table_dt(const ADF_File* adf, uint32_t* ht, vector_t* all_headers, uint32_t ht_sector) {
    for (size_t i = 0; i < HASH_TABLE_SIZE; ++i) {
        uint32_t hash = swap_uint32_endian(ht[i]);
        if (hash != 0 && adf_is_sector_num_valid(adf, hash, 2)) {
            if (all_headers->size < adf->num_sectors) {
                vector_push_distinct(all_headers, hash);
            } else {
                log_message(LOG_WARNING, "No more room for header pointers, possible loop detected!\n");
            }
            if (hash != ht_sector) {
                collect_non_zero_hashes_dt(adf, hash, all_headers);
            }
        }
    }
}

void process_hash_chain_dt(const ADF_File* adf, uint32_t next_hash, vector_t* all_headers) {
    if (!adf_is_sector_num_valid_quiet(adf, next_hash, 2)) {
        return;
    }
    if (vector_find(all_headers, next_hash) == -1) {
        vector_push_distinct(all_headers, next_hash);
        collect_non_zero_hashes_dt(adf, next_hash, all_headers);
    } else if (debug) {
        log_message(LOG_ERROR, "Loop in hash chain detected, next_hash = %d\n", next_hash);
    }
}

void collect_non_zero_hashes_dt(const ADF_File* adf, uint32_t sector, vector_t* header_keys) {
    if (!adf_is_sector_num_valid_quiet(adf, sector, 2)) {
        return;
    }

    int sector_type = adf_categorize_sector(adf, sector);
    if (sector_type == SECTOR_IS_ROOTBLOCK) {
        RootBlock* root_block = Block_new_sector(sizeof(RootBlock), adf, sector);
        process_hash_table_dt(adf, root_block->ht, header_keys, sector);
        free(root_block);
    } else if (sector_type == SECTOR_IS_DIR_HEADER) {
        DirectoryHeaderBlockN* dir_header = DirectoryHeaderBlock_new(adf, sector);
        process_hash_table_dt(adf, dir_header->ht, header_keys, sector);
        uint32_t next_hash_chain = swap_uint32_endian(dir_header->hash_chain);
        if (next_hash_chain != sector && next_hash_chain != 0) {
            process_hash_chain_dt(adf, next_hash_chain, header_keys);
        }
        free(dir_header);
    } else if (sector_type == SECTOR_IS_FILE_HEADER) {
        FileHeaderBlockN* file_header = FileHeaderBlock_new(adf, sector);
        uint32_t          next_hash_chain = swap_uint32_endian(file_header->hash_chain);
        free(file_header);
        if (next_hash_chain != sector && next_hash_chain != 0) {
            process_hash_chain_dt(adf, next_hash_chain, header_keys);
        }
    } else if (sector_type == SECTOR_IS_DIR_HARDLINK || sector_type == SECTOR_IS_FILE_HARDLINK ||
               sector_type == SECTOR_IS_SOFTLINK) {
        uint32_t next_hash_chain;

        if (sector_type == SECTOR_IS_SOFTLINK) {
            SoftLink* link = Block_new_sector(sizeof(*link), adf, sector);
            next_hash_chain = swap_uint32_endian(link->hash_chain);
            free(link);
        } else {
            HardLink* link = Block_new_sector(sizeof(*link), adf, sector);
            next_hash_chain = swap_uint32_endian(link->hash_chain);
            free(link);
        }
        if (next_hash_chain != sector && next_hash_chain != 0) {
            process_hash_chain_dt(adf, next_hash_chain, header_keys);
        }
    }
}

void adf_collect_header_keys_dt(const ADF_File* adf, vector_t* headers_list) {
    if (!adf || !headers_list || adf->rootblock_sector < 0 ||
        !adf_is_sector_num_valid_quiet(adf, (uint32_t)adf->rootblock_sector, 2)) {
        return;
    }

    // Collect non-zero hashes starting from the root block
    collect_non_zero_hashes_dt(adf, (uint32_t)adf->rootblock_sector, headers_list);
}

void extract_data_blocks_hashes(const ADF_File* adf, uint32_t sector, uint32_t* ht, vector_t* data_blocks, uint32_t high_seq) {
    if (high_seq > HASH_TABLE_SIZE) {
        if (debug) {
            log_message(LOG_WARNING, "Sector %d: high_seq (%d) exceeds HASH_TABLE_SIZE (%d), using HASH_TABLE_SIZE instead.\n", sector, high_seq, HASH_TABLE_SIZE);
        }
        high_seq = HASH_TABLE_SIZE;
    }
    for (size_t i = HASH_TABLE_SIZE; i > HASH_TABLE_SIZE - high_seq; --i) {
        uint32_t hash = swap_uint32_endian(ht[i - 1]);
        if (hash != 0 && adf_is_sector_num_valid(adf, hash, 2)) {
            vector_push_distinct(data_blocks, hash);
        }
    }
}

void adf_collect_data_blocks_keys(
    const ADF_File* adf,
    uint32_t        sector,
    vector_t*       data_blocks,
    vector_t*       file_ext_blocks) {
    if (!adf || !adf_is_sector_num_valid_quiet(adf, sector, 2)) {
        return;
    }

    if (debug) {
        printf("Extracting data block keys for sector %d\n", sector);
    }

    int sector_type = adf_categorize_sector(adf, sector);

    if (sector_type == SECTOR_IS_FILE_HEADER) {
        FileHeaderBlockN* file_header = FileHeaderBlock_new(adf, sector);
        extract_data_blocks_hashes(adf, sector, file_header->data_blocks, data_blocks, swap_uint32_endian(file_header->high_seq));

        uint32_t extension = swap_uint32_endian(file_header->extension);
        if (extension > 0) {
            adf_collect_data_blocks_keys(adf, extension, data_blocks, file_ext_blocks);
        }

        free(file_header);
    } else if (sector_type == SECTOR_IS_FILE_EXTENSION_BLOCK) {
        FileExtensionBlock* file_ext = Block_new_sector(sizeof(FileExtensionBlock), adf, sector);

        vector_push_distinct(file_ext_blocks, sector);
        extract_data_blocks_hashes(adf, sector, file_ext->data_blocks, data_blocks, swap_uint32_endian(file_ext->high_seq));

        // go to the next extension block if exists
        uint32_t extension = swap_uint32_endian(file_ext->extension);
        if (extension > 0) {
            adf_collect_data_blocks_keys(adf, extension, data_blocks, file_ext_blocks);
        }

        free(file_ext);
    }
}

// Logical block address, or LBA
// LBA = (C * SPT * HPC) + (H * SPT) + (S - 1)

// C: Cylinder
// H: Head
// S: Sector
// HPC: Heads per cylinder - 2
// SPT: Sectors per track - 11

// C = (LBA / SPT) / HPC
// H = (LBA / SPT) % HPC
// S = (LBA % SPT) + 1

void sector_to_cylinder_track(int sector, int* cylinder, int* track) {
    *cylinder = sector / 22;      // 22 sectors per cylinder, 0..79
    *track = (sector % 22) / 11;  // 0 or 1 for head
}

void total_track_to_cylinder_track(int total_track, int* cylinder, int* track) {
    *cylinder = total_track / TRACKS_PER_CYLINDER;  // 22 sectors per cylinder, 0..79
    *track = (total_track % TRACKS_PER_CYLINDER);   // 0 or 1 for head
}

void logical_sector_to_chs(int sector, int* cylinder, int* head, int* chs_sector) {
    *cylinder = (sector / SECTORS_PER_TRACK) / HEADS_PER_CYLINDER;  // 22 sectors per cylinder, 0..79
    *head = (sector / SECTORS_PER_TRACK) % HEADS_PER_CYLINDER;      // 0 or 1 for head
    *chs_sector = (sector % SECTORS_PER_TRACK);                     // 0..10
}

void offset_to_logical_sector(int offset, int* sector, int* offset_in_sector) {
    *sector = offset / SECTOR_SIZE;
    *offset_in_sector = offset % SECTOR_SIZE;
}

void adf_display_offset(vector_t* sector_numbers, const char* format, uint32_t offset_in_sector) {
    size_t counter = 0;
    for (size_t i = 0; i < sector_numbers->size; ++i) {
        uint32_t sector_number = sector_numbers->data[i];

        // Calculate the offset in bytes
        uint64_t offset = (uint64_t)sector_number * SECTOR_SIZE;
        offset += offset_in_sector;

        // Convert sector number to cylinder and track format
        int cylinder, head, chs_sector;
        logical_sector_to_chs(sector_number, &cylinder, &head, &chs_sector);

        // Display sector information
        if (show_messages) {
            if (strcmp(format, "all") == 0) {
                log_message(LOG_INFO, "Sector: %4u => T%d.%d sector %d, offset: %6llu, hex %llx",
                            sector_number, cylinder, head, chs_sector, offset, offset);
            } else if (strcmp(format, "ch") == 0) {
                log_message(LOG_INFO, "Sector: %4u => T%d.%d\n", sector_number, cylinder, head);
            } else if (strcmp(format, "chs") == 0) {
                log_message(LOG_INFO, "Sector: %4u => T%d.%d sector %d\n", sector_number, cylinder, head, chs_sector);
            } else if (strcmp(format, "dec") == 0) {
                log_message(LOG_INFO, "Sector: %4u => %6llu\n", sector_number, offset);
            } else if (strcmp(format, "hex") == 0) {
                log_message(LOG_INFO, "Sector: %4u => %llx\n", sector_number, offset);
            } else if (strcmp(format, "sector") == 0) {
                log_message(LOG_INFO, "Sector: %4u => %4u\n", sector_number, sector_number);
            }
        } else if (raw || raw2) {
            if (raw2 && counter > 0) {
                printf(",");
            }
            if (strcmp(format, "all") == 0) {
                printf("T%d.%d;%6llu;%llx", cylinder, head, offset, offset);
            } else if (strcmp(format, "ch") == 0) {
                printf("T%d.%d", cylinder, head);
            } else if (strcmp(format, "chs") == 0) {
                printf("T%d.%d.%d\n", cylinder, head, chs_sector);
            } else if (strcmp(format, "dec") == 0) {
                printf("%llu", offset);
            } else if (strcmp(format, "hex") == 0) {
                printf("%llx", offset);
            } else if (strcmp(format, "sector") == 0) {
                printf("%u", sector_number);
            }
            if (raw) {
                printf("\n");
            }
        }
        counter++;
    }
}

int is_sector_filled_with(uint8_t* sector_data, uint8_t* fill, const uint8_t size, const uint8_t every) {
    for (size_t i = 0; i < (SECTOR_SIZE - every); i = i + every) {
        if (memcmp(&sector_data[i], fill, size) != 0) {
            return 0;
        }
    }
    return 1;
}

int is_sector_empty(uint8_t* sector_data) {
    char repeating_result[SECTOR_SIZE + 1];
    return is_sector_zero(sector_data) || is_sector_dos_formatted_general(sector_data) || is_sector_xcopy_formatted(sector_data) || adf_is_bad_sector(sector_data) || adf_is_dms_err_sector(sector_data);
    //|| find_repeating_string_pattern_in_sector(sector_data, repeating_result) == 0;
}

int is_sector_zero(uint8_t* sector_data) {
    return memcmp(sector_data, sector_zeroes, SECTOR_SIZE) == 0;
}

int is_sector_dos_formatted_general(uint8_t* sector_data) {
    for (size_t i = 0; i < SECTOR_SIZE; i += 4) {
        if (sector_data[i] != 'D') {
            return 0;
        }
        // Check if current '?' is either same, increasing, or a formatted odd-to-even rollover
        //         v
        // 0 1 2 3 4 5 6 7
        if (i >= 4 && (sector_data[i + 1] < sector_data[i - 3] ||
                       sector_data[i + 2] < sector_data[i - 2] ||
                       (sector_data[i + 3] < sector_data[i - 1] &&
                        (!(sector_data[i - 1] & 1) ||
                         sector_data[i + 3] + 1 != sector_data[i - 1])))) {
            return false;
        }
    }
    return 1;
}

int is_sector_xcopy_formatted(uint8_t* sector_data) {
    return is_sector_filled_with(sector_data, sector_xcopy, 8, 8);
}

// 0x00 0x00 0x00 0x08
int is_sector_type_data(uint8_t* sector_data) {
    return (sector_data[3] == T_DATA && sector_data[2] == 0 && sector_data[1] == 0 && sector_data[0] == 0);
}

// 0x00 0x00 0x00 0x02
int is_sector_type_header(uint8_t* sector_data) {
    return (sector_data[3] == T_HEADER && sector_data[2] == 0 && sector_data[1] == 0 && sector_data[0] == 0);
}

// 0x00 0x00 0x00 0x10
int is_sector_type_list(uint8_t* sector_data) {
    return (sector_data[3] == T_LIST && sector_data[2] == 0 && sector_data[1] == 0 && sector_data[0] == 0);
}

// 0x00 0x00 0x00 0x21
int is_sector_type_dir_cache(uint8_t* sector_data) {
    return (sector_data[3] == T_DIRC && sector_data[2] == 0 && sector_data[1] == 0 && sector_data[0] == 0);
}

// 0x00 0x00 0x00 0x40
int is_sector_type_comment(uint8_t* sector_data) {
    return (sector_data[3] == T_COMMENT && sector_data[2] == 0 && sector_data[1] == 0 && sector_data[0] == 0);
}

// T_HEADER && 0x00 0x00 0x00 0x01
int is_sector_secondary_type_rootblock(uint8_t* sector_data) {
    return (sector_data[511] == ST_ROOT && sector_data[510] == 0x00 && sector_data[509] == 0x00 && sector_data[508] == 0x00);
}

// T_HEADER && 0x00 0x00 0x00 0x02
int is_sector_secondary_type_dir_header(uint8_t* sector_data) {
    return (sector_data[511] == ST_DIR && sector_data[510] == 0x00 && sector_data[509] == 0x00 && sector_data[508] == 0x00);
}

// T_HEADER && 0x00 0x00 0x00 0x04
int is_sector_secondary_type_dir_hardlink(uint8_t* sector_data) {
    return (sector_data[511] == ST_LDIR && sector_data[510] == 0x00 && sector_data[509] == 0x00 && sector_data[508] == 0x00);
}

// T_HEADER && 0xFF 0xFF 0xFF 0xFC
int is_sector_secondary_type_file_hardlink(uint8_t* sector_data) {
    return ((int8_t)sector_data[511] == ST_LFILE && sector_data[510] == 0xFF && sector_data[509] == 0xFF && sector_data[508] == 0xFF);
}

// T_HEADER && 0x00 0x00 0x00 0x03
int is_sector_secondary_type_softlink(uint8_t* sector_data) {
    return (sector_data[511] == ST_LSOFT && sector_data[510] == 0x00 && sector_data[509] == 0x00 && sector_data[508] == 0x00);
}

// T_HEADER && 0xFF 0xFF 0xFF 0xFD
int is_sector_secondary_type_file_header(uint8_t* sector_data) {
    return ((int8_t)sector_data[511] == ST_FILE && sector_data[510] == 0xFF && sector_data[509] == 0xFF && sector_data[508] == 0xFF);
}

// T_LIST && 0xFF 0xFF 0xFF 0xFD
int is_sector_secondary_type_file_extension(uint8_t* sector_data) {
    return ((int8_t)sector_data[511] == ST_FILE && sector_data[510] == 0xFF && sector_data[509] == 0xFF && sector_data[508] == 0xFF);
}

int is_track_empty(uint8_t* track_data) {
    for (uint32_t sector = 0; sector < SECTORS_PER_TRACK; sector++) {
        if (!is_sector_empty(&(track_data[sector * SECTOR_SIZE]))) {
            return 0;
        }
    }
    return 1;
}

void adf_install_bootblock(const ADF_File* adf, const uint8_t* bootblock_data, size_t bootblock_size) {
    // Copy boot block data to the first two sectors of the ADF file
    memcpy(adf->data, bootblock_data, bootblock_size);
}

int is_adf_dirty(const ADF_File* adf) {
    // Compare the contents of the original file with ADF_File data
    if (memcmp(adf->original_data, adf->data, adf->filesize) == 0) {
        if (show_verbose_messages) {
            printf("ADF content was not changed.\n");
        }
        return 0;
    }

    if (show_verbose_messages) {
        printf("ADF content was changed.\n");
    }
    return 1;
}

void create_backup_copy(const ADF_File* adf) {
    if (!is_adf_dirty(adf)) {
        return;
    }

    // Determine the length of the original filename
    size_t filename_len = strlen(adf->filename);

    // Allocate memory for the new filename
    char* new_filename = (char*)calloc(1, filename_len + 20);  // Assuming max 9-digit number appended
    if (!new_filename) {
        log_message(LOG_ERROR, "Memory allocation failed\n");
        return;
    }

    // Copy the original filename to the new filename
    strncpy(new_filename, adf->filename, filename_len);

    // Find the position to insert the increasing number
    char* insert_position = strrchr(new_filename, '.');
    if (!insert_position) {
        insert_position = new_filename + filename_len;  // Append at the end if no extension found
    }

    // Create a backup copy with an increasing number
    int copy_num = 1;
    do {
        // Append the increasing number to the filename
        snprintf(insert_position, 20, "__%d.adf", copy_num);

        // Check if the new filename already exists
        FILE* file = fopen(new_filename, "rb");
        if (!file) {
            // File doesn't exist, it's safe to use this filename
            break;
        }
        fclose(file);

        // Increment the copy number and try again
        copy_num++;
    } while (1);

    // Open the backup file for writing
    FILE* backup_file = fopen(new_filename, "wb");
    if (!backup_file) {
        log_message(LOG_ERROR, "Failed to create backup file\n");
        free(new_filename);
        return;
    }

    // Write the original data to the backup file
    fwrite(adf->original_data, 1, adf->filesize, backup_file);

    // Close the backup file
    fclose(backup_file);

    if (show_verbose_messages) {
        printf("Backup copy created: %s\n", new_filename);
    }

    // Free allocated memory
    free(new_filename);
}

int adf_categorize_sector_base(const ADF_File* adf, uint32_t sector_num, DirectoryEntries* entries, int recognize_nondos) {
    int  sector_type = SECTOR_UNRECOGNIZED;
    char repeating_string[SECTOR_SIZE + 1];
    if (!adf_is_sector_num_valid(adf, sector_num, 0)) {
        return sector_type;
    }
    uint8_t* sector_data = adf->data + sector_num * SECTOR_SIZE;

    if (sector_num == 0 || sector_num == 1) {
        if (recognize_nondos && adf_is_bad_sector(sector_data)) {
            return SECTOR_IS_GW_BAD_SECTOR;
        }
        return SECTOR_IS_BOOTBLOCK;
    } else if (adf->bitmap_sector && sector_num == adf->bitmap_sector) {
        sector_type = SECTOR_IS_BAM;
    } else if (is_sector_type_data(sector_data) &&
               ((!adf->is_nodos && !adf->is_ffs) ||
                (adf->is_nodos && adf_is_valid_ofs_data_block(adf, sector_num)))) {
        sector_type = SECTOR_IS_OFS_DATA;
    } else if (is_sector_type_header(sector_data)) {
        if (is_sector_secondary_type_file_header(sector_data)) {
            sector_type = SECTOR_IS_FILE_HEADER;
        } else if (is_sector_secondary_type_dir_header(sector_data)) {
            sector_type = SECTOR_IS_DIR_HEADER;
        } else if (is_sector_secondary_type_rootblock(sector_data)) {
            sector_type = SECTOR_IS_ROOTBLOCK;
        } else if (is_sector_secondary_type_dir_hardlink(sector_data)) {
            sector_type = SECTOR_IS_DIR_HARDLINK;
        } else if (is_sector_secondary_type_file_hardlink(sector_data)) {
            sector_type = SECTOR_IS_FILE_HARDLINK;
        } else if (is_sector_secondary_type_softlink(sector_data)) {
            sector_type = SECTOR_IS_SOFTLINK;
        }
    } else if (is_sector_type_dir_cache(sector_data)) {
        sector_type = SECTOR_IS_DIRECTORY_CACHE;
    } else if (is_sector_type_list(sector_data)) {
        sector_type = SECTOR_IS_FILE_EXTENSION_BLOCK;
    } else if (is_sector_type_comment(sector_data)) {
        sector_type = SECTOR_IS_COMMENT_BLOCK;
    } else if (recognize_nondos && is_sector_zero(sector_data)) {
        sector_type = SECTOR_IS_ZERO;
    } else if (recognize_nondos && is_sector_dos_formatted_general(sector_data)) {
        sector_type = SECTOR_IS_DOS_FORMATTED;
    } else if (recognize_nondos && is_sector_xcopy_formatted(sector_data)) {
        sector_type = SECTOR_IS_XCOPY_FORMATTED;
    } else if (recognize_nondos && adf_is_bad_sector(sector_data)) {
        sector_type = SECTOR_IS_GW_BAD_SECTOR;
    } else if (recognize_nondos && adf_is_dms_err_sector(sector_data)) {
        sector_type = SECTOR_IS_DMS_ERR;
    } else if (recognize_nondos && adf_is_wrong_mfm_decoded_sector(sector_data)) {
        sector_type = SECTOR_IS_WRONG_MFM_DECODED;
    } else if (recognize_nondos && find_repeating_string_pattern_in_sector(sector_data, repeating_string) != 0) {
        sector_type = SECTOR_IS_REPEATING_PATTERN;
    } else if (!adf->is_nodos && adf->is_ffs) {
        if (entries != NULL) {
            if (vector_find(&entries->data_blocks, sector_num) != -1) {
                sector_type = SECTOR_IS_FFS_DATA;
            }
        } else {
            sector_type = SECTOR_IS_FFS_DATA;
        }
    }
    return sector_type;
}

int adf_categorize_sector(const ADF_File* adf, uint32_t sector_num) {
    return adf_categorize_sector_base(adf, sector_num, NULL, 0);
}

int adf_categorize_sector_nondos(const ADF_File* adf, uint32_t sector_num) {
    return adf_categorize_sector_base(adf, sector_num, NULL, 1);
}

int adf_categorize_sector_nondos_entries(const ADF_File* adf, uint32_t sector_num, DirectoryEntries* entries) {
    return adf_categorize_sector_base(adf, sector_num, entries, 1);
}

bool adf_has_sector_checksum_by_type(int sector_type) {
    return sector_type == SECTOR_IS_BOOTBLOCK || sector_type == SECTOR_IS_BAM || sector_type == SECTOR_IS_OLD_BAM || sector_type == SECTOR_IS_OFS_DATA || sector_type == SECTOR_IS_FILE_HEADER || sector_type == SECTOR_IS_DIR_HEADER || sector_type == SECTOR_IS_FILE_EXTENSION_BLOCK || sector_type == SECTOR_IS_ROOTBLOCK || sector_type == SECTOR_IS_DIRECTORY_CACHE || sector_type == SECTOR_IS_DIR_HARDLINK || sector_type == SECTOR_IS_FILE_HARDLINK || sector_type == SECTOR_IS_SOFTLINK || sector_type == SECTOR_IS_COMMENT_BLOCK;
}

bool adf_is_sector_empty_by_type(int sector_type) {
    return sector_type == SECTOR_IS_DOS_FORMATTED || sector_type == SECTOR_IS_DOS_FORMATTED_ALT || sector_type == SECTOR_IS_DMS_ERR || sector_type == SECTOR_IS_WRONG_MFM_DECODED || sector_type == SECTOR_IS_GW_BAD_SECTOR || sector_type == SECTOR_IS_ZERO || sector_type == SECTOR_IS_XCOPY_FORMATTED || sector_type == SECTOR_IS_REPEATING_PATTERN;
}

const char* get_sector_category_name(int sector_type) {
    switch (sector_type) {
        case SECTOR_IS_OFS_DATA:
            return "OFS Data";
        case SECTOR_IS_FFS_DATA:
            return "FFS Data";
        case SECTOR_IS_FILE_HEADER:
            return "File Header";
        case SECTOR_IS_DIR_HEADER:
            return "Directory";
        case SECTOR_IS_FILE_EXTENSION_BLOCK:
            return "File Extension";
        case SECTOR_IS_COMMENT_BLOCK:
            return "Comment Block";
        case SECTOR_IS_ROOTBLOCK:
            return "Rootblock";
        case SECTOR_IS_DIRECTORY_CACHE:
            return "Directory Cache";
        case SECTOR_IS_DIR_HARDLINK:
            return "Directory Hard Link";
        case SECTOR_IS_FILE_HARDLINK:
            return "File Hard Link";
        case SECTOR_IS_SOFTLINK:
            return "Soft Link";
        case SECTOR_IS_ZERO:
            return "Zero Filled (0x00)";
        case SECTOR_IS_REPEATING_PATTERN:
            return "Repeating Pattern";
        case SECTOR_IS_XCOPY_FORMATTED:
            return "X-COPY Formatted";
        case SECTOR_IS_DOS_FORMATTED:
            return "DOS Formatted (DO..)";
        case SECTOR_IS_DOS_FORMATTED_ALT:
            return "DOS Formatted (Do..)";
        case SECTOR_IS_GW_BAD_SECTOR:
            return "Bad Sector Marker";
        case SECTOR_IS_DMS_ERR:
            return "DMS Error";
        case SECTOR_IS_WRONG_MFM_DECODED:
            return "Wrong MFM Decoded";
        case SECTOR_IS_BOOTBLOCK:
            return "Bootblock";
        case SECTOR_IS_BAM:
            return "Block Allocation Map";
        case SECTOR_IS_OLD_BAM:
            return "Old Block Allocation Map";
        case SECTOR_IS_CRC_ERROR:
            return "Block CRC Error";
        default:
            return "Unrecognized";
    }
}

const char* get_header_secondary_type_name(uint8_t type) {
    switch (type) {
        case (uint8_t)ST_FILE:
            return "File";
        case (uint8_t)ST_DIR:
            return "Directory";
        case (uint8_t)ST_LDIR:
            return "Directory Hard Link";
        case (uint8_t)ST_LFILE:
            return "File Hard Link";
        case (uint8_t)ST_LSOFT:
            return "Soft Link";
            break;
        default:
            return "Unrecognized";
    }
}

int get_bad_sector_type(const ADF_File* adf, uint32_t sector) {
    int      sector_type;
    uint32_t stored_checksum;
    uint32_t calculated_checksum;
    bool     is_stored_checksum_valid;

    if (adf->bitmap_sector != -1 && sector == adf->bitmap_sector) {
        sector_type = SECTOR_IS_BAM;
    } else {
        sector_type = adf_categorize_sector_nondos(adf, sector);
    }

    if (sector_type == SECTOR_IS_GW_BAD_SECTOR || sector_type == SECTOR_IS_DMS_ERR || sector_type == SECTOR_IS_WRONG_MFM_DECODED) {
        return sector_type;
    }
    bool has_checksum = sector_type == SECTOR_IS_BOOTBLOCK ? !adf->is_nodos : adf_has_sector_checksum_by_type(sector_type);

    if (!has_checksum) {
        return SECTOR_UNRECOGNIZED;
    } else {
        size_t offset = sector * SECTOR_SIZE;

        // calculate and compare checksum
        if (sector == 0) {
            stored_checksum = read_sector_long(adf, sector, CHECKSUM_POSITION_IN_BOOTBLOCK);
            if (is_sector_dos_formatted_general(adf->data) || stored_checksum == 0) {
                return SECTOR_UNRECOGNIZED;
            } else {
                calculated_checksum = adf_bootblock_sum(adf->data + offset);
                is_stored_checksum_valid = calculated_checksum == stored_checksum;
            }
        } else if (sector == 1) {
            return SECTOR_UNRECOGNIZED;
        } else if (sector > 1) {
            uint32_t checksum_offset = sector_type == SECTOR_IS_BAM ? CHECKSUM_POSITION_IN_BAM_BLOCK : CHECKSUM_POSITION_IN_COMMON_BLOCK;
            stored_checksum = read_sector_long(adf, sector, checksum_offset);
            calculated_checksum = adf_normal_sum(adf->data + offset, checksum_offset, SECTOR_SIZE);
            is_stored_checksum_valid = stored_checksum == calculated_checksum;
        }
        if (!is_stored_checksum_valid) {
            return SECTOR_IS_CRC_ERROR;
        }
    }

    return SECTOR_UNRECOGNIZED;
}

static void copy_list_block_string(char* target, size_t target_size, const char* source) {
    if (!target || target_size == 0) return;
    snprintf(target, target_size, "%s", source ? source : "");
}

static int append_list_block(ReturnListBlocks* result, const AdfListBlock* block) {
    size_t        new_capacity;
    AdfListBlock* blocks;

    if (!result || !block) return 0;
    if (result->blocks_size == result->blocks_capacity) {
        new_capacity = result->blocks_capacity ? result->blocks_capacity * 2 : 64;
        if (new_capacity < result->blocks_capacity ||
            new_capacity > SIZE_MAX / sizeof(*blocks)) return 0;
        blocks = (AdfListBlock*)realloc(result->blocks,
                                        new_capacity * sizeof(*blocks));
        if (!blocks) return 0;
        result->blocks = blocks;
        result->blocks_capacity = new_capacity;
    }
    result->blocks[result->blocks_size++] = *block;
    return 1;
}

void adf_free_list_blocks(ReturnListBlocks* result) {
    if (!result) return;
    if (result->blocks) free(result->blocks);
    memset(result, 0, sizeof(*result));
}

ReturnListBlocks adf_list_blocks(
    const ADF_File*       adf,
    BlockIntegrityParams* params,
    vector_t*             sectors) {
    size_t           bad_sectors = 0;
    size_t           counter = 0;
    ReturnListBlocks ret = {0};
    DirectoryEntries entries;
    DirectoryEntries_init(&entries);
    FileOrphans orphans;
    FileOrphans_init(&orphans);
    SectorOrphans sector_orphans;
    SectorOrphans_init(&sector_orphans);
    DirFlags dir_flags = {
      .show_sectors = 1,
      .show_deleted = params->only_bad || params->include_deleted_entries};

    if (adf->rootblock_sector) {
        if (params->only_bad || params->include_deleted_entries) {
            adf_get_dir(adf, NULL, &entries, &orphans, &sector_orphans, &dir_flags);
        } else {
            adf_get_dir_light(adf, NULL, &entries, &dir_flags);
        }
    }

    size_t num_sectors = sectors->size > 0 ? sectors->size : adf->num_sectors;
    bool   bootblock_has_bad_sector =
        adf->num_sectors > 1 &&
        (adf_is_bad_sector(adf->data) ||
         adf_is_bad_sector(adf->data + SECTOR_SIZE));

    for (size_t i = 0; i < num_sectors; ++i) {
        uint32_t sector = sectors->size > 0 ? sectors->data[i] : i;

        size_t offset = sector * SECTOR_SIZE;
        int    sector_type;

        if (adf->bitmap_sector != -1 && sector == adf->bitmap_sector) {
            sector_type = SECTOR_IS_BAM;
        } else {
            sector_type = adf_categorize_sector_nondos(adf, sector);
        }

        if (!adf->is_nodos && sector_type == SECTOR_UNRECOGNIZED &&
            adf_is_block_checksum_valid(adf->data + offset, CHECKSUM_POSITION_IN_BAM_BLOCK)) {
            sector_type = SECTOR_IS_OLD_BAM;
        }

        if (params->block_type != -1 && params->block_type != sector_type) {
            continue;
        }

        bool            has_checksum = sector_type == SECTOR_IS_BOOTBLOCK
                                           ? !adf->is_nodos && sector == 0 && !bootblock_has_bad_sector
                                           : adf_has_sector_checksum_by_type(sector_type);
        uint32_t        stored_checksum = 0;
        uint32_t        calculated_checksum = 0;
        bool            is_stored_checksum_valid = true;
        bool            is_block_free_in_bam = false;
        char            repeating_pattern[SECTOR_SIZE + 1];
        int             pattern_length;
        DirectoryEntry* entry = NULL;
        char*           entry_name = NULL;
        char            referenced_by[MAX_PATH_LENGTH + 1] = {0};
        AdfListBlock    list_block = {0};

        if (params->skip_checksumless && !has_checksum) {
            continue;
        }

        if (has_checksum) {
            // calculate and compare checksum
            if (sector == 0) {
                stored_checksum = read_sector_long(adf, sector, CHECKSUM_POSITION_IN_BOOTBLOCK);
                if (is_sector_dos_formatted_general(adf->data) || stored_checksum == 0) {
                    has_checksum = false;
                } else {
                    calculated_checksum = adf_bootblock_sum(adf->data + offset);
                    // stored_checksum_le = swap_uint32_endian(stored_checksum);
                    is_stored_checksum_valid = calculated_checksum == stored_checksum;
                }
            } else if (sector > 1) {
                uint32_t checksum_offset =
                    sector_type == SECTOR_IS_BAM || sector_type == SECTOR_IS_OLD_BAM
                        ? CHECKSUM_POSITION_IN_BAM_BLOCK
                        : CHECKSUM_POSITION_IN_COMMON_BLOCK;
                stored_checksum = read_sector_long(adf, sector, checksum_offset);
                calculated_checksum = adf_normal_sum(adf->data + offset, checksum_offset, SECTOR_SIZE);
                is_stored_checksum_valid = stored_checksum == calculated_checksum;
            }

            if (has_checksum && !is_stored_checksum_valid) {
                bad_sectors++;
            }
        } else {
            if (sector_type == SECTOR_IS_GW_BAD_SECTOR || sector_type == SECTOR_IS_DMS_ERR || sector_type == SECTOR_IS_WRONG_MFM_DECODED) {
                bad_sectors++;
            }
        }

        if (adf->bitmap_sector != -1) {
            if (sector > 1) {
                is_block_free_in_bam = adf_is_block_free_in_bitmap(adf->bitmap_block, sector);
            }
        }

        if (params->skip_free && (is_block_free_in_bam || sector <= 1)) {
            continue;
        }

        if (params->skip_used && (!is_block_free_in_bam || sector <= 1)) {
            continue;
        }

        if (sector_type == SECTOR_IS_ZERO && params->skip_zero) {
            continue;
        }

        if (params->only_bad &&
            sector_type != SECTOR_IS_GW_BAD_SECTOR &&
            sector_type != SECTOR_IS_DMS_ERR &&
            sector_type != SECTOR_IS_WRONG_MFM_DECODED &&
            (!has_checksum || (has_checksum && is_stored_checksum_valid))) {
            continue;
        }
        if (params->skip_ok && has_checksum && is_stored_checksum_valid) {
            continue;
        }

        if (params->only_unrecognized && sector_type != SECTOR_UNRECOGNIZED) {
            continue;
        }

        if (params->skip_unrecognized && sector_type == SECTOR_UNRECOGNIZED) {
            continue;
        }

        if (params->skip_empty && adf_is_sector_empty_by_type(sector_type)) {
            continue;
        }

        if (
            sector_type == SECTOR_IS_DIR_HEADER ||
            sector_type == SECTOR_IS_FILE_HEADER ||
            sector_type == SECTOR_IS_DIR_HARDLINK ||
            sector_type == SECTOR_IS_FILE_HARDLINK ||
            sector_type == SECTOR_IS_SOFTLINK ||
            sector_type == SECTOR_IS_FFS_DATA ||
            sector_type == SECTOR_IS_FILE_EXTENSION_BLOCK ||
            sector_type == SECTOR_IS_OFS_DATA ||
            sector_type == SECTOR_IS_GW_BAD_SECTOR ||
            sector_type == SECTOR_IS_DMS_ERR ||
            sector_type == SECTOR_IS_WRONG_MFM_DECODED) {
            entry = DirectoryEntries_find_by_sector(&entries, sector);
            entry_name = entry != NULL ? entry->path : NULL;
        }

        if (
            params->only_bad &&
            (sector_type == SECTOR_IS_GW_BAD_SECTOR ||
             sector_type == SECTOR_IS_DMS_ERR ||
             sector_type == SECTOR_IS_WRONG_MFM_DECODED)) {
            if (adf->rootblock_sector != -1) {
                RootBlock* root_block = Block_new_sector(sizeof(RootBlock), adf, adf->rootblock_sector);
                for (size_t i = 0; i < HASH_TABLE_SIZE; ++i) {
                    if (swap_uint32_endian(root_block->ht[i]) == sector) {
                        snprintf(referenced_by, sizeof(referenced_by), "<root>/<FileHeader LOST>");
                        break;
                    }
                }
                free(root_block);
            }

            for (size_t i = 0; i < entries.size; ++i) {
                DirectoryEntry* directory = &entries.array[i];
                if (!directory->is_dir || directory->is_deleted) {
                    continue;
                }

                DirectoryHeaderBlock* directory_header = Block_new_sector(
                    sizeof(DirectoryHeaderBlock), adf, directory->sector);
                for (size_t j = 0; j < HASH_TABLE_SIZE; ++j) {
                    if (swap_uint32_endian(directory_header->ht[j]) == sector) {
                        size_t      current_length = strlen(referenced_by);
                        const char* separator = current_length > 0 ? ", " : "";
                        snprintf(
                            referenced_by + current_length,
                            sizeof(referenced_by) - current_length,
                            "%s%s/<FileHeader LOST>",
                            separator,
                            directory->path);
                        break;
                    }
                }
                free(directory_header);
            }
        }

        list_block.sector = sector;
        list_block.sector_type = sector_type;
        list_block.has_checksum = has_checksum;
        list_block.checksum_valid = is_stored_checksum_valid;
        list_block.stored_checksum = stored_checksum;
        list_block.calculated_checksum = calculated_checksum;
        list_block.is_free = is_block_free_in_bam;
        list_block.has_bam_status = adf->bitmap_sector != -1 && sector > 1;
        list_block.has_entry = entry_name != NULL;
        list_block.entry_is_deleted = entry != NULL && entry->is_deleted;
        copy_list_block_string(list_block.category_name,
                               sizeof(list_block.category_name),
                               get_sector_category_name(sector_type));
        if (sector_type == SECTOR_IS_REPEATING_PATTERN) {
            pattern_length = find_repeating_string_pattern_in_sector(adf->data + offset,
                                                                     repeating_pattern);
            list_block.pattern_length = (size_t)pattern_length;
            copy_list_block_string(list_block.pattern,
                                   sizeof(list_block.pattern), repeating_pattern);
        }
        if (entry_name != NULL) {
            copy_list_block_string(list_block.entry_name,
                                   sizeof(list_block.entry_name), entry_name);
        }
        copy_list_block_string(list_block.referenced_by,
                               sizeof(list_block.referenced_by), referenced_by);
        if (!append_list_block(&ret, &list_block)) {
            ret.allocation_failed = 1;
            goto cleanup;
        }
        counter++;
    }

cleanup:
    DirectoryEntries_free(&entries);
    FileOrphans_free(&orphans);
    SectorOrphans_free(&sector_orphans);

    ret.bad_sectors = bad_sectors;
    ret.displayed_count = counter;
    return ret;
}

void adf_print_list_blocks(const ReturnListBlocks*     result,
                           const BlockIntegrityParams* params) {
    if (!result || !params) return;

    for (size_t index = 0; index < result->blocks_size; ++index) {
        const AdfListBlock* block = &result->blocks[index];

        if (show_messages && !params->internal_only) {
            if (params->show_tracks) {
                int cylinder;
                int head;
                int chs_sector;
                logical_sector_to_chs(block->sector, &cylinder, &head, &chs_sector);
                printf("%sT%02d.%d sector %2d%s", C_SEC, cylinder, head, chs_sector, C_RST);
            } else {
                printf("Sector %s%4u%s", C_SEC, block->sector, C_RST);
            }
            printf("%s%s%s", C_UN, DIR_SEPARATOR, C_RST);
            switch (block->sector_type) {
                case SECTOR_UNRECOGNIZED:
                    if (block->sector > 1) {
                        printf("%sUnrecognized%s", C_UN, C_RST);
                    }
                    break;
                case SECTOR_IS_REPEATING_PATTERN:
                    printf("Filled with pattern: \"%s\" (",
                           sanitize_buffer(block->pattern, block->pattern_length));
                    print_buffer_as_hex_bytes(mem_buffer_borrow((uint8_t*)block->pattern,
                                                                block->pattern_length));
                    printf(")");
                    break;
                case SECTOR_IS_GW_BAD_SECTOR:
                case SECTOR_IS_DMS_ERR:
                case SECTOR_IS_WRONG_MFM_DECODED:
                    printf("%s%s%s", C_BAD, block->category_name, C_RST);
                    break;
                default:
                    printf("%s%s%s", C_BLK, block->category_name, C_RST);
            }

            if (block->has_entry) {
                printf(
                    "%s%s%s%s%s%s",
                    C_UN,
                    DIR_SEPARATOR,
                    block->entry_is_deleted ? C_DEL : C_FIL,
                    block->entry_is_deleted && !color ? MARK_DELETED : "",
                    block->entry_name,
                    C_RST);
            }

            if (!block->has_entry && block->referenced_by[0] != '\0') {
                printf(
                    "%s%s%s%s%s",
                    C_UN,
                    DIR_SEPARATOR,
                    C_FIL,
                    block->referenced_by,
                    C_RST);
            }

            if (block->has_bam_status) {
                printf("%s%s%s", C_UN, DIR_SEPARATOR, C_RST);
                if (block->is_free) {
                    printf("%sFree%s", C_DEF, C_RST);
                } else {
                    printf("%sUsed%s", C_GOOD, C_RST);
                }
            }

            if (block->has_checksum) {
                printf("%s%s%s", C_UN, DIR_SEPARATOR, C_RST);
                if (!block->checksum_valid) {
                    printf("%swrong checksum%s", C_BAD, C_RST);
                    printf(" %08lx", block->stored_checksum);
                    printf(" (expected %08lx)", block->calculated_checksum);
                } else {
                    printf("%schecksum OK%s", C_GOOD, C_RST);
                }
            }

            printf("\n");
        } else if (!params->internal_only && (raw || raw2)) {
            print_sector(block->sector, index, PRINT_MODE_SECTOR, NULL);
        }
    }
}

int adf_fix_checksum(ADF_File* adf, vector_t* sectors) {
    size_t unique_count = 0;
    int    result = FN_FAIL;

    for (uint32_t i = 0; i < sectors->size; ++i) {
        int      fixed = 0;
        uint32_t sector = sectors->data[i];
        if (!adf_is_sector_num_valid(adf, sector, 0)) {
            log_message(LOG_ERROR, "Invalid sector number\n");
            return ERRORLEVEL_BAD_PARAMS;
        }

        size_t   sector_offset = sector * SECTOR_SIZE;
        uint8_t* sector_data = adf->data + sector_offset;

        int  sector_type = adf_categorize_sector(adf, sector);
        bool has_checksum = sector_type == SECTOR_IS_BOOTBLOCK ? !adf->is_nodos : adf_has_sector_checksum_by_type(sector_type);

        if (!has_checksum) {
            log_message(LOG_ERROR, "Sector %d does not have checksum\n", sector);
            return ERRORLEVEL_BAD_PARAMS;
        }

        if (sector == 0 || sector == 1) {
            adf_fix_bootblock_checksum(adf->data);
            fixed = 1;
        } else if (sector_type == SECTOR_IS_BAM) {
            adf_fix_bitmap_checksum((uint32_t*)sector_data);
            fixed = 1;
        } else {
            adf_fix_block_checksum(sector_data, CHECKSUM_POSITION_IN_COMMON_BLOCK);
            fixed = 1;
        }
        if (fixed) {
            print_sector(sector, unique_count++, PRINT_MODE_SECTOR, "checksum recalculated\n");
        }
    }

    return EXIT_SUCCESS;
}

void adf_write_buffer_to_sector(ADF_File* adf, uint32_t sector_number, size_t offset, const char* buffer, const size_t buffer_length) {
    if (sector_number >= adf->num_sectors) {
        log_message(LOG_ERROR, "Invalid sector number\n");
        return;
    }

    if (offset >= SECTOR_SIZE) {
        log_message(LOG_ERROR, "Invalid offset\n");
        return;
    }

    // Calculate byte offset of the sector
    size_t sector_offset = sector_number * SECTOR_SIZE;

    // Check if the binary data will fit into the sector starting at the given offset
    if (offset + buffer_length > SECTOR_SIZE) {
        log_message(LOG_ERROR, "Data exceeds sector size\n");
        return;
    }

    // Write the binary data to the sector at the given offset
    memcpy(adf->data + sector_offset + offset, buffer, buffer_length);
}

// Function to determine the repeating string pattern in the sector
int find_repeating_string_pattern_in_sector(uint8_t* sector, char* result) {
    for (size_t pattern_length = 1; pattern_length <= SECTOR_SIZE / 2; pattern_length++) {
        int is_pattern = 1;
        for (size_t i = 0; i < SECTOR_SIZE; i++) {
            if (sector[i] != sector[i % pattern_length]) {
                is_pattern = 0;
                break;
            }
        }
        if ((pattern_length < SECTOR_SIZE / 2) && is_pattern) {
            memcpy(result, sector, pattern_length);
            result[pattern_length] = '\0';
            // check if whole sector is filled
            if (is_sector_filled_with(sector, (uint8_t*)result, pattern_length, pattern_length)) {
                return pattern_length;
            }
            // if not - fallthrough
        }
    }
    // If no repeating pattern is found, empty string is returned
    result[0] = '\0';
    return 0;
}

int adf_get_bam_sectors_sum_by_type(const ADF_File* adf, int used) {
    int count = 0;  // bootblock (sectors 0 and 1) is always treated as used

    // TODO: overdumps cannot check bitmap past sector 1759
    for (size_t sector = 2; sector < adf->num_sectors; sector++) {
        bool is_free = adf_is_block_free_in_bitmap(adf->bitmap_block, sector);
        if (is_free && !used || !is_free && used) {
            count++;
        }
    }
    return count;
}

int adf_get_free_sectors_prefer_distinct(const ADF_File* adf, vector_t* sectors, vector_t* sectors_not_allowed, vector_t* sectors_preferred, uint32_t sectors_needed, int force_sectors) {
    uint32_t free_sectors_found = 0;
    vector_t bootblock_sectors;
    vector_init(&bootblock_sectors);
    adf_get_bootblock_sectors(adf, &bootblock_sectors);

    // check preferred sectors first
    if (sectors_preferred->size > 0) {
        for (size_t i = 0; i < sectors_preferred->size; i++) {
            uint32_t sector = sectors_preferred->data[i];
            if (vector_find(sectors_not_allowed, sector) == -1 &&
                (force_sectors || (vector_find(&bootblock_sectors, sector) == -1 && adf_is_block_free_in_bitmap(adf->bitmap_block, sector)))) {
                if (vector_push_distinct(sectors, sector)) {
                    free_sectors_found++;
                }
                if (sectors_needed == free_sectors_found) {
                    goto cleanup;
                }
            }
        }
    }

    for (size_t sector = adf->rootblock_sector + 1; sector < adf->num_sectors; sector++) {
        if (vector_find(sectors_not_allowed, sector) == -1 && vector_find(&bootblock_sectors, sector) == -1 && adf_is_block_free_in_bitmap(adf->bitmap_block, sector)) {
            if (sectors_preferred->size > 0 && vector_find(sectors_not_allowed, sector) != -1) {
                continue;
            }
            if (vector_push_distinct(sectors, sector)) {
                free_sectors_found++;
            }
            if (sectors_needed == free_sectors_found) {
                goto cleanup;
            }
        }
    }
    for (size_t sector = 2; sector < adf->rootblock_sector; sector++) {
        if (vector_find(sectors_not_allowed, sector) == -1 && vector_find(&bootblock_sectors, sector) == -1 && adf_is_block_free_in_bitmap(adf->bitmap_block, sector)) {
            if (sectors_preferred->size > 0 && vector_find(sectors_not_allowed, sector) != -1) {
                continue;
            }
            if (vector_push_distinct(sectors, sector)) {
                free_sectors_found++;
            }
            if (sectors_needed == free_sectors_found) {
                goto cleanup;
            }
        }
    }

cleanup:
    vector_cleanup(&bootblock_sectors);
    return free_sectors_found;
}

int adf_get_free_sectors(const ADF_File* adf, vector_t* sectors, uint32_t sectors_needed) {
    uint32_t free_sectors_found = 0;
    vector_t bootblock_sectors;
    vector_init(&bootblock_sectors);
    adf_get_bootblock_sectors(adf, &bootblock_sectors);

    for (size_t sector = adf->rootblock_sector + 1; sector < adf->num_sectors; sector++) {
        if (vector_find(&bootblock_sectors, sector) == -1 && adf_is_block_free_in_bitmap(adf->bitmap_block, sector)) {
            if (vector_push_distinct(sectors, sector)) {
                free_sectors_found++;
            }
            if (sectors_needed == free_sectors_found) {
                goto cleanup;
            }
        }
    }
    for (size_t sector = 2; sector < adf->rootblock_sector; sector++) {
        if (vector_find(&bootblock_sectors, sector) == -1 && adf_is_block_free_in_bitmap(adf->bitmap_block, sector)) {
            if (vector_push_distinct(sectors, sector)) {
                free_sectors_found++;
            }
            if (sectors_needed == free_sectors_found) {
                goto cleanup;
            }
        }
    }

cleanup:
    vector_cleanup(&bootblock_sectors);
    return free_sectors_found;
}

int adf_write_file(ADF_File* adf, char* amiga_file_pattern, FILE* file, const LocalFileMetadata* metadata, int file_header, uint32_t parent, vector_t* exclude_sectors, vector_t* prefer_sectors, int force_sectors) {
    int      result = FN_OK;
    bool     file_header_block_ok = false;
    void*    file_header_block = NULL;
    uint32_t header_key;

    if (!file || file_seek64(file, 0, SEEK_END) != 0) return FN_FAIL;
    int64_t input_size = file_tell64(file);
    if (input_size < 0 || (uint64_t)input_size > adf->num_sectors * (uint64_t)SECTOR_SIZE ||
        file_seek64(file, 0, SEEK_SET) != 0) {
        log_message(LOG_ERROR, "Input file is unreadable or larger than the image.\n");
        return FN_FAIL;
    }
    size_t file_size = (size_t)input_size;

    int DATA_SIZE = adf->is_ffs ? SECTOR_SIZE : OFS_DATA_SIZE;
    int data_blocks_needed = (file_size + DATA_SIZE - 1) / DATA_SIZE;  // ceil (file_size / DATA_SIZE)
    int extension_blocks_needed = data_blocks_needed > HASH_TABLE_SIZE
                                      ? (data_blocks_needed - 1) / HASH_TABLE_SIZE
                                      : 0;

    vector_t new_file_header_blocks;
    vector_t new_data_blocks;
    vector_t new_file_ext_blocks;
    vector_init(&new_file_header_blocks);
    vector_init_with_size(&new_data_blocks, NUM_SECTORS);
    vector_init(&new_file_ext_blocks);

    vector_t data_blocks;
    vector_t file_ext_blocks;
    vector_init(&data_blocks);
    vector_init(&file_ext_blocks);

    if (show_verbose_messages) {
        printf("Replacement file size: %d, data blocks needed: %d, extension blocks needed: %d\n", file_size, data_blocks_needed, extension_blocks_needed);
    }

    if (exclude_sectors->size > 0) {
        if (show_verbose_messages) {
            printf("Excluded sectors:");
        }
        vector_print(exclude_sectors);
    }

    int file_header_block_sector = file_header != -1 ? file_header : adf_find_file_header_block(adf, amiga_file_pattern);
    if (file_header_block_sector != -1) {
        int sector_type = adf_categorize_sector(adf, file_header_block_sector);
        // check if sector is really FileHeader - it could be empty or wrong
        if (sector_type == SECTOR_IS_FILE_HEADER) {
            // check if FileHeader checksum is correct
            if (adf_is_block_checksum_valid(adf->data + file_header_block_sector * SECTOR_SIZE, CHECKSUM_POSITION_IN_COMMON_BLOCK)) {
                FileHeaderBlockN* normalized = FileHeaderBlock_new(adf, file_header_block_sector);
                if (normalized != NULL) {
                    file_header_block_ok = true;
                    file_header_block = Block_new_sector(
                        adf->is_lnfs ? sizeof(LFNFileHeaderBlock) : sizeof(FileHeaderBlock),
                        adf,
                        file_header_block_sector);
                    header_key = swap_uint32_endian(normalized->header_key);

                    adf_collect_data_blocks_keys(adf, file_header_block_sector, &data_blocks, &file_ext_blocks);

                    vector_add_array_distinct(&new_data_blocks, &data_blocks);
                    vector_add_array_distinct(&new_file_ext_blocks, &file_ext_blocks);
                    free(normalized);
                }
            } else {
                if (show_verbose_messages) {
                    printf("File Header block checksum incorrect, let's create a new one.\n");
                }
            }
        } else if (show_verbose_messages) {
            printf("Given sector is not FileHeader block, let's create a new one.\n");
        }
    }

    if (file_header_block_ok && show_verbose_messages) {
        printf("Existing FileHeader block: %d\n", file_header_block_sector);
        printf("Existing data blocks: ");
        vector_print(&data_blocks);

        printf("Existing File Extension blocks: ");
        vector_print(&file_ext_blocks);
    }

    if (!file_header_block_ok) {
        if (parent == -1) {
            log_message(LOG_ERROR, "File not found, make sure you have given correct amiga file path.\n");
            result = FN_FAIL;
            goto end;
        }
        size_t sectors_allocated = adf_get_free_sectors_prefer_distinct(adf, &new_file_header_blocks, exclude_sectors, prefer_sectors, 1, force_sectors);
        if (sectors_allocated != 1) {
            log_message(LOG_ERROR, "Not enough free sectors left, %d more needed.\n", 1);
            result = FN_FAIL;
            goto end;
        }
        header_key = new_file_header_blocks.data[0];
        file_header_block_sector = header_key;
        if (show_verbose_messages) {
            printf("Allocated sector %d for new FileHeader block: %d\n", header_key);
        }
        if (adf->is_lnfs) {
            file_header_block = LFNFileHeaderBlock_create(
                new_file_header_blocks.data,
                header_key,
                0,
                parent,
                0,
                file_size,
                get_last_path_component(amiga_file_pattern));
        } else {
            file_header_block = FileHeaderBlock_create(
                new_file_header_blocks.data,
                header_key,
                0,
                parent,
                0,
                file_size,
                get_last_path_component(amiga_file_pattern));
        }
        Block_write(file_header_block, SECTOR_SIZE, &adf->data[header_key * SECTOR_SIZE]);
        adf_set_bam_dt(adf, &new_file_header_blocks, true);
        if (show_verbose_messages) {
            printf("FileHeader block created.\n");
        }
    }

    // create new arrays needed for imported file

    // if we need more data blocks - allocate it
    if (new_data_blocks.size < data_blocks_needed) {
        size_t sectors_to_allocate = data_blocks_needed - new_data_blocks.size;
        if (show_verbose_messages) {
            printf("Need %d more blocks to fit file\n", sectors_to_allocate);
        }
        size_t allocated_sectors = adf_get_free_sectors_prefer_distinct(adf, &new_data_blocks, exclude_sectors, prefer_sectors, sectors_to_allocate, force_sectors);
        if (allocated_sectors != sectors_to_allocate) {
            log_message(LOG_ERROR, "Not enough free sectors left, %d more needed.\n", sectors_to_allocate - allocated_sectors);
            result = FN_FAIL;
            goto end;
        } else {
            if (adf->is_lnfs) {
                ((LFNFileHeaderBlock*)file_header_block)->first_data = swap_uint32_endian(new_data_blocks.data[0]);
            } else {
                ((FileHeaderBlock*)file_header_block)->first_data = swap_uint32_endian(new_data_blocks.data[0]);
            }
            if (show_verbose_messages) {
                printf("Allocated %d sectors.\n", allocated_sectors);
                printf("New data blocks: ");
                vector_print(&new_data_blocks);
            }
        }
    } else if (data_blocks_needed < new_data_blocks.size) {
        // if we need less data blocks - remove it
        vector_set_length(&new_data_blocks, data_blocks_needed);
        if (show_verbose_messages) {
            printf("New data blocks: ");
            vector_print(&new_data_blocks);
        }
    }

    if (new_file_ext_blocks.size < extension_blocks_needed) {
        size_t sectors_to_allocate = extension_blocks_needed - new_file_ext_blocks.size;
        if (show_verbose_messages) {
            printf("Need %d more ext. blocks to fit file\n", sectors_to_allocate);
        }
        // array_join new_data_blocks + exclude_sectors
        vector_t joined_sectors;
        vector_init(&joined_sectors);
        vector_add_array_distinct(&joined_sectors, &new_data_blocks);
        vector_add_array_distinct(&joined_sectors, exclude_sectors);
        size_t allocated_sectors = adf_get_free_sectors_prefer_distinct(adf, &new_file_ext_blocks, &joined_sectors, prefer_sectors, sectors_to_allocate, force_sectors);
        vector_cleanup(&joined_sectors);

        if (allocated_sectors != sectors_to_allocate) {
            log_message(LOG_ERROR, "Not enough free sectors left, %d more needed.\n", sectors_to_allocate - allocated_sectors);
            result = FN_FAIL;
            goto end;
        } else if (show_verbose_messages) {
            printf("New Extension blocks: ");
            vector_print(&new_file_ext_blocks);
        }
    } else if (extension_blocks_needed < new_file_ext_blocks.size) {
        // if we need less ext blocks - remove it
        vector_set_length(&new_file_ext_blocks, extension_blocks_needed);
        if (show_verbose_messages) {
            printf("Allocated succesfully\n");
            printf("New ext blocks: ");
            vector_print(&new_file_ext_blocks);
        }
    }

    // clear existing blocks
    if (show_verbose_messages) {
        printf("Clearing existing data & file ext. blocks...");
    }
    adf_wipe_sectors_dt(adf, &data_blocks);
    adf_wipe_sectors_dt(adf, &file_ext_blocks);
    if (show_verbose_messages) {
        printf(" done.\n");
    }

    // update BAM
    if (show_verbose_messages) {
        printf("Updating BAM...");
    }
    adf_set_bam_dt(adf, &data_blocks, false);
    adf_set_bam_dt(adf, &file_ext_blocks, false);
    if (show_verbose_messages) {
        printf(" done.\n");
    }

    // fill data_blocks hash table pf FileHeader
    if (show_verbose_messages) {
        printf("Updating FileHeader...");
    }
    uint32_t* header_data_blocks = adf->is_lnfs
                                       ? ((LFNFileHeaderBlock*)file_header_block)->data_blocks
                                       : ((FileHeaderBlock*)file_header_block)->data_blocks;
    for (size_t i = HASH_TABLE_SIZE; i > 0; --i) {
        if (HASH_TABLE_SIZE - i < new_data_blocks.size) {
            header_data_blocks[i - 1] = swap_uint32_endian(new_data_blocks.data[HASH_TABLE_SIZE - i]);
        } else {
            header_data_blocks[i - 1] = 0;
        }
    }

    if (adf->is_lnfs) {
        LFNFileHeaderBlock* raw_file_header = (LFNFileHeaderBlock*)file_header_block;
        raw_file_header->byte_size = swap_uint32_endian(file_size);
        raw_file_header->high_seq = swap_uint32_endian(__min(new_data_blocks.size, HASH_TABLE_SIZE));
        raw_file_header->extension = extension_blocks_needed > 0 ? swap_uint32_endian(new_file_ext_blocks.data[0]) : 0;
        if (metadata) {
            raw_file_header->protect = swap_uint32_endian(encode_protection_flags(metadata->protection));
            raw_file_header->days = swap_uint32_endian(metadata->modification_time.days);
            raw_file_header->mins = swap_uint32_endian(metadata->modification_time.mins);
            raw_file_header->ticks = swap_uint32_endian(metadata->modification_time.ticks);
        }
    } else {
        FileHeaderBlock* raw_file_header = (FileHeaderBlock*)file_header_block;
        raw_file_header->byte_size = swap_uint32_endian(file_size);
        raw_file_header->high_seq = swap_uint32_endian(__min(new_data_blocks.size, HASH_TABLE_SIZE));
        raw_file_header->extension = extension_blocks_needed > 0 ? swap_uint32_endian(new_file_ext_blocks.data[0]) : 0;
        if (metadata) {
            raw_file_header->protect = swap_uint32_endian(encode_protection_flags(metadata->protection));
            raw_file_header->days = swap_uint32_endian(metadata->modification_time.days);
            raw_file_header->mins = swap_uint32_endian(metadata->modification_time.mins);
            raw_file_header->ticks = swap_uint32_endian(metadata->modification_time.ticks);
        }
    }

    adf_update_block(adf, file_header_block_sector, file_header_block);

    // update BAM
    adf_set_bam_dt(adf, &new_data_blocks, true);
    if (show_verbose_messages) {
        printf(" done.\n");
    }

    if (extension_blocks_needed > 0) {
        for (size_t i = 0; i < new_file_ext_blocks.size; ++i) {
            uint32_t sec = new_file_ext_blocks.data[i];
            bool     is_last_ext_block = i + 1 == new_file_ext_blocks.size;
            size_t   remainder = (new_data_blocks.size % HASH_TABLE_SIZE);
            size_t   hashes_in_ht = !is_last_ext_block ? HASH_TABLE_SIZE : (remainder ? remainder : HASH_TABLE_SIZE);

            FileExtensionBlock* fb = FileExtensionBlock_create(
                &new_data_blocks.data[(i + 1) * HASH_TABLE_SIZE],
                sec,
                hashes_in_ht,
                file_header_block_sector,
                !is_last_ext_block ? new_file_ext_blocks.data[i + 1] : 0);
            Block_write(fb, SECTOR_SIZE, &adf->data[sec * SECTOR_SIZE]);
            free(fb);
            adf_set_bam_dt(adf, &new_file_ext_blocks, true);
        }
    }

    uint32_t extension_first_block = 0;
    uint32_t seq = 0;

    while (seq < data_blocks_needed) {
        for (int32_t block_index = 0; block_index < new_data_blocks.size; block_index++) {
            seq++;
            bool     is_last_block = seq == new_data_blocks.size;
            uint32_t block_num = new_data_blocks.data[block_index];
            size_t   bytes_to_read = is_last_block
                                         ? (file_size % DATA_SIZE ? file_size % DATA_SIZE : DATA_SIZE)
                                         : DATA_SIZE;

            // read file chunk to memory
            uint8_t read_data[SECTOR_SIZE] = {0};
            size_t  bytes_read = fread(read_data, 1, bytes_to_read, file);

            if (bytes_read != bytes_to_read) {
                log_message(LOG_ERROR, "Could not read %zu bytes from file\n", bytes_to_read);
                result = FN_FAIL;
                goto end;
            }

            void* block = NULL;
            if (show_verbose_messages) {
                printf("Sector %d: seq: %d\n", block_num, seq);
            }
            block = DataBlock_create(read_data, bytes_to_read, header_key, seq, is_last_block ? 0 : new_data_blocks.data[block_index + 1], adf->is_ffs);

            size_t offset = block_num * SECTOR_SIZE;
            Block_write(block, SECTOR_SIZE, &adf->data[offset]);
            free(block);
        }
    }

    // update parent hash table with new FileHeader block
    if (!file_header_block_ok && parent != -1) {
        char              name[MAX_LFN_NAME_LENGTH + 1];
        FileHeaderBlockN* normalized = FileHeaderBlock_new(adf, file_header_block_sector);
        if (normalized == NULL) {
            result = FN_FAIL;
            goto end;
        }
        strncpy(name, normalized->filename, sizeof(name) - 1);
        name[sizeof(name) - 1] = '\0';
        free(normalized);
        uint8_t hash_index = adf_hash_name(name, adf->is_intl);

        // 0 as header_key means header_sector will be appended on the end of the hash chain
        replace_hash_in_hashchain(adf, parent, 0, hash_index, header_key);
    }

end:
    free(file_header_block);
    vector_cleanup(&data_blocks);
    vector_cleanup(&file_ext_blocks);
    vector_cleanup(&new_file_header_blocks);
    vector_cleanup(&new_data_blocks);
    vector_cleanup(&new_file_ext_blocks);

    return result;
}

static int adf_find_file_header_block_by_status(const ADF_File* adf, char* name, bool deleted_only) {
    char     path[MAX_PATH_LENGTH] = {0};
    vector_t all_headers;
    vector_init(&all_headers);
    adf_collect_header_keys_dt(adf, &all_headers);

    for (uint32_t sector = 0; sector < adf->num_sectors; ++sector) {
        if (sector < 2) {
            continue;
        }

        int sector_type = adf_categorize_sector(adf, sector);

        if (sector_type == SECTOR_IS_FILE_HEADER) {
            if (adf_is_header_key_deleted(adf, &all_headers, sector) != deleted_only) {
                continue;
            }
            get_full_path(adf, sector, path);

            // FOUND IT
            if (strcmpi(name, path) == 0) {
                vector_cleanup(&all_headers);
                return sector;
            }
        } else if (sector_type == SECTOR_IS_FILE_HARDLINK || sector_type == SECTOR_IS_SOFTLINK) {
            uint32_t target_sector;

            if (adf_is_header_key_deleted(adf, &all_headers, sector) != deleted_only ||
                adf_get_link_alias_path(adf, sector, path) != FN_OK ||
                adf_resolve_link_target(adf, sector, &target_sector) != FN_OK ||
                adf_categorize_sector(adf, target_sector) != SECTOR_IS_FILE_HEADER) {
                continue;
            }

            if (strcmpi(name, path) == 0) {
                vector_cleanup(&all_headers);
                return (int)target_sector;
            }
        }
    }

    vector_cleanup(&all_headers);
    return FN_FAIL;
}

int adf_find_file_header_block(const ADF_File* adf, char* name) {
    return adf_find_file_header_block_by_status(adf, name, false);
}

static int adf_find_lost_dir_child_header_block(const ADF_File* adf, const char* path,
                                                vector_t* all_headers, bool deleted_only) {
    int  parent_sector = -1;
    int  parsed_length = 0;
    char child_name[MAX_LFN_NAME_LENGTH + 1] = {0};

    if (sscanf(path, MARK_DELETED_DIR "@%d/%107[^/]%n", &parent_sector, child_name, &parsed_length) != 2 ||
        parent_sector < 0 || path[parsed_length] != '\0') {
        return FN_FAIL;
    }

    for (uint32_t sector = 2; sector < adf->num_sectors; ++sector) {
        int      sector_type = adf_categorize_sector(adf, sector);
        char     entry_name[MAX_LFN_NAME_LENGTH + 1] = {0};
        uint32_t parent;
        uint32_t header_key;

        if (sector_type == SECTOR_IS_FILE_HEADER) {
            FileHeaderBlockN* header = FileHeaderBlock_new(adf, sector);
            if (header == NULL) {
                continue;
            }
            parent = swap_uint32_endian(header->parent);
            header_key = swap_uint32_endian(header->header_key);
            strncpy(entry_name, header->filename, sizeof(entry_name) - 1);
            free(header);
        } else if (sector_type == SECTOR_IS_DIR_HEADER) {
            DirectoryHeaderBlockN* header = DirectoryHeaderBlock_new(adf, sector);
            if (header == NULL) {
                continue;
            }
            parent = swap_uint32_endian(header->parent);
            header_key = swap_uint32_endian(header->header_key);
            strncpy(entry_name, header->dirname, sizeof(entry_name) - 1);
            free(header);
        } else {
            continue;
        }

        if (parent == (uint32_t)parent_sector && strcmpi(entry_name, child_name) == 0 &&
            adf_is_header_key_deleted(adf, all_headers, header_key) == deleted_only) {
            return sector;
        }
    }

    return FN_FAIL;
}

static int adf_find_file_or_dir_header_block_by_status(const ADF_File* adf, char* name, bool deleted_only) {
    char     path[MAX_PATH_LENGTH] = {0};
    vector_t all_headers;
    vector_init(&all_headers);
    adf_collect_header_keys_dt(adf, &all_headers);

    int lost_dir_child_header = adf_find_lost_dir_child_header_block(adf, name, &all_headers, deleted_only);
    if (lost_dir_child_header != FN_FAIL) {
        vector_cleanup(&all_headers);
        return lost_dir_child_header;
    }

    for (uint32_t sector = 0; sector < adf->num_sectors; ++sector) {
        if (sector < 2) {
            continue;
        }

        int sector_type = adf_categorize_sector(adf, sector);

        if (sector_type == SECTOR_IS_FILE_HEADER || sector_type == SECTOR_IS_DIR_HEADER) {
            if (adf_is_header_key_deleted(adf, &all_headers, sector) != deleted_only) {
                continue;
            }
            get_full_path(adf, sector, path);

            if (debug) {
                printf("Full path: %s\n", path);
            }

            // FOUND IT
            if (strcmpi(name, path) == 0) {
                vector_cleanup(&all_headers);
                return sector;
            }
        }
    }

    vector_cleanup(&all_headers);
    return FN_FAIL;
}

int adf_find_file_or_dir_header_block(const ADF_File* adf, char* name) {
    return adf_find_file_or_dir_header_block_by_status(adf, name, false);
}

int adf_find_deleted_file_or_dir_header_block(const ADF_File* adf, char* name) {
    return adf_find_file_or_dir_header_block_by_status(adf, name, true);
}

int adf_get_data_blocks_from_header_dt(const ADF_File* adf, uint32_t header_sector, vector_t* data_blocks, uint32_t* data_size) {
    FileHeaderBlockN* header = FileHeaderBlock_new(adf, header_sector);
    uint32_t          extension_sector;

    if (header == NULL) return FN_FAIL;

    // Collect data blocks from the header
    size_t count = 0;
    for (int32_t i = HASH_TABLE_SIZE - 1; i >= 0; i--) {
        uint32_t data_block = header->data_blocks[i];
        if (data_block != 0) {
            uint32_t sector = swap_uint32_endian(data_block);
            if (adf_is_sector_num_valid(adf, sector, 2)) {
                if (vector_push_distinct(data_blocks, sector) == 0 && debug) {
                    log_message(LOG_WARNING, "Data block with same sector number encoutered in data blocks sequence in File Header!\n");
                }
            } else {
                if (debug) {
                    log_message(LOG_ERROR, "Sector number in file header hash table incorrect.\n");
                }
                break;
            }
        } else {
            break;
        }
    }

    extension_sector = swap_uint32_endian(header->extension);
    *data_size = swap_uint32_endian(header->byte_size);
    free(header);

    size_t extension_count = 0;
    while (extension_sector != 0 && extension_count++ < adf->num_sectors) {
        if (!adf_is_sector_num_valid_quiet(adf, extension_sector, 2) ||
            adf_categorize_sector(adf, extension_sector) != SECTOR_IS_FILE_EXTENSION_BLOCK) {
            break;
        }
        FileExtensionBlock* ext = Block_new_sector(sizeof(FileExtensionBlock), adf, extension_sector);
        for (int32_t i = HASH_TABLE_SIZE - 1; i >= 0; i--) {
            if (ext->data_blocks[i] != 0) {
                uint32_t sector = swap_uint32_endian(ext->data_blocks[i]);
                if (adf_is_sector_num_valid(adf, sector, 2)) {
                    if (vector_push_distinct(data_blocks, sector) == 0 && debug) {
                        log_message(LOG_WARNING, "Data block with same sector number encoutered in data blocks sequence in File Header!\n");
                    }
                } else {
                    if (debug) {
                        log_message(LOG_ERROR, "Sector number in file header hash table incorrect.\n");
                    }
                    break;
                }
            }
        }
        extension_sector = swap_uint32_endian(ext->extension);
        free(ext);
    }

    return FN_OK;
}

int adf_get_data_blocks_from_header_as_seq_dt(const ADF_File* adf, uint32_t header_sector, vector_t* data_blocks) {
    FileHeaderBlockN* header = FileHeaderBlock_new(adf, header_sector);
    uint32_t          next_data_block = swap_uint32_endian(header->first_data);
    free(header);

    if (adf_is_sector_num_valid(adf, next_data_block, 2)) {
        adf_get_data_blocks_from_ofs_data_blocks_sequence_dt(adf, next_data_block, data_blocks);
    }

    return FN_OK;
}

int adf_get_data_blocks_from_ofs_data_blocks_sequence_dt(const ADF_File* adf, uint32_t first_data_block, vector_t* data_blocks) {
    // Collect data blocks block sequence
    size_t   count = 0;
    uint32_t next_data_block = first_data_block;
    while (next_data_block != 0 && adf_is_sector_num_valid(adf, next_data_block, 2)) {
        DataBlockOFS* datablock = Block_new_sector(sizeof(DataBlockOFS), adf, next_data_block);
        if (vector_push_distinct(data_blocks, next_data_block) == 0 && debug) {
            log_message(LOG_WARNING, "Data block with same sector number encoutered in data blocks sequence!\n");
        }
        next_data_block = swap_uint32_endian(datablock->next_data);
        free(datablock);
    }

    return FN_OK;
}

void adf_get_dir_process_file_header(const ADF_File* adf, uint32_t sector, const SearchPattern* path_matcher, DirectoryEntries* entries, vector_t* all_headers, DirFlags* dir_flags) {
    char            filename[MAX_LFN_NAME_LENGTH + 1 + 2] = {0};
    char            comment[MAX_COMMENT_LENGTH + 1 + 2] = {0};
    char            version_summary[AMIGA_VERSION_NAME_MAX + AMIGA_VERSION_VALUE_MAX + AMIGA_VERSION_DATE_MAX + 4] = {0};
    char            path[MAX_PATH_LENGTH] = {0};
    bool            is_deleted = false;
    uint32_t        byte_size;
    uint32_t        header_key;
    uint32_t        parent;
    uint32_t        first_data;
    uint32_t        hash_chain;
    uint32_t        days;
    uint32_t        mins;
    uint32_t        ticks;
    uint32_t        protect;
    uint32_t        comment_block;
    const uint32_t* date_fields;

    FileHeaderBlockN* file_header_block = FileHeaderBlock_new(adf, sector);
    if (file_header_block == NULL) {
        return;
    }
    strncpy(filename, file_header_block->filename, sizeof(filename) - 1);
    strncpy(comment, file_header_block->comment, sizeof(comment) - 1);
    byte_size = swap_uint32_endian(file_header_block->byte_size);
    header_key = swap_uint32_endian(file_header_block->header_key);
    parent = swap_uint32_endian(file_header_block->parent);
    first_data = swap_uint32_endian(file_header_block->first_data);
    hash_chain = swap_uint32_endian(file_header_block->hash_chain);
    days = swap_uint32_endian(file_header_block->days);
    mins = swap_uint32_endian(file_header_block->mins);
    ticks = swap_uint32_endian(file_header_block->ticks);
    protect = swap_uint32_endian(file_header_block->protect);
    comment_block = swap_uint32_endian(file_header_block->comment_block);
    if (comment_block != 0) {
        vector_push_distinct(&entries->used_blocks, comment_block);
    }
    date_fields = &file_header_block->days;
    if (debug) {
        printf("FileHeader block found: sector: %d, dirname: %s\n", sector, filename);
    }
    get_parent_dir_path(adf, sector, path, 0);

    // FIX: do not continue prematurely, we need to store blocks used by directory in DirectoryEntries used_blocks,
    // to allow accurate determining of orphans
    if (path_matcher != NULL && !search_pattern_matches(path_matcher, path)) {
        free(file_header_block);
        return;
    }

    if (all_headers != NULL) {
        is_deleted = adf_is_header_key_deleted(adf, all_headers, header_key);
    }

    if (!is_deleted || (is_deleted && dir_flags->show_deleted)) {
        // get file
        uint8_t* buffer = NULL;
        uint32_t buffer_length = 0;
        uint32_t crc32 = 0;
        double   entropy = 0;

        if (dir_flags->show_crc || dir_flags->show_id || dir_flags->show_entropy || dir_flags->show_version) {
            if (adf_extract_file_from_fileheader_to_buffer_dt(adf, sector, &buffer, &buffer_length, 1, 0) == FN_OK) {
                mem_buffer_t file_buffer = mem_buffer_borrow(buffer, buffer_length);
                if (dir_flags->show_crc || dir_flags->show_id) {
                    crc32 = calculate_crc32(file_buffer);
                }
                if (dir_flags->show_entropy) {
                    entropy = calculate_entropy(file_buffer);
                }
                if (dir_flags->show_version) {
                    amiga_version_info_t version;
                    if (find_amiga_version(&file_buffer, &version)) {
                        snprintf(version_summary, sizeof(version_summary), "%s %s%s%s%s",
                                 version.name, version.version,
                                 version.date[0] ? " (" : "",
                                 version.date,
                                 version.date[0] ? ")" : "");
                    }
                }
                free(buffer);
            } else {
                if (debug) {
                    log_message(LOG_ERROR, "Can't get file contents to calculate crc32/entropy!\n");
                }
            }
        }

        // prepare struct
        DirectoryEntry entry = {0};
        quote_if_space(filename);
        strncpy(entry.filename, filename, sizeof(entry.filename) - 1);
        entry.filename[sizeof(entry.filename) - 1] = '\0';

        entry.sector = sector;
        entry.byte_size = adf_is_byte_size_valid(adf, byte_size) ? byte_size : 0;
        entry.header_key = header_key;
        entry.parent = parent;
        entry.first_data = first_data;
        entry.hash_chain = hash_chain;
        entry.crc32 = crc32;
        entry.entropy = entropy;
        entry.is_dir = 0;
        entry.is_deleted = is_deleted;
        strcpy(entry.version, version_summary);
        strcpy(entry.comment, comment);
        strcpy(entry.path, path);
        entry.amiga_days = days;
        entry.amiga_mins = mins;
        entry.amiga_ticks = ticks;
        entry.amiga_protection = protect;

        if (dir_flags->show_date) {
            // date
            datetime_to_string(date_fields[0], date_fields[1], date_fields[2], entry.date);
        }

        if (dir_flags->show_flags) {
            // Protection flags
            protection_flags_to_string(file_header_block->protect, entry.protection);
        }

        vector_t data_blocks;
        vector_t file_ext_blocks;

        vector_init(&data_blocks);
        vector_init(&file_ext_blocks);

        if (dir_flags->show_sectors || dir_flags->show_orphans) {
            adf_collect_data_blocks_keys(adf, entry.header_key, &data_blocks, &file_ext_blocks);
        }

        vector_clone(&data_blocks, &entry.data_blocks);
        vector_clone(&file_ext_blocks, &entry.extension_blocks);

        vector_add_array_distinct(&entries->data_blocks, &data_blocks);

        vector_cleanup(&data_blocks);
        vector_cleanup(&file_ext_blocks);

        DirectoryEntries_add(entries, &entry);
    }
    free(file_header_block);
    if (debug) {
        printf("FileHeader processing finished\n");
    }
}

void adf_get_dir_process_dir_header(const ADF_File* adf, uint32_t sector, const SearchPattern* path_matcher, DirectoryEntries* entries, vector_t* all_headers, DirFlags* dir_flags) {
    char            dirname[MAX_LFN_NAME_LENGTH + 1 + 2] = {0};
    char            comment[MAX_COMMENT_LENGTH + 1 + 2] = {0};
    char            path[MAX_PATH_LENGTH] = {0};
    bool            is_deleted = false;
    uint32_t        header_key;
    uint32_t        parent;
    uint32_t        hash_chain;
    uint32_t        days;
    uint32_t        mins;
    uint32_t        ticks;
    uint32_t        protect;
    uint32_t        comment_block;
    const uint32_t* date_fields;

    DirectoryHeaderBlockN* dir = DirectoryHeaderBlock_new(adf, sector);
    if (dir == NULL) {
        return;
    }
    strncpy(dirname, dir->dirname, sizeof(dirname) - 1);
    strncpy(comment, dir->comment, sizeof(comment) - 1);
    header_key = swap_uint32_endian(dir->header_key);
    parent = swap_uint32_endian(dir->parent);
    hash_chain = swap_uint32_endian(dir->hash_chain);
    days = swap_uint32_endian(dir->days);
    mins = swap_uint32_endian(dir->mins);
    ticks = swap_uint32_endian(dir->ticks);
    protect = swap_uint32_endian(dir->protect);
    comment_block = swap_uint32_endian(dir->comment_block);
    if (comment_block != 0) {
        vector_push_distinct(&entries->used_blocks, comment_block);
    }
    date_fields = &dir->days;

    if (debug) {
        printf("DirHeader block found: sector: %d, dirname: %s\n", sector, dirname);
    }

    get_parent_dir_path(adf, sector, path, 0);

    // FIX: do not continue prematurely, we need to store blocks used by directory in DirectoryEntries used_blocks,
    // to allow accurate determining of orphans
    if (path_matcher != NULL && !search_pattern_matches(path_matcher, path)) {
        free(dir);
        return;
    }

    if (all_headers != NULL) {
        is_deleted = adf_is_header_key_deleted(adf, all_headers, header_key);
    }

    if (!is_deleted || (is_deleted && dir_flags->show_deleted)) {
        DirectoryEntry entry = {0};
        quote_if_space(dirname);
        strncpy(entry.filename, dirname, sizeof(entry.filename) - 1);
        entry.filename[sizeof(entry.filename) - 1] = '\0';
        entry.byte_size = 0;
        entry.header_key = header_key;
        entry.parent = parent;
        entry.first_data = 0;
        entry.hash_chain = hash_chain;
        entry.crc32 = 0;
        entry.entropy = 0;
        entry.is_dir = 1;
        entry.sector = sector;
        entry.is_deleted = is_deleted;
        strcpy(entry.comment, comment);
        strcpy(entry.path, path);
        entry.amiga_days = days;
        entry.amiga_mins = mins;
        entry.amiga_ticks = ticks;
        entry.amiga_protection = protect;

        if (dir_flags->show_date) {
            // date
            datetime_to_string(date_fields[0], date_fields[1], date_fields[2], entry.date);
        }

        if (dir_flags->show_flags) {
            // Protection flags
            protection_flags_to_string(dir->protect, entry.protection);
        }

        vector_init(&entry.data_blocks);
        vector_init(&entry.extension_blocks);

        DirectoryEntries_add(entries, &entry);
    }

    free(dir);
}

static void adf_get_dir_process_link_header(const ADF_File* adf, uint32_t sector, const SearchPattern* path_matcher,
                                            DirectoryEntries* entries, vector_t* all_headers, DirFlags* dir_flags) {
    DirectoryEntry entry = {0};
    uint8_t*       buffer = NULL;
    uint32_t       buffer_length = 0;
    int            collect_data = dir_flags->show_sectors || dir_flags->show_orphans || dir_flags->show_crc ||
                       dir_flags->show_id || dir_flags->show_entropy || dir_flags->show_version;

    if (adf_populate_link_entry(adf, sector, collect_data, &entry) != FN_OK) {
        return;
    }
    if (all_headers != NULL) {
        entry.is_deleted = adf_is_header_key_deleted(adf, all_headers, sector);
    }
    if ((entry.is_deleted && !dir_flags->show_deleted) ||
        (path_matcher != NULL && !search_pattern_matches(path_matcher, entry.path))) {
        vector_cleanup(&entry.data_blocks);
        vector_cleanup(&entry.extension_blocks);
        return;
    }

    if (!entry.is_dir && (dir_flags->show_crc || dir_flags->show_id || dir_flags->show_entropy || dir_flags->show_version) &&
        adf_extract_file_from_fileheader_to_buffer_dt(adf, adf_entry_target_sector(&entry), &buffer, &buffer_length, 1, 0) == FN_OK) {
        mem_buffer_t file_buffer = mem_buffer_borrow(buffer, buffer_length);
        if (dir_flags->show_crc || dir_flags->show_id) {
            entry.crc32 = calculate_crc32(file_buffer);
        }
        if (dir_flags->show_entropy) {
            entry.entropy = calculate_entropy(file_buffer);
        }
        if (dir_flags->show_version) {
            amiga_version_info_t version;
            if (find_amiga_version(&file_buffer, &version)) {
                snprintf(entry.version, sizeof(entry.version), "%s %s%s%s%s",
                         version.name, version.version,
                         version.date[0] ? " (" : "",
                         version.date,
                         version.date[0] ? ")" : "");
            }
        }
    }
    if (buffer != NULL) {
        free(buffer);
    }
    DirectoryEntries_add(entries, &entry);
}

static int adf_get_dir_with_matcher(const ADF_File* adf, const SearchPattern* path_matcher, DirectoryEntries* entries, FileOrphans* orphans, SectorOrphans* orphan_sectors, DirFlags* dir_flags) {
    vector_t* all_headers = malloc(sizeof(vector_t));
    vector_init(all_headers);

    adf_collect_header_keys_dt(adf, all_headers);
    adf_collect_active_blocks(adf, all_headers, entries);

    for (uint32_t sector = 0; sector < adf->num_sectors; ++sector) {
        if (sector < 2) {
            continue;
        }

        if (debug) {
            printf("Scanning sector %d...\n", sector);
        }

        int sector_type = adf_categorize_sector(adf, sector);

        if (sector_type == SECTOR_IS_FILE_HEADER) {
            adf_get_dir_process_file_header(adf, sector, path_matcher, entries, all_headers, dir_flags);
        } else if (sector_type == SECTOR_IS_DIR_HEADER) {
            adf_get_dir_process_dir_header(adf, sector, path_matcher, entries, all_headers, dir_flags);
        } else if (sector_type == SECTOR_IS_DIR_HARDLINK || sector_type == SECTOR_IS_FILE_HARDLINK ||
                   sector_type == SECTOR_IS_SOFTLINK) {
            adf_get_dir_process_link_header(adf, sector, path_matcher, entries, all_headers, dir_flags);
        }

        if (debug) {
            printf("Sector %d processed, type: %d\n", sector, sector_type);
        }
    }

    if (dir_flags->show_orphans) {
        // handle orphaned files/blocks

        struct_vector_t orphan_data_blocks;
        struct_vector_init(&orphan_data_blocks, sizeof(OrphanOFSDataBlock));

        for (uint32_t sector = 0; sector < adf->num_sectors; ++sector) {
            if (debug) {
                printf("Sector %d...\n", sector);
            }
            if (sector < 2) {
                continue;
            }

            if (DirectoryEntries_has_hash(entries, sector)) {
                continue;
            }
            int sector_type = adf_categorize_sector_nondos_entries(adf, sector, entries);
            if (debug) {
                printf("Sector type: %d...\n", sector_type);
            }
            if (sector_type == SECTOR_IS_BAM || sector_type == SECTOR_IS_ROOTBLOCK) {
                continue;
            }
            if (sector_type == SECTOR_IS_OFS_DATA) {
                if (debug) {
                    printf("Sector %d - OFS Data Block\n", sector);
                }

                DataBlockOFS*      data_block = (DataBlockOFS*)(adf->data + sector * SECTOR_SIZE);
                OrphanOFSDataBlock orphan_data_block;

                orphan_data_block.sector = sector;
                orphan_data_block.header_key = swap_uint32_endian(data_block->header_key);
                orphan_data_block.data_size = swap_uint32_endian(data_block->data_size);
                orphan_data_block.next_data = swap_uint32_endian(data_block->next_data);
                orphan_data_block.seq_num = swap_uint32_endian(data_block->seq_num);

                if (
                    adf_is_sector_num_valid(adf, orphan_data_block.header_key, 2) &&
                    adf_is_seq_num_valid(adf, orphan_data_block.seq_num) &&
                    adf_is_next_data_sector_valid(adf, orphan_data_block.next_data) &&
                    adf_is_data_size_valid(adf, orphan_data_block.data_size)) {
                    struct_vector_push(&orphan_data_blocks, &orphan_data_block);
                }

                // } else if (sector_type == SECTOR_IS_FFS_DATA) {
            } else if (!adf_is_sector_empty_by_type(sector_type)) {
                if (adf->bitmap_block) {
                    bool is_sector_free = adf_is_block_free_in_bitmap(adf->bitmap_block, sector);
                    if (debug) {
                        printf("Sector %d - not used in directory entries, not OFS Data Block, %s in BAM\n", sector, is_sector_free ? "not used" : "USED(!)");
                    }
                }
                SectorOrphan sec = {
                  .sector = sector,
                  .type = sector_type};
                SectorOrphans_add(orphan_sectors, &sec);
            }
        }

        // if (show_verbose_messages) {
        //     printf("Grouping orphaned files...\n");
        // }

        // Group DataBlocks by header_key
        for (size_t i = 0; i < orphan_data_blocks.size; ++i) {
            OrphanOFSDataBlock* odb = (OrphanOFSDataBlock*)orphan_data_blocks.data;
            FileOrphan*         orphan = FileOrphans_find_or_create(orphans, &odb[i]);
            FileOrphan_add_data_block(orphan, &odb[i]);
        }

        // Process each group
        for (size_t i = 0; i < orphans->size; ++i) {
            FileOrphan* orphan = &orphans->file_orphans[i];
            FileOrphan_process(orphan);
        }
        struct_vector_cleanup(&orphan_data_blocks);
    }

    vector_cleanup(all_headers);
    free(all_headers);

    return entries->size;
}

int adf_get_dir(const ADF_File* adf, char* path_match_pattern, DirectoryEntries* entries, FileOrphans* orphans, SectorOrphans* orphan_sectors, DirFlags* dir_flags) {
    SearchPattern        matcher;
    const SearchPattern* path_matcher = NULL;
    if (path_match_pattern) {
        if (!search_pattern_init(&matcher, path_match_pattern, false, false)) return 0;
        path_matcher = &matcher;
    }
    return adf_get_dir_with_matcher(adf, path_matcher, entries, orphans, orphan_sectors, dir_flags);
}

char* get_disk_type_string(const ADF_File* adf) {
    static char disk_type_name[255];  // Allocate space for the disk type string
    disk_type_name[0] = '\0';         // Initialize the string to be empty

    // Check and append 'FFS' or 'OFS'
    if (adf->is_nodos) {
        strcat(disk_type_name, "NoDOS");
    } else {
        strcat(disk_type_name, "AmigaDOS");

        if (adf->is_bootable) {
            strcat(disk_type_name, ", Bootable");
        }

        if (adf->is_ffs) {
            strcat(disk_type_name, ", FFS");
        } else {
            strcat(disk_type_name, ", OFS");
        }

        if (adf->is_intl) {
            strcat(disk_type_name, ", International Mode");
        }

        if (adf->is_dirc) {
            strcat(disk_type_name, ", Directory Cache");
        }

        if (adf->is_lnfs) {
            strcat(disk_type_name, ", Long Name");
        }
    }
    if (adf->is_hd) {
        strcat(disk_type_name, ", HD");
    }

    return disk_type_name;
}

uint32_t get_max_path_length(DirectoryEntries entries[], uint32_t min) {
    uint32_t max = min;
    for (size_t i = 0; i < entries->size; i++) {
        if (strlen(entries->array[i].path) > max) {
            max = strlen(entries->array[i].path);
        }
    }
    return max;
}

uint32_t get_max_comment_length(DirectoryEntries entries[], uint32_t min) {
    uint32_t max = min;
    for (size_t i = 0; i < entries->size; i++) {
        if (strlen(entries->array[i].comment) > max) {
            max = strlen(entries->array[i].comment);
        }
    }
    return max;
}

static uint32_t get_max_version_length(DirectoryEntries entries[], uint32_t min) {
    uint32_t max = min;
    for (size_t i = 0; i < entries->size; i++) {
        if (strlen(entries->array[i].version) > max) {
            max = strlen(entries->array[i].version);
        }
    }
    return max;
}

static void print_name_with_padding(const char* name, uint32_t width) {
    size_t name_length = strlen_printable(name);

    printf("%s", name);
    if (name_length < width) {
        printf("%*s", (int)(width - name_length), "");
    }
}

char* get_name_for_dir(DirectoryEntry* entry);

uint32_t get_max_name_length(DirectoryEntries entries[], uint32_t min) {
    uint32_t max = min;
    for (size_t i = 0; i < entries->size; i++) {
        char*  name = get_name_for_dir(&entries->array[i]);
        size_t name_length = strlen_printable(name);

        if (name_length > max) {
            max = (uint32_t)name_length;
        }
    }
    return max;
}

char* get_name_for_dir(DirectoryEntry* entry) {
    static char name[MAX_PATH_LENGTH * 2 + 8];
    char        name_safe[MAX_PATH_LENGTH + 1];

    // Reset static buffer
    name[0] = '\0';
    name_safe[0] = '\0';

    // Use strcpy for first assignment, then validate length
    if (strlen(entry->filename) > MAX_PATH_LENGTH) {
        return NULL;  // or handle error appropriately
    }
    strcpy(name_safe, entry->filename);

    // Build directory nesting with bounds checking
    int    dir_level = count_char(entry->path, '/');
    size_t current_len = 0;

    while (dir_level-- && (current_len + strlen(DIR_NEST)) < MAX_PATH_LENGTH - 1) {
        strcat(name, DIR_NEST);
        current_len += strlen(DIR_NEST);
    }

    if (entry->is_deleted && !color &&
        (current_len + strlen(MARK_DELETED)) < MAX_PATH_LENGTH - 1) {
        strcat(name, MARK_DELETED);
        current_len += strlen(MARK_DELETED);
    }

    make_name_safe_to_display(name_safe);

    if (current_len < sizeof(name) - 1) {
        snprintf(name + current_len, sizeof(name) - current_len, "%s%s%s",
                 name_safe,
                 adf_entry_is_link(entry) && entry->link_target[0] != '\0' ? " -> " : "",
                 adf_entry_is_link(entry) ? entry->link_target : "");
    }

    return name;
}

bool has_deleted_entries(DirectoryEntries* entries) {
    for (size_t i = 0; i < entries->size; i++) {
        if (entries->array[i].is_deleted) {
            return true;
        }
    }
    return false;
}

static int adf_get_dir_light_with_matcher(const ADF_File* adf, const SearchPattern* path_matcher, DirectoryEntries* entries, DirFlags* dir_flags);

static void adf_print_dir_unified_with_matcher(const ADF_File* adf, const SearchPattern* path_matcher, DirFlags* dir_flags, PrintDirOptions* dir_options, bool use_light_mode) {
    char             disklabel[MAX_NAME_LENGTH + 3] = {0};
    char             previousdisklabel[MAX_NAME_LENGTH + 3] = {0};
    char             parent_path[MAX_PATH_LENGTH] = {0};
    int              last_deleted_dir_header = 0;
    DirectoryEntries entries;
    DirectoryEntries_init(&entries);
    FileOrphans orphans;
    FileOrphans_init(&orphans);
    SectorOrphans sector_orphans;
    SectorOrphans_init(&sector_orphans);

    if (adf->is_nodos || adf->rootblock_sector == -1) {
        printf("Non-DOS Disk. No directory.\n");
        goto cleanup;
    }

    int entries_count;
    if (use_light_mode) {
        entries_count = adf_get_dir_light_with_matcher(adf, path_matcher, &entries, dir_flags);
    } else {
        entries_count = adf_get_dir_with_matcher(adf, path_matcher, &entries, &orphans, &sector_orphans, dir_flags);
    }

    // if (show_verbose_messages) {
    //     if (use_light_mode) {
    //         printf("Results for dir: entries %d\n", entries.size);
    //     } else {
    //         printf("Results for dir: entries %d, orphan files %d, orphan sectors %d\n", entries.size, orphans.size, sector_orphans.size);
    //     }
    // }

    if (quiet) {
        goto cleanup;
    }

    if (dir_options->show_only_deleted && (entries.size == 0 || !has_deleted_entries(&entries))) {
        if (!dir_options->hide_empty_sections) {
            print_header("Deleted entries", C_HEADER, NULL, HDR_STYLE_DOUBLE);
            printf("No deleted entries found.\n");
        }
        goto cleanup;
    } else if (dir_options->show_only_orphans) {
        goto orphans;
    } else if (entries.size == 0) {
        printf(path_matcher ? "No entries matched the path filter.\n" : "Directory empty.\n");
        goto cleanup;
    }

    qsort(entries.array, entries.size, sizeof(DirectoryEntry), compare_filenames);

    if (!dir_options->show_only_orphans) {
        if (dir_options->show_disk_info) {
            DiskLabels disk_labels = adf_get_disk_labels(adf, 1);

            // Disk Header
            size_t label_len = 15;
            print_field_label("Disk Label");
            print_field_string(get_pl_string(disk_labels.label), MAX_NAME_LENGTH, C_FIL, SD_NL);
            if (strlen(disk_labels.old_label) > 0) {
                print_field_label("Prev Disk Label");
                print_field_string(get_pl_string(disk_labels.old_label), MAX_NAME_LENGTH, C_FIL, SD_NL);
            }
            print_field_label("Disk Type");
            print_field_string(get_disk_type_string(adf), FIELD_LEN, C_DEF, SD_NL);
            print_field_label("BAM at");
            print_field_number(adf->bitmap_sector, FIELD_LEN, C_SEC, SD_NL);

            vector_t bootblock_sectors;
            vector_init(&bootblock_sectors);
            adf_get_bootblock_sectors(adf, &bootblock_sectors);
            if (bootblock_sectors.size > 0) {
                print_field_label("Bootblock data");
                print_ranges(bootblock_sectors.data, bootblock_sectors.size);
                printf("\n");
            }
            vector_cleanup(&bootblock_sectors);

            puts("");
        }

        if (dir_options->show_only_deleted) {
            print_header("Deleted entries", C_HEADER, NULL, HDR_STYLE_DOUBLE);
        }

        uint32_t max_path_length = 0;
        uint32_t max_version_length = 0;
        uint32_t max_comment_length = 0;
        uint32_t max_id_length = (uint32_t)__max(2, strlen(MARK_NA_LONG));
        uint32_t max_name_length = get_max_name_length(&entries, 4);
        size_t   table_width = max_name_length;

        if (dir_flags->show_path) {
            max_path_length = get_max_path_length(&entries, 4);
        }
        /* An all-empty comment column is pure padding, so drop it for this
         * listing (unless explicitly requested) without touching the caller's
         * flags. */
        int show_comment = dir_flags->show_comment &&
                           (dir_flags->keep_empty_comment || get_max_comment_length(&entries, 0) > 0);
        if (show_comment) {
            max_comment_length = get_max_comment_length(&entries, 7);
        }
        if (dir_flags->show_version) {
            max_version_length = get_max_version_length(&entries, 7);
        }
        if (dir_flags->show_id) {
            for (size_t index = 0; index < entries.size; ++index) {
                const FileIdentification* identification;
                size_t                    length;
                if (entries.array[index].is_dir) continue;
                identification = file_database_lookup(entries.array[index].crc32);
                if (!identification) continue;
                length = strlen(identification->name);
                if (length > max_id_length) max_id_length = (uint32_t)length;
            }
        }

        table_width += 6;  // name

        printf("%s%-*s%s%s%s%-*s",
               C_DEF, max_name_length, "name", C_UN, DIR_SEPARATOR, C_RST,
               6, "size");

        // Directory Header
        if (dir_flags->show_flags) {
            printf("%s%s%s%-8s", C_UN, DIR_SEPARATOR, C_RST, "flags");
            table_width += strlen(DIR_SEPARATOR) + 8;
        }
        if (dir_flags->show_date) {
            printf("%s%s%s%-*s", C_UN, DIR_SEPARATOR, C_RST, DIR_DATE_LENGTH, "date");
            table_width += strlen(DIR_SEPARATOR) + DIR_DATE_LENGTH;
        }
        if (dir_flags->show_crc) {
            printf("%s%s%s%-8s", C_UN, DIR_SEPARATOR, C_RST, "crc32");
            table_width += strlen(DIR_SEPARATOR) + 8;
        }
        if (dir_flags->show_id) {
            printf("%s%s%s%-*s", C_UN, DIR_SEPARATOR, C_RST, max_id_length, "id");
            table_width += strlen(DIR_SEPARATOR) + max_id_length;
        }
        if (dir_flags->show_entropy) {
            printf("%s%s%s%4s", C_UN, DIR_SEPARATOR, C_RST, "ent");
            table_width += strlen(DIR_SEPARATOR) + 4;
        }
        if (dir_flags->show_header) {
            printf("%s%s%s%4s", C_UN, DIR_SEPARATOR, C_RST, "hdr");
            table_width += strlen(DIR_SEPARATOR) + 4;
        }
        if (dir_flags->show_parent) {
            printf("%s%s%s%4s", C_UN, DIR_SEPARATOR, C_RST, "prnt");
            table_width += strlen(DIR_SEPARATOR) + 4;
        }
        if (dir_flags->show_chain) {
            printf("%s%s%s%4s", C_UN, DIR_SEPARATOR, C_RST, "chn");
            table_width += strlen(DIR_SEPARATOR) + 4;
        }
        if (dir_flags->show_first_data) {
            printf("%s%s%s%4s", C_UN, DIR_SEPARATOR, C_RST, "1st");
            table_width += strlen(DIR_SEPARATOR) + 4;
        }
        if (dir_flags->show_path) {
            printf("%s%s%s%-*s", C_UN, DIR_SEPARATOR, C_RST, max_path_length, "path");
            table_width += strlen(DIR_SEPARATOR) + 8;
        }
        if (dir_flags->show_version) {
            printf("%s%s%s%-*s", C_UN, DIR_SEPARATOR, C_RST, max_version_length, "version");
            table_width += strlen(DIR_SEPARATOR) + max_version_length;
        }
        if (dir_flags->show_integrity) {
            printf("%s%s%s%-15s", C_UN, DIR_SEPARATOR, C_RST, "integrity");
            table_width += strlen(DIR_SEPARATOR) + 15;
        }
        if (show_comment) {
            printf("%s%s%s%-*s", C_UN, DIR_SEPARATOR, C_RST, max_comment_length, "comment");
            table_width += strlen(DIR_SEPARATOR) + max_comment_length;
        }
        if (dir_flags->show_deleted) {
            printf("%s%s%s%3s", C_UN, DIR_SEPARATOR, C_RST, "undo");
            table_width += strlen(DIR_SEPARATOR) + 3;
        }
        if (dir_flags->show_sectors) {
            printf("%s%s%s%s", C_UN, DIR_SEPARATOR, C_RST, "sectors");
            table_width += strlen(DIR_SEPARATOR) + 7;
        }
        printf("%s\n", C_RST);

        // header/body separator
        // name - max_name_length
        // size - 6
        printf("%s%.*s%s%.*s", C_UN, max_name_length, MARK_TABLE_LINE, ROW_SEPARATOR, 6, MARK_TABLE_LINE);
        if (dir_flags->show_flags) {
            printf("%s%.*s", ROW_SEPARATOR, 8, MARK_TABLE_LINE);
        }
        if (dir_flags->show_date) {
            printf("%s%.*s", ROW_SEPARATOR, DIR_DATE_LENGTH, MARK_TABLE_LINE);
        }
        if (dir_flags->show_crc) {
            printf("%s%.*s", ROW_SEPARATOR, 8, MARK_TABLE_LINE);
        }
        if (dir_flags->show_id) {
            printf("%s%.*s", ROW_SEPARATOR, max_id_length, MARK_TABLE_LINE);
        }
        if (dir_flags->show_entropy) {
            printf("%s%.*s", ROW_SEPARATOR, 4, MARK_TABLE_LINE);
        }
        if (dir_flags->show_header) {
            printf("%s%.*s", ROW_SEPARATOR, 4, MARK_TABLE_LINE);
        }
        if (dir_flags->show_parent) {
            printf("%s%.*s", ROW_SEPARATOR, 4, MARK_TABLE_LINE);
        }
        if (dir_flags->show_chain) {
            printf("%s%.*s", ROW_SEPARATOR, 4, MARK_TABLE_LINE);
        }
        if (dir_flags->show_first_data) {
            printf("%s%.*s", ROW_SEPARATOR, 4, MARK_TABLE_LINE);
        }
        if (dir_flags->show_path) {
            printf("%s%.*s", ROW_SEPARATOR, max_path_length, MARK_TABLE_LINE);
        }
        if (dir_flags->show_version) {
            printf("%s%.*s", ROW_SEPARATOR, max_version_length, MARK_TABLE_LINE);
        }
        if (dir_flags->show_integrity) {
            printf("%s%.*s", ROW_SEPARATOR, 15, MARK_TABLE_LINE);
        }
        if (show_comment) {
            printf("%s%.*s", ROW_SEPARATOR, max_comment_length, MARK_TABLE_LINE);
        }
        if (dir_flags->show_deleted) {
            printf("%s%.*s", ROW_SEPARATOR, 3, MARK_TABLE_LINE);
        }
        if (dir_flags->show_sectors) {
            printf("%s%.*s", ROW_SEPARATOR, 7, MARK_TABLE_LINE);
        }
        printf("%s\n", C_RST);

        for (int i = 0; i < entries_count; i++) {
            if (dir_options->show_only_deleted && !entries.array[i].is_deleted) {
                continue;
            }
            if (!dir_flags->show_deleted && entries.array[i].is_deleted) {
                continue;
            }

            const char* filename_color = dir_flags->show_deleted && entries.array[i].is_deleted
                                             ? C_DEL
                                         : adf_entry_is_link(&entries.array[i])
                                             ? C_LINK
                                         : entries.array[i].is_dir
                                             ? C_DIR
                                             : C_FIL;

            // Only show deleted directory headers in full mode (not light mode)
            if (!use_light_mode && entries.array[i].is_deleted && last_deleted_dir_header != entries.array[i].parent) {
                last_deleted_dir_header = entries.array[i].parent;
                if (dir_options->show_deleted_parents && entries.array[i].parent != adf->rootblock_sector) {
                    DirectoryEntry* parent_entry = NULL;
                    char            parent_name[MAX_PATH_LENGTH] = {0};

                    for (size_t parent_index = 0; parent_index < entries.size; ++parent_index) {
                        if (entries.array[parent_index].is_dir &&
                            entries.array[parent_index].header_key == entries.array[i].parent) {
                            parent_entry = &entries.array[parent_index];
                            break;
                        }
                    }

                    if (parent_entry != NULL) {
                        strcpy(parent_name, get_name_for_dir(parent_entry));
                    } else {
                        get_full_path(adf, entries.array[i].parent, parent_name);
                    }

                    const char* parent_color = parent_entry != NULL && parent_entry->is_deleted ? C_DEL : C_DIR;
                    if (!color) {
                        print_name_with_padding(parent_name, max_name_length);
                    } else {
                        printf("%s", parent_color);
                        print_name_with_padding(parent_name, max_name_length);
                        printf("%s", C_RST);
                    }
                    printf("%s%s%s", C_UN, DIR_SEPARATOR, C_RST);
                    printf("%s%6s%s", C_DIR, MARK_DIR, C_RST);
                    printf("\n");
                } else if (!dir_options->show_deleted_parents) {
                    snprintf(parent_path, MAX_PATH_LENGTH, "%s@%d*", MARK_DELETED_DIR, entries.array[i].parent);
                    if (match(entries.array[i].path, parent_path)) {
                        snprintf(parent_path, MAX_PATH_LENGTH, "%s@%d", MARK_DELETED_DIR, entries.array[i].parent);
                        printf("%s%-*s%s", C_DEL, max_name_length, parent_path, C_RST);
                        printf("%s%s%s", C_UN, DIR_SEPARATOR, C_RST);
                        printf("%s%6s%s", C_DIR, MARK_DIR, C_RST);
                        printf("\n");
                    }
                }
            }

            char* name = get_name_for_dir(&entries.array[i]);
            if (!color) {
                print_name_with_padding(name, max_name_length);
            } else {
                printf("%s", filename_color);
                print_name_with_padding(name, max_name_length);
                printf("%s", C_RST);
            }

            printf("%s%s%s", C_UN, DIR_SEPARATOR, C_RST);

            if (entries.array[i].is_dir) {
                printf("%s%6s%s", C_DIR, MARK_DIR, C_RST);
            } else {
                printf("%6d", entries.array[i].byte_size);
            }

            if (dir_flags->show_flags) {
                printf("%s%s%s%8s", C_UN, DIR_SEPARATOR, C_RST, entries.array[i].protection);
            }
            if (dir_flags->show_date) {
                /* entry.date keeps the full "dd.mm.yyyy hh:mm:ss.tt"; the
                 * listing only shows up to the minutes. */
                bool date_is_valid = strncmp(entries.array[i].date, INVALID_DATE, strlen(INVALID_DATE)) != 0;
                printf("%s%s%s%*.*s", C_UN, DIR_SEPARATOR, C_RST,
                       DIR_DATE_LENGTH, DIR_DATE_LENGTH,
                       date_is_valid ? entries.array[i].date : DIR_INVALID_DATE);
            }
            if (dir_flags->show_crc) {
                printf("%s%s%s", C_UN, DIR_SEPARATOR, C_RST);
                if (entries.array[i].is_dir) {
                    printf("%8s", MARK_NA_LONG);
                } else {
                    printf("%08lx", entries.array[i].crc32);
                }
            }
            if (dir_flags->show_id) {
                const FileIdentification* identification = entries.array[i].is_dir
                                                               ? NULL
                                                               : file_database_lookup(entries.array[i].crc32);
                printf("%s%s%s%-*s", C_UN, DIR_SEPARATOR, C_RST, max_id_length,
                       entries.array[i].is_dir ? MARK_NA_LONG
                       : identification        ? identification->name
                                               : MARK_NA_LONG);
            }
            if (dir_flags->show_entropy) {
                printf("%s%s%s", C_UN, DIR_SEPARATOR, C_RST);
                if (entries.array[i].is_dir) {
                    printf("%4s", MARK_NA_WORD);
                } else {
                    printf("%1.2lf", entries.array[i].entropy);
                }
            }

            if (dir_flags->show_header) {
                printf("%s%s%s%s%4d%s", C_UN, DIR_SEPARATOR, C_RST, C_SEC, entries.array[i].header_key, C_RST);
            }
            if (dir_flags->show_parent) {
                printf("%s%s%s%s%4d%s", C_UN, DIR_SEPARATOR, C_RST, C_SEC, entries.array[i].parent, C_RST);
            }
            if (dir_flags->show_chain) {
                printf("%s%s%s%s%4d%s", C_UN, DIR_SEPARATOR, C_RST, C_SEC, entries.array[i].hash_chain, C_RST);
            }
            if (dir_flags->show_first_data) {
                printf("%s%s%s", C_UN, DIR_SEPARATOR, C_RST);
                if (entries.array[i].is_dir) {
                    printf("%4s", MARK_NA_WORD);
                } else {
                    printf("%s%4d%s", C_SEC, entries.array[i].first_data, C_RST);
                }
            }
            if (dir_flags->show_path) {
                printf("%s%s%s%s%-*s%s", C_UN, DIR_SEPARATOR, C_RST, filename_color, max_path_length, entries.array[i].path, C_RST);
            }
            if (dir_flags->show_version) {
                printf("%s%s%s%-*s", C_UN, DIR_SEPARATOR, C_RST, max_version_length,
                       entries.array[i].is_dir ? MARK_NA_LONG : entries.array[i].version);
            }
            /* The integrity column sits before the comment, but the undo column
             * after it, so validate once here and keep the result until both
             * have been printed. */
            AdfEntryIntegrity integrity;
            bool              integrity_needed = dir_flags->show_integrity || dir_flags->show_deleted;
            if (integrity_needed) {
                adf_validate_directory_entry_integrity(adf, &entries.array[i], &integrity);
            }
            if (dir_flags->show_integrity) {
                char status[32] = {0};
                bool entry_is_ok = integrity.file_or_dir_header && integrity.parent && integrity.date &&
                                   integrity.file_extension && integrity.blocks && integrity.bam;
                if (entry_is_ok) {
                    strcpy(status, "OK");
                } else {
                    snprintf(status, sizeof(status), "%s%s%s%s%s",
                             integrity.file_or_dir_header ? "" : "HDR ",
                             integrity.parent ? "" : "PARENT ",
                             integrity.date ? "" : "DATE ",
                             integrity.file_extension ? "" : "EXT ",
                             integrity.blocks ? "" : "BLK ",
                             integrity.bam ? "" : "BAM");
                }
                printf("%s%s%s%s%-15s%s", C_UN, DIR_SEPARATOR, C_RST,
                       entry_is_ok ? C_GOOD : C_BAD, status, C_RST);
            }
            if (show_comment) {
                printf("%s%s%s%-*s", C_UN, DIR_SEPARATOR, C_RST, max_comment_length, entries.array[i].comment);
            }
            if (dir_flags->show_deleted) {
                if (entries.array[i].is_deleted) {
                    bool can_undelete = adf_entry_can_be_undeleted(&entries.array[i], &integrity);
                    bool can_relocate = adf_entry_can_be_relocated(&entries.array[i], &integrity);
                    printf("%s%s%s%s%3s%s", C_UN, DIR_SEPARATOR, C_RST,
                           can_undelete || can_relocate ? C_GOOD : C_BAD,
                           can_undelete || can_relocate ? "YES" : "NO", C_RST);
                } else {
                    printf("%s%s%s%3s", C_UN, DIR_SEPARATOR, C_RST, MARK_NA_WORD);
                }
            }
            if (integrity_needed) {
                adf_entry_integrity_cleanup(&integrity);
            }
            if (dir_flags->show_sectors) {
                printf("%s%s%s", C_UN, DIR_SEPARATOR, C_RST);
                if (entries.array[i].extension_blocks.size > 0) {
                    printf("EXT: ");

                    if (dir_options->show_ranges) {
                        printf("%s", C_SEC);
                        print_ranges(entries.array[i].extension_blocks.data, entries.array[i].extension_blocks.size);
                        printf("%s", C_RST);
                    } else {
                        for (size_t d = 0; d < entries.array[i].extension_blocks.size; d++) {
                            if (d > 0) {
                                printf(",");
                            }
                            printf("%s%d%s", C_SEC, entries.array[i].extension_blocks.data[d], C_RST);
                        }
                    }

                    printf("%s%s%s", C_UN, DIR_SEPARATOR, C_RST);
                }

                if (dir_options->show_ranges) {
                    printf("%s", C_SEC);
                    print_ranges(entries.array[i].data_blocks.data, entries.array[i].data_blocks.size);
                    printf("%s", C_RST);
                } else {
                    for (size_t d = 0; d < entries.array[i].data_blocks.size; d++) {
                        if (d > 0) {
                            printf(",");
                        }
                        printf("%s%d%s", C_SEC, entries.array[i].data_blocks.data[d], C_RST);
                    }
                }
            }
            printf("\n");
        }
    }

orphans:

    // Only show orphans in full mode (not light mode)
    if (!use_light_mode && dir_flags->show_orphans && !dir_options->show_only_deleted) {
        bool show_file_orphans = !dir_options->hide_empty_sections || orphans.size > 0;
        bool show_sector_orphans = !dir_options->hide_empty_sections || sector_orphans.size > 0;

        if (!show_file_orphans && !show_sector_orphans) {
            goto cleanup;
        }

        // orphaned files
        print_header("Orphans", C_HEADER, NULL, HDR_STYLE_DOUBLE);

        if (show_file_orphans) {
            print_header("File Orphans", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
            if (orphans.size == 0 && sector_orphans.size == 0) {
                printf("No orphan entries found.\n");
            }

            for (size_t i = 0; i < orphans.size; ++i) {
                FileOrphan* orphan = &orphans.file_orphans[i];
                if (show_verbose_messages) {
                    printf("\n");
                }
                printf("FILE: Lost %sFile Header%s @ %s%u%s (%s$%hx%s), orphaned blocks %s%u%s (of %s%s%u%s), estimated file size %s%s%zu%s\n",
                       C_BLK,
                       C_RST,
                       C_SEC,
                       orphan->header_key,
                       C_RST,
                       C_SEC,
                       orphan->header_key,
                       C_RST,
                       C_FIL,
                       orphan->size,
                       C_RST,
                       C_FIL,
                       orphan->is_exact ? "" : "+",
                       orphan->max_seq,
                       C_RST,
                       C_LBL_C,
                       orphan->is_exact ? "" : "+",
                       (size_t)orphan->file_size,
                       C_RST);
                if (show_verbose_messages) {
                    for (size_t j = 0; j < orphan->size; ++j) {
                        bool is_sector_free = adf->bitmap_block && adf_is_block_free_in_bitmap(adf->bitmap_block, orphan->data_blocks[j].sector);
                        printf("  - Sector %s%4d%s, sequence %s%3d%s, data size %s%3d%s, next data sector %s%4d%s, %s%s%s in BAM\n",
                               C_SEC,
                               orphan->data_blocks[j].sector,
                               C_RST,
                               C_FIL,
                               orphan->data_blocks[j].seq_num,
                               C_RST,
                               C_LBL_C,
                               orphan->data_blocks[j].data_size,
                               C_RST,
                               C_SEC,
                               orphan->data_blocks[j].next_data,
                               C_RST,
                               is_sector_free ? C_GOOD : C_BAD,
                               adf->bitmap_block ? (is_sector_free ? "unused" : "USED") : "unknown",
                               C_RST

                        );
                    }
                }
            }
        }

        if (show_sector_orphans) {
            print_header("Sector Orphans", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);

            // orphaned non-data sectors
            if (sector_orphans.size > 0) {
                printf("Orphaned non-empty non-OFS-data sectors:\n");
            } else {
                printf("No orphan sectors found.\n");
            }
            for (size_t i = 0; i < sector_orphans.size; ++i) {
                SectorOrphan* orphan = &sector_orphans.sectors[i];
                bool          is_sector_free = adf->bitmap_block && adf_is_block_free_in_bitmap(adf->bitmap_block, orphan->sector);
                printf("  - Sector %s%4d%s, %s%s%s, %s%s%s in BAM\n",
                       C_SEC,
                       orphan->sector,
                       C_RST,
                       C_BLK,
                       get_sector_category_name(orphan->type),
                       C_RST,
                       is_sector_free ? C_GOOD : C_BAD,
                       adf->bitmap_block ? (is_sector_free ? "unused" : "USED") : "unknown",
                       C_RST);
            }
        }
    }

cleanup:
    DirectoryEntries_free(&entries);
    FileOrphans_free(&orphans);
    SectorOrphans_free(&sector_orphans);
}

void adf_print_dir(const ADF_File* adf, char* search_filename_pattern, DirFlags* dir_flags, PrintDirOptions* dir_options) {
    SearchPattern        matcher;
    const SearchPattern* path_matcher = NULL;
    if (search_filename_pattern) {
        if (!search_pattern_init(&matcher, search_filename_pattern, false, false)) return;
        path_matcher = &matcher;
    }
    adf_print_dir_unified_with_matcher(adf, path_matcher, dir_flags, dir_options, false);
}

void adf_print_dir_with_matcher(const ADF_File* adf, const SearchPattern* path_matcher, DirFlags* dir_flags, PrintDirOptions* dir_options) {
    adf_print_dir_unified_with_matcher(adf, path_matcher, dir_flags, dir_options, false);
}

void adf_print_dir_light(const ADF_File* adf, char* search_filename_pattern, DirFlags* dir_flags, PrintDirOptions* dir_options) {
    SearchPattern        matcher;
    const SearchPattern* path_matcher = NULL;
    if (search_filename_pattern) {
        if (!search_pattern_init(&matcher, search_filename_pattern, false, false)) return;
        path_matcher = &matcher;
    }
    adf_print_dir_unified_with_matcher(adf, path_matcher, dir_flags, dir_options, true);
}

void adf_print_dir_light_with_matcher(const ADF_File* adf, const SearchPattern* path_matcher, DirFlags* dir_flags, PrintDirOptions* dir_options) {
    adf_print_dir_unified_with_matcher(adf, path_matcher, dir_flags, dir_options, true);
}

int adf_extract_data_sectors_to_buffer_dt(const ADF_File* adf, uint8_t* buffer, vector_t* sectors, uint32_t data_size, uint32_t file_header_sector, int fail_on_error, size_t* bytes_extracted) {
    // what is data_size is wrong ?
    size_t bytes_written = 0;
    *bytes_extracted = 0;
    uint32_t DATA_BLOCK_SIZE = adf->is_ffs ? SECTOR_SIZE : OFS_DATA_SIZE;

    // Write data from sectors to the output file
    for (uint32_t i = 0; i < sectors->size; ++i) {
        uint32_t sector = sectors->data[i];

        if (sector < adf->num_sectors) {
            if (debug) {
                printf("Extracting from sector %d\n", sector);
            }

            int    is_last_block = i + 1 == sectors->size;
            size_t bytes_to_read = DATA_BLOCK_SIZE;

            if (adf->is_ffs) {
                size_t remainder = (data_size % DATA_BLOCK_SIZE);
                bytes_to_read = !is_last_block ? DATA_BLOCK_SIZE : (remainder ? remainder : DATA_BLOCK_SIZE);

                // if data_size is lower than block_data_size it means that data_size was wrong
                if (bytes_written + bytes_to_read > data_size) {
                    if (debug) {
                        log_message(LOG_ERROR, "Sector %d: header specifies file length as %d bytes, but data block has more. Using size from header.\n", sector, data_size);
                    }
                    goto finalize;
                }

                DataBlockFFS* data_block = Block_new_sector(sizeof(DataBlockFFS), adf, sector);
                memcpy(buffer + i * DATA_BLOCK_SIZE, data_block->data, bytes_to_read);
                free(data_block);
            } else {
                DataBlockOFS* data_block = Block_new_sector_verify(sizeof(DataBlockOFS), adf, sector, SECTOR_IS_OFS_DATA);
                if (data_block != NULL) {
                    uint32_t block_data_size = swap_uint32_endian(data_block->data_size);
                    uint32_t block_header_key = swap_uint32_endian(data_block->header_key);
                    uint32_t block_seq = swap_uint32_endian(data_block->seq_num);
                    if (debug) {
                        printf("OFS Data Block data: data_size %d, header_key: %d, seq: %d\n", block_data_size, block_header_key, block_seq);
                    }

                    size_t remainder = (data_size % DATA_BLOCK_SIZE);
                    bytes_to_read = !is_last_block ? DATA_BLOCK_SIZE : (remainder ? remainder : DATA_BLOCK_SIZE);
                    block_data_size = __min(block_data_size, bytes_to_read);
                    if (sector < adf->num_sectors && block_data_size < bytes_to_read && debug) {
                        log_message(LOG_ERROR, "Sector %d: expected data_size as 488 bytes, but block header specifies only %d bytes\n", sector, block_data_size);
                    }
                    if (file_header_sector != block_header_key && debug) {
                        log_message(LOG_ERROR, "Sector %d: data does not belong to expected file (header %d found, %d expected)\n", sector, block_header_key, file_header_sector);
                    }
                    if (i + 1 != block_seq && debug) {
                        log_message(LOG_ERROR, "Sector %d: block sequence (%d) does not match expected order (%d expected)\n", sector, block_seq, i + 1);
                    }
                    // if data_size is lower than block_data_size it means that data_size was wrong
                    if (bytes_written + block_data_size > data_size) {
                        if (debug) {
                            log_message(LOG_ERROR, "Sector %d: header specifies file length as %d bytes, but data block has more. Using size from header.\n", sector, data_size);
                        }
                        free(data_block);
                        goto finalize;
                    }
                    if (debug) {
                        printf("Sector %d: copying %d bytes\n", sector, block_data_size);
                    }
                    memcpy(buffer + i * DATA_BLOCK_SIZE, data_block->data, block_data_size);
                    free(data_block);
                } else if (fail_on_error) {
                    if (debug) {
                        log_message(LOG_ERROR, "Sector %d: invalid data block, aborting extraction\n", sector);
                    }
                    return FN_FAIL;
                } else {
                    if (debug) {
                        log_message(LOG_ERROR, "Sector %d: invalid data block\n", sector);
                    }
                    uint8_t     empty_block[SECTOR_SIZE] = {0};
                    const char* fill_string = "LOST";
                    fill_buffer_with_string(empty_block, SECTOR_SIZE, fill_string);
                    memcpy(buffer + i * DATA_BLOCK_SIZE, empty_block, DATA_BLOCK_SIZE);
                }
            }
            bytes_written += bytes_to_read;
        } else if (debug) {
            log_message(LOG_ERROR, "Sector %u is out of range\n", sector);
        }
    }

finalize:

    *bytes_extracted = bytes_written;

    return FN_OK;
}

int adf_extract_data_sectors_using_seq_num_to_buffer_dt(const ADF_File* adf, uint8_t* buffer, uint32_t buffer_size, vector_t* sectors) {
    for (uint32_t i = 0; i < sectors->size; ++i) {
        uint32_t sector = sectors->data[i];

        if (sector < adf->num_sectors) {
            DataBlockOFS* data_block = Block_new_sector_verify(sizeof(DataBlockOFS), adf, sector, SECTOR_IS_OFS_DATA);
            if (data_block != NULL) {
                uint32_t seq_num = swap_uint32_endian(data_block->seq_num);
                uint32_t block_data_size = swap_uint32_endian(data_block->data_size);

                if (show_verbose_messages) {
                    printf("seq_num: %u, block_data_size: %u\n", seq_num, block_data_size);
                    printf("Sector %d: copying %d bytes of data (sequence %d)\n", sector, block_data_size, seq_num);
                }

                uint64_t offset = ((uint64_t)seq_num - 1) * OFS_DATA_SIZE;
                if (!adf_is_ofs_data_block_size_valid(adf, block_data_size) || !adf_is_seq_num_valid(adf, seq_num) ||
                    offset > buffer_size || block_data_size > buffer_size - offset) {
                    free(data_block);
                    return FN_FAIL;
                }

                memcpy(buffer + (size_t)offset, data_block->data, block_data_size);
                free(data_block);
            }
        } else if (debug) {
            log_message(LOG_ERROR, "Sector %u is out of range\n", sector);
        }
    }

    return FN_OK;
}

int adf_extract_data_sectors_using_next_data_to_buffer_dt(const ADF_File* adf, uint8_t* buffer, vector_t* sectors, uint32_t* data_size) {
    size_t total_size = 0;
    for (uint32_t i = 0; i < sectors->size; ++i) {
        uint32_t sector = sectors->data[i];

        if (sector < adf->num_sectors) {
            DataBlockOFS* data_block = Block_new_sector_verify(sizeof(DataBlockOFS), adf, sector, SECTOR_IS_OFS_DATA);
            if (data_block != NULL) {
                uint32_t seq_num = swap_uint32_endian(data_block->seq_num);
                uint32_t block_data_size = swap_uint32_endian(data_block->data_size);

                if (seq_num != i + 1 && debug) {
                    log_message(LOG_WARNING, "Sector %d: Block sequence number does not match correct order, file could be damaged.\n", sector);
                }

                if (seq_num > sectors->size) {
                    if (debug) {
                        log_message(LOG_ERROR, "Sector %d: Block sequence out of range (got %d, max. blocks %d). Skipping block.\n", sector, seq_num, sectors->size);
                    }
                    continue;
                }

                if (debug) {
                    printf("Sector %d: copying %d bytes of data (sequence %d)\n", sector, block_data_size, seq_num);
                }
                memcpy(&buffer[((seq_num - 1) * OFS_DATA_SIZE)], data_block->data, block_data_size);
                total_size += block_data_size;
                free(data_block);
            }
        } else if (debug) {
            log_message(LOG_ERROR, "Sector %u is out of range\n", sector);
        }
    }

    *data_size = total_size;
    return FN_OK;
}

int adf_extract_file_with_buffer_dt(const ADF_File* adf, char* output_file_path, char* amiga_file_path, int use_seq, int file_header, int start_data_block) {
    vector_t data_blocks;
    vector_init(&data_blocks);
    uint32_t data_size = 0;
    int      result = FN_FAIL;

    // extract
    if (use_seq) {
        if (adf->is_ffs) {
            printf("FFS has no data block header, so extracting via block sequence is not possible. Remove --use-seq parameter.\n");
            goto cleanup;
        }
        if (start_data_block == -1) {
            int file_header_sector = file_header != -1 ? file_header : adf_find_file_header_block(adf, amiga_file_path);
            if (file_header_sector != -1) {
                result = adf_get_data_blocks_from_header_as_seq_dt(adf, file_header_sector, &data_blocks);
            }
        } else {
            result = adf_get_data_blocks_from_ofs_data_blocks_sequence_dt(adf, start_data_block, &data_blocks);
        }

        if (result == FN_OK && data_blocks.size > 0) {
            if (show_verbose_messages) {
                printf("Found %d OFS data block(s) in sequence, starting from block %d\n", data_blocks.size, start_data_block == -1 ? data_blocks.data[0] : start_data_block);
            }
            if (debug) {
                printf("Sectors: [");
                for (uint32_t i = 0; i < data_blocks.size; i++) {
                    if (i > 0) {
                        printf(",");
                    }
                    printf("%zu", data_blocks.data[i]);
                }
                printf("]\n");
            }

            size_t   buffer_size = data_blocks.size * SECTOR_SIZE * sizeof(uint8_t);
            uint8_t* buffer = (uint8_t*)malloc(buffer_size);
            adf_extract_data_sectors_using_next_data_to_buffer_dt(adf, buffer, &data_blocks, &data_size);

            if (pl_enc != NULL) {
                mem_buffer_t extracted = mem_buffer_borrow(buffer, data_size);
                translate_buffer_to_pl(&extracted);
            }

            result = write_data_to_file(output_file_path, mem_buffer_borrow(buffer, data_size));
            if (result == FN_OK && show_messages) {
                printf("File \"%s%s%s\" saved to \"%s%s%s\" (%d bytes).", C_FIL, amiga_file_path, C_RST, C_FIL, output_file_path, C_RST, data_size);
            }

            free(buffer);
        } else {
            log_message(LOG_ERROR, "No data sectors found.\n");
            result = FN_FAIL;
        }
    } else {
        int file_header_sector = file_header != -1 ? file_header : adf_find_file_header_block(adf, amiga_file_path);
        if (file_header_sector != -1 && adf_get_data_blocks_from_header_dt(adf, file_header_sector, &data_blocks, &data_size) == FN_OK) {
            if (show_verbose_messages) {
                printf("Found file header for \"%s\" in sector %d, size: %d, data blocks: %d\n", amiga_file_path, file_header_sector, data_size, data_blocks.size);
            }
            if (debug) {
                printf("Sectors: [");
                for (uint32_t i = 0; i < data_blocks.size; i++) {
                    if (i > 0) {
                        printf(",");
                    }
                    printf("%zu", data_blocks.data[i]);
                }
                printf("]\n");
            }
            // }
            if (data_blocks.size > 0) {
                size_t   buffer_size = data_blocks.size * SECTOR_SIZE * sizeof(uint8_t);
                uint8_t* buffer = (uint8_t*)malloc(buffer_size);
                // uint8_t* buffer = (uint8_t*)malloc(data_size * sizeof(uint8_t));
                size_t bytes_extracted = 0;
                adf_extract_data_sectors_to_buffer_dt(adf, buffer, &data_blocks, data_size, file_header_sector, 0, &bytes_extracted);
                if (bytes_extracted > 0) {
                    if (pl_enc != NULL) {
                        mem_buffer_t extracted = mem_buffer_borrow(buffer, bytes_extracted);
                        translate_buffer_to_pl(&extracted);
                    }
                    result = write_data_to_file(output_file_path, mem_buffer_borrow(buffer, bytes_extracted));
                    if (result == FN_OK && show_messages) {
                        printf("File \"%s%s%s\" saved to \"%s%s%s\" (%d bytes).\n", C_FIL, amiga_file_path, C_RST, C_FIL, output_file_path, C_RST, bytes_extracted);
                    }
                } else {
                    log_message(LOG_ERROR, "Can't extract file %s\n", amiga_file_path);
                }
                free(buffer);
            } else {
                log_message(LOG_ERROR, "No data sectors found.\n");
            }
        } else {
            log_message(LOG_ERROR, "File not found or does not have data blocks!\n");
            result = FN_FAIL;
        }
    }

cleanup:
    vector_cleanup(&data_blocks);
    return result;
}

int adf_extract_file_from_fileheader_to_buffer_dt(const ADF_File* adf, uint32_t file_header_sector, uint8_t** buffer, uint32_t* buffer_length, int fail_on_error, int null_terminate) {
    vector_t data_blocks;
    vector_init(&data_blocks);
    uint32_t data_size = 0;
    int      return_status = FN_OK;

    if (file_header_sector != -1 && adf_get_data_blocks_from_header_dt(adf, file_header_sector, &data_blocks, &data_size) == 0) {
        uint16_t DATA_SIZE = adf->is_ffs ? SECTOR_SIZE : OFS_DATA_SIZE;
        uint32_t data_blocks_calc = (data_size / DATA_SIZE) + (data_size % DATA_SIZE != 0);  // ceil

        if (data_blocks_calc < data_blocks.size) {
            if (debug) {
                log_message(LOG_ERROR, "Wrong file size specified in header, %d bytes (=%d blocks), while there are %d data blocks from header(s)\n", data_size, data_blocks_calc, data_blocks.size);
            }
            return_status = FN_FAIL;
            goto cleanup;
        } else {
            *buffer_length = data_size;
            *buffer = (uint8_t*)calloc((null_terminate ? 1 : 0) + data_size, sizeof(uint8_t));
            size_t bytes_extracted = 0;
            if (adf_extract_data_sectors_to_buffer_dt(adf, *buffer, &data_blocks, data_size, file_header_sector, fail_on_error, &bytes_extracted) == FN_FAIL) {
                if (debug) {
                    log_message(LOG_ERROR, "Reading data blocks from list to buffer!\n");
                }
                return_status = FN_FAIL;
                free(*buffer);
                *buffer = NULL;
                *buffer_length = 0;
                goto cleanup;
            }
            if (null_terminate) {
                // Handle null termination
                (*buffer)[bytes_extracted] = '\0';  // null-terminate if requested
            }
        }
    } else {
        if (debug) {
            log_message(LOG_ERROR, "Getting data blocks from file header failed!\n");
        }
        return_status = FN_FAIL;
        goto cleanup;
    }

cleanup:
    vector_cleanup(&data_blocks);
    return return_status;
}

static int adf_get_header_name_parent(const ADF_File* adf, uint32_t sector, char* name, size_t name_size, uint32_t* parent) {
    int sector_type = adf_categorize_sector(adf, sector);

    if (name == NULL || name_size == 0 || parent == NULL) {
        return FN_FAIL;
    }

    if (sector_type == SECTOR_IS_FILE_HEADER) {
        FileHeaderBlockN* header = FileHeaderBlock_new(adf, sector);
        if (header == NULL) {
            return FN_FAIL;
        }
        strncpy(name, header->filename, name_size - 1);
        name[name_size - 1] = '\0';
        *parent = swap_uint32_endian(header->parent);
        free(header);
        return FN_OK;
    }

    if (sector_type == SECTOR_IS_DIR_HEADER) {
        DirectoryHeaderBlockN* header = DirectoryHeaderBlock_new(adf, sector);
        if (header == NULL) {
            return FN_FAIL;
        }
        strncpy(name, header->dirname, name_size - 1);
        name[name_size - 1] = '\0';
        *parent = swap_uint32_endian(header->parent);
        free(header);
        return FN_OK;
    }

    return FN_FAIL;
}

void get_full_path(const ADF_File* adf, uint32_t sector, char* path) {
    char parent_path[MAX_PATH_LENGTH] = {0};
    char dirname[MAX_LFN_NAME_LENGTH + 1] = {0};
    char filename[MAX_LFN_NAME_LENGTH + 1] = {0};
    // if (debug) {
    //     printf("get_full_path for sector %d\n", sector);
    // }

    int sector_type = adf_categorize_sector(adf, sector);

    // if (debug) {
    //     printf("sector_type = %d\n", sector_type);
    // }

    if (sector_type == SECTOR_IS_FILE_HEADER || sector_type == SECTOR_IS_DIR_HEADER) {
        char*    entry_name = sector_type == SECTOR_IS_FILE_HEADER ? filename : dirname;
        uint32_t parent;

        if (adf_get_header_name_parent(adf, sector, entry_name, MAX_LFN_NAME_LENGTH + 1, &parent) != FN_OK) {
            strcpy(path, MARK_DELETED);
            return;
        }
        if (parent != 0) {
            get_full_path(adf, parent, parent_path);
        }
        if (strlen(parent_path) == 0) {
            strcpy(path, entry_name);
        } else {
            snprintf(path, MAX_PATH_LENGTH, "%s/%s", parent_path, entry_name);
        }
    } else if (sector_type == SECTOR_IS_ROOTBLOCK) {
        // strcpy(path, "<root>");
        // if (debug) {
        //     printf("Ending at rootblock\n");
        // }
    } else {
        strcpy(path, MARK_DELETED);
    }
}

void get_parent_dir_path(const ADF_File* adf, uint32_t sector, char* path, int just_dirs) {
    char parent_path[MAX_PATH_LENGTH] = {0};
    char dirname[MAX_LFN_NAME_LENGTH + 1] = {0};
    char filename[MAX_LFN_NAME_LENGTH + 1] = {0};
    // if (debug) {
    //     printf("get_full_path for sector %d\n", sector);
    // }

    int sector_type = adf_categorize_sector(adf, sector);

    // if (debug) {
    //     printf("sector_type = %d\n", sector_type);
    // }

    if ((sector_type == SECTOR_IS_FILE_HEADER && just_dirs == 0) || sector_type == SECTOR_IS_DIR_HEADER) {
        char*    entry_name = sector_type == SECTOR_IS_FILE_HEADER ? filename : dirname;
        uint32_t parent;

        if (adf_get_header_name_parent(adf, sector, entry_name, MAX_LFN_NAME_LENGTH + 1, &parent) != FN_OK) {
            snprintf(path, MAX_PATH_LENGTH, "%s@%d", MARK_DELETED_DIR, sector);
            return;
        }
        if (parent != 0) {
            get_parent_dir_path(adf, parent, parent_path, 1);
        }
        if (strlen(parent_path) == 0) {
            strcpy(path, entry_name);
        } else {
            snprintf(path, MAX_PATH_LENGTH, "%s/%s", parent_path, entry_name);
        }
    } else if (sector_type == SECTOR_IS_ROOTBLOCK) {
        // strcpy(path, "<root>");
        // if (debug) {
        //     printf("Ending at rootblock\n");
        // }
    } else {
        snprintf(path, MAX_PATH_LENGTH, "%s@%d", MARK_DELETED_DIR, sector);
    }
}

int adf_wipe_by_header_key(const ADF_File* adf, uint32_t header_key) {
    vector_t bootblock_sectors;
    vector_init(&bootblock_sectors);
    adf_get_bootblock_sectors(adf, &bootblock_sectors);

    for (uint32_t sector = 0; sector < adf->num_sectors; ++sector) {
        if (sector < 2) {
            continue;
        }
        if (vector_find(&bootblock_sectors, sector) != -1) {
            continue;
        }

        int sector_type = adf_categorize_sector(adf, sector);
        if (sector_type == SECTOR_IS_FILE_HEADER) {
            FileHeaderBlock* file_header_block = Block_new_sector(sizeof(FileHeaderBlock), adf, sector);

            if (swap_uint32_endian(file_header_block->header_key) == header_key) {
                printf("Sector %d: [File Header Block] header key match -> wiping", sector);
                adf_wipe_sector(adf, sector);
                if (adf->bitmap_block != NULL) {
                    bool is_block_free_in_bam = adf_is_block_free_in_bitmap(adf->bitmap_block, sector);
                    if (!is_block_free_in_bam) {
                        printf(", marking free in BAM");
                        adf_set_bam_block(adf, sector, false);
                    }
                }
                printf("\n");
            }
            free(file_header_block);
        } else if (sector_type == SECTOR_IS_FILE_EXTENSION_BLOCK) {
            FileExtensionBlock* file_ext_block = Block_new_sector(sizeof(FileExtensionBlock), adf, sector);

            if (swap_uint32_endian(file_ext_block->parent) == header_key) {
                printf("Sector %d: [File Extension Block] header key match -> wiping", sector);
                adf_wipe_sector(adf, sector);
                if (adf->bitmap_block != NULL) {
                    bool is_block_free_in_bam = adf_is_block_free_in_bitmap(adf->bitmap_block, sector);
                    if (!is_block_free_in_bam) {
                        printf(" and marking as unused in BAM");
                        adf_set_bam_block(adf, sector, false);
                    }
                }
                printf("\n");
            }
            free(file_ext_block);
        } else if (sector_type == SECTOR_IS_OFS_DATA) {
            DataBlockOFS* data_block = Block_new_sector(sizeof(DataBlockOFS), adf, sector);

            if (swap_uint32_endian(data_block->header_key) == header_key) {
                printf("Sector %d: [OFS Data Block] header key match -> wiping", sector);
                adf_wipe_sector(adf, sector);

                if (adf->bitmap_block != NULL) {
                    bool is_block_free_in_bam = adf_is_block_free_in_bitmap(adf->bitmap_block, sector);
                    if (!is_block_free_in_bam) {
                        printf(", marking free in BAM");
                        adf_set_bam_block(adf, sector, false);
                    }
                }
                printf("\n");
            }
            free(data_block);
        } else if (sector_type == SECTOR_IS_DIR_HEADER) {
            DirectoryHeaderBlock* dir_header_block = Block_new_sector(sizeof(DirectoryHeaderBlock), adf, sector);

            if (swap_uint32_endian(dir_header_block->header_key) == header_key) {
                printf("Sector %d: [Directory Header Block] header key match -> wiping", sector);
                adf_wipe_sector(adf, sector);
                if (adf->bitmap_block != NULL) {
                    bool is_block_free_in_bam = adf_is_block_free_in_bitmap(adf->bitmap_block, sector);
                    if (!is_block_free_in_bam) {
                        printf(", marking free in BAM");
                        adf_set_bam_block(adf, sector, false);
                    }
                }
                printf("\n");
            }
            free(dir_header_block);
        }
    }

    vector_cleanup(&bootblock_sectors);
    return FN_OK;
}

int adf_wipe_deleted(const ADF_File* adf) {
    DirectoryEntries entries;
    DirectoryEntries_init(&entries);
    FileOrphans orphans;
    FileOrphans_init(&orphans);
    SectorOrphans sector_orphans;
    SectorOrphans_init(&sector_orphans);
    DirFlags dir_flags = {
      .show_deleted = 1};

    int entries_count = adf_get_dir(adf, NULL, &entries, &orphans, &sector_orphans, &dir_flags);

    if (entries_count == 0) {
        printf("No directory entries, aborting\n");
        goto cleanup;
    }

    for (int i = 0; i < entries_count; i++) {
        if (entries.array[i].is_deleted) {
            printf("Wiping deleted entry: %s, header_key %d\n", entries.array[i].filename, entries.array[i].header_key);
            adf_wipe_by_header_key(adf, entries.array[i].header_key);
            printf("All sectors related to %s wiped\n\n", entries.array[i].filename);
        }
    }

cleanup:
    DirectoryEntries_free(&entries);
    FileOrphans_free(&orphans);
    SectorOrphans_free(&sector_orphans);
    return FN_OK;
}

int adf_extract_file_orphan_to_buffer_dt(const ADF_File* adf, FileOrphan* orphan, uint8_t** buffer) {
    int result = FN_OK;
    // Allocate buffer with the size of the file
    *buffer = (uint8_t*)calloc(1, orphan->file_size * sizeof(uint8_t));
    if (!*buffer) {
        log_message(LOG_ERROR, "Failed to allocate buffer\n");
        return FN_FAIL;
    }
    const char* fill_string = "LOST";
    fill_buffer_with_string(*buffer, orphan->file_size, fill_string);

    // Read entries from orphan->data_blocks
    vector_t data_blocks;
    vector_init(&data_blocks);

    for (size_t i = 0; i < orphan->size; ++i) {
        vector_push_distinct(&data_blocks, orphan->data_blocks[i].sector);
    }

    result = adf_extract_data_sectors_using_seq_num_to_buffer_dt(adf, *buffer, orphan->file_size, &data_blocks);
    vector_cleanup(&data_blocks);

    return result;
}

int adf_save_orphan_buffer(const ADF_File* adf, FileOrphan* orphan, uint8_t* buffer, char* output_dir) {
    RecoveryOutput output;
    if (recovery_open_output(&output, output_dir) != FN_OK) return FN_FAIL;
    char filename[MAX_PATH_LENGTH], saved_path[MAX_PATH_LENGTH];
    int  result = recovery_save_orphan(&output, adf, orphan, buffer, filename, saved_path);
    recovery_close_output(&output);
    if (result == FN_OK && show_messages) printf("\n  -> Orphan saved to %s.\n", saved_path);
    return result;
}

int adf_extract_orphans(const ADF_File* adf, char* output_dir) {
    RecoveryOutput output;
    if (recovery_open_output(&output, output_dir) != FN_OK) return ERRORLEVEL_FILE_ACCESS_ERROR;
    int              result = FN_OK;
    DirectoryEntries entries;
    DirectoryEntries_init(&entries);
    FileOrphans orphans;
    FileOrphans_init(&orphans);
    SectorOrphans sector_orphans;
    SectorOrphans_init(&sector_orphans);
    DirFlags dir_flags = {
      .show_sectors = 1,
      .show_orphans = 1};
    int entries_count = adf_get_dir(adf, NULL, &entries, &orphans, &sector_orphans, &dir_flags);

    for (size_t i = 0; i < orphans.size; ++i) {
        FileOrphan* orphan = &orphans.file_orphans[i];
        printf("\nFILE: File Header (lost) %u (%hx), orphaned blocks %u (of %s%u), estimated file size %s%zu\n",
               orphan->header_key,
               orphan->header_key,
               orphan->size,
               orphan->is_exact ? "" : "+",
               orphan->max_seq,
               orphan->is_exact ? "" : "+",
               (size_t)orphan->file_size);
        for (size_t j = 0; j < orphan->size; ++j) {
            bool is_sector_free = adf->bitmap_block && adf_is_block_free_in_bitmap(adf->bitmap_block, orphan->data_blocks[j].sector);
            printf("  - Sector %4d, sequence %3d, data size %6d, next data sector %4d, %s in BAM\n",
                   orphan->data_blocks[j].sector,
                   orphan->data_blocks[j].seq_num,
                   orphan->data_blocks[j].data_size,
                   orphan->data_blocks[j].next_data,
                   adf->bitmap_block ? (is_sector_free ? "unused" : "USED") : "unknown");
        }

        uint8_t* buffer = NULL;

        if (adf_extract_file_orphan_to_buffer_dt(adf, orphan, &buffer) == FN_OK) {
            char filename[MAX_PATH_LENGTH], saved_path[MAX_PATH_LENGTH];
            if (recovery_save_orphan(&output, adf, orphan, buffer, filename, saved_path) != FN_OK) {
                log_message(LOG_ERROR, "Could not safely save orphan from header %u.\n", orphan->header_key);
                result = ERRORLEVEL_FILE_ACCESS_ERROR;
            } else if (show_messages) {
                printf("\n  -> Orphan saved to %s.\n", saved_path);
            }
        } else {
            log_message(LOG_ERROR, "Orphan %u extraction failed.\n", orphan->header_key);
            result = FN_FAIL;
        }
        if (buffer) free(buffer);
        if (result != FN_OK) break;
    }

    recovery_close_output(&output);
    DirectoryEntries_free(&entries);
    FileOrphans_free(&orphans);
    SectorOrphans_free(&sector_orphans);

    return result;
}

int adf_wipe_orphans(const ADF_File* adf) {
    DirectoryEntries entries;
    DirectoryEntries_init(&entries);
    FileOrphans orphans;
    FileOrphans_init(&orphans);
    SectorOrphans sector_orphans;
    SectorOrphans_init(&sector_orphans);
    vector_t bootblock_sectors;
    vector_init(&bootblock_sectors);
    adf_get_bootblock_sectors(adf, &bootblock_sectors);
    DirFlags dir_flags = {
      .show_sectors = 1,
      .show_orphans = 1};

    int entries_count = adf_get_dir(adf, NULL, &entries, &orphans, &sector_orphans, &dir_flags);

    for (size_t i = 0; i < orphans.size; ++i) {
        FileOrphan* orphan = &orphans.file_orphans[i];
        printf("\nFILE: File Header (lost) %u (%hx), orphaned blocks %u (of %s%u), estimated file size %s%zu\n",
               orphan->header_key,
               orphan->header_key,
               orphan->size,
               orphan->is_exact ? "" : "+",
               orphan->max_seq,
               orphan->is_exact ? "" : "+",
               (size_t)orphan->file_size);
        for (size_t j = 0; j < orphan->size; ++j) {
            uint32_t sector = orphan->data_blocks[j].sector;
            if (vector_find(&bootblock_sectors, sector) != -1) {
                printf("  - Sector %4d: protected (bootblock data)\n", sector);
                continue;
            }
            adf_wipe_sector(adf, sector);
            bool is_sector_free = adf_is_block_free_in_bitmap(adf->bitmap_block, sector);
            printf("  - Sector %4d: wiped", sector);
            if (!is_sector_free) {
                printf(" and marked as free in BAM");
                adf_set_bam_block(adf, sector, false);
            }
            printf("\n");
        }
    }

    // orphaned non-data sectors
    if (sector_orphans.size > 0) {
        printf("\nOrphaned non-empty non-OFS-data sectors:\n");
    }
    for (size_t i = 0; i < sector_orphans.size; ++i) {
        uint32_t sector = sector_orphans.sectors[i].sector;
        if (vector_find(&bootblock_sectors, sector) != -1) {
            printf("  - Sector %4d: protected (bootblock data)\n", sector);
            continue;
        }
        adf_wipe_sector(adf, sector);
        bool is_sector_free = adf_is_block_free_in_bitmap(adf->bitmap_block, sector);
        printf("  - Sector %4d: wiped", sector);
        if (!is_sector_free) {
            printf(" and marked as free in BAM");
            adf_set_bam_block(adf, sector, false);
        }
        printf("\n");
    }

    DirectoryEntries_free(&entries);
    FileOrphans_free(&orphans);
    SectorOrphans_free(&sector_orphans);
    vector_cleanup(&bootblock_sectors);

    return 0;
}

int clone_dates_in_sector(const ADF_File* source_adf, const ADF_File* dest_adf, uint32_t src_sector, uint32_t dst_sector) {
    int matched = 0;
    int source_sector_type = adf_categorize_sector(source_adf, src_sector);
    int dest_sector_type = adf_categorize_sector(dest_adf, dst_sector);

    if (source_sector_type == SECTOR_IS_FILE_HEADER && dest_sector_type == SECTOR_IS_FILE_HEADER) {
        FileHeaderBlockN* src_file_header_block = FileHeaderBlock_new(source_adf, src_sector);
        FileHeaderBlockN* dst_file_header_block = FileHeaderBlock_new(dest_adf, dst_sector);

        if (src_file_header_block == NULL || dst_file_header_block == NULL) {
            free(src_file_header_block);
            free(dst_file_header_block);
            return matched;
        }

        char src_filename[MAX_LFN_NAME_LENGTH + 1];
        char dst_filename[MAX_LFN_NAME_LENGTH + 1];
        strncpy(src_filename, src_file_header_block->filename, sizeof(src_filename) - 1);
        strncpy(dst_filename, dst_file_header_block->filename, sizeof(dst_filename) - 1);
        src_filename[sizeof(src_filename) - 1] = '\0';
        dst_filename[sizeof(dst_filename) - 1] = '\0';
        str_to_upper(src_filename, src_filename, strlen(src_filename), 0);
        str_to_upper(dst_filename, dst_filename, strlen(dst_filename), 0);

        if (
            // check dirname and parent
            strcmp(src_filename, dst_filename) == 0 &&
            swap_uint32_endian(src_file_header_block->parent) == swap_uint32_endian(dst_file_header_block->parent)) {
            matched = 1;
            if (
                src_file_header_block->days != dst_file_header_block->days ||
                src_file_header_block->mins != dst_file_header_block->mins ||
                src_file_header_block->ticks != dst_file_header_block->ticks) {
                if (show_messages) {
                    printf("File: %s -> cloning dates...\n", dst_filename);
                }

                if (dest_adf->is_lnfs) {
                    LFNFileHeaderBlock* raw_header = Block_new_sector(sizeof(*raw_header), dest_adf, dst_sector);
                    raw_header->days = src_file_header_block->days;
                    raw_header->mins = src_file_header_block->mins;
                    raw_header->ticks = src_file_header_block->ticks;
                    adf_update_block(dest_adf, dst_sector, raw_header);
                    free(raw_header);
                } else {
                    FileHeaderBlock* raw_header = Block_new_sector(sizeof(*raw_header), dest_adf, dst_sector);
                    raw_header->days = src_file_header_block->days;
                    raw_header->mins = src_file_header_block->mins;
                    raw_header->ticks = src_file_header_block->ticks;
                    adf_update_block(dest_adf, dst_sector, raw_header);
                    free(raw_header);
                }
            }
        }
        free(src_file_header_block);
        free(dst_file_header_block);
    } else if (source_sector_type == SECTOR_IS_DIR_HEADER && dest_sector_type == SECTOR_IS_DIR_HEADER) {
        DirectoryHeaderBlockN* src_dir_header_block = DirectoryHeaderBlock_new(source_adf, src_sector);
        DirectoryHeaderBlockN* dst_dir_header_block = DirectoryHeaderBlock_new(dest_adf, dst_sector);

        if (src_dir_header_block == NULL || dst_dir_header_block == NULL) {
            free(src_dir_header_block);
            free(dst_dir_header_block);
            return matched;
        }

        char src_dirname[MAX_LFN_NAME_LENGTH + 1];
        char dst_dirname[MAX_LFN_NAME_LENGTH + 1];
        strncpy(src_dirname, src_dir_header_block->dirname, sizeof(src_dirname) - 1);
        strncpy(dst_dirname, dst_dir_header_block->dirname, sizeof(dst_dirname) - 1);
        src_dirname[sizeof(src_dirname) - 1] = '\0';
        dst_dirname[sizeof(dst_dirname) - 1] = '\0';
        str_to_upper(src_dirname, src_dirname, strlen(src_dirname), 0);
        str_to_upper(dst_dirname, dst_dirname, strlen(dst_dirname), 0);

        if (
            // check dirname and parent
            strcmp(src_dirname, dst_dirname) == 0 &&
            swap_uint32_endian(src_dir_header_block->parent) == swap_uint32_endian(dst_dir_header_block->parent)) {
            matched = 1;
            if (
                src_dir_header_block->days != dst_dir_header_block->days ||
                src_dir_header_block->mins != dst_dir_header_block->mins ||
                src_dir_header_block->ticks != dst_dir_header_block->ticks) {
                if (show_messages) {
                    printf("Directory: %s -> cloning dates...\n", dst_dirname);
                }
                if (dest_adf->is_lnfs) {
                    LFNDirectoryHeaderBlock* raw_header = Block_new_sector(sizeof(*raw_header), dest_adf, dst_sector);
                    raw_header->days = src_dir_header_block->days;
                    raw_header->mins = src_dir_header_block->mins;
                    raw_header->ticks = src_dir_header_block->ticks;
                    adf_update_block(dest_adf, dst_sector, raw_header);
                    free(raw_header);
                } else {
                    DirectoryHeaderBlock* raw_header = Block_new_sector(sizeof(*raw_header), dest_adf, dst_sector);
                    raw_header->days = src_dir_header_block->days;
                    raw_header->mins = src_dir_header_block->mins;
                    raw_header->ticks = src_dir_header_block->ticks;
                    adf_update_block(dest_adf, dst_sector, raw_header);
                    free(raw_header);
                }
            }
        }

        free(src_dir_header_block);
        free(dst_dir_header_block);
    } else if (dest_sector_type == SECTOR_IS_ROOTBLOCK && source_sector_type == SECTOR_IS_ROOTBLOCK) {
        RootBlock* src_rootblock = Block_new_sector(sizeof(RootBlock), source_adf, src_sector);
        RootBlock* dst_rootblock = Block_new_sector(sizeof(RootBlock), dest_adf, dst_sector);
        matched = 1;
        if (
            dst_rootblock->c_days != src_rootblock->c_days ||
            dst_rootblock->c_mins != src_rootblock->c_mins ||
            dst_rootblock->c_ticks != src_rootblock->c_ticks ||
            dst_rootblock->v_days != src_rootblock->v_days ||
            dst_rootblock->v_mins != src_rootblock->v_mins ||
            dst_rootblock->v_ticks != src_rootblock->v_ticks ||
            dst_rootblock->r_days != src_rootblock->r_days ||
            dst_rootblock->r_mins != src_rootblock->r_mins ||
            dst_rootblock->r_ticks != src_rootblock->r_ticks) {
            if (show_messages) {
                printf("Rootblock -> cloning dates...\n");
            }

            // Clone creation date
            dst_rootblock->c_days = src_rootblock->c_days;
            dst_rootblock->c_mins = src_rootblock->c_mins;
            dst_rootblock->c_ticks = src_rootblock->c_ticks;

            // Clone last alteration
            dst_rootblock->v_days = src_rootblock->v_days;
            dst_rootblock->v_mins = src_rootblock->v_mins;
            dst_rootblock->v_ticks = src_rootblock->v_ticks;

            // Clone last root alteration
            dst_rootblock->r_days = src_rootblock->r_days;
            dst_rootblock->r_mins = src_rootblock->r_mins;
            dst_rootblock->r_ticks = src_rootblock->r_ticks;

            adf_update_block(dest_adf, dst_sector, dst_rootblock);
        }

        free(src_rootblock);
        free(dst_rootblock);
    }
    return matched;
}

int adf_clone_dates(const ADF_File* source_adf, const ADF_File* dest_adf) {
    for (uint32_t dst_sector = 0; dst_sector < dest_adf->num_sectors; ++dst_sector) {
        if (dst_sector < 2) {
            continue;
        }
        int matched = clone_dates_in_sector(source_adf, dest_adf, dst_sector, dst_sector);
        if (matched) {
            continue;
        }
        for (uint32_t src_sector = 2; src_sector < source_adf->num_sectors; ++src_sector) {
            // skip already tested same sectors in src and dst
            if (src_sector == dst_sector) {
                continue;
            }
            int matched = clone_dates_in_sector(source_adf, dest_adf, src_sector, dst_sector);
            if (matched) {
                break;
            }
        }
    }
    return FN_OK;
}

void decrypt_saddam_sector(const uint8_t* sector_data, uint32_t sector) {
    uint32_t decryption_key = swap_uint32_endian(sector * 512);
    for (size_t i = 4; i < SECTOR_SIZE; i = i + 4) {
        // Interpret 4 bytes of sector_data as a 32-bit unsigned integer
        uint32_t* data_ptr = (uint32_t*)(sector_data + i);

        // XOR the data with the decryption key
        *data_ptr ^= decryption_key;
    }
    // restore OFS DataBlock type
    uint32_t* data_ptr = (uint32_t*)sector_data;
    *data_ptr = swap_uint32_endian(T_DATA);
}

int adf_fix_saddam(const ADF_File* adf) {
    size_t   unique_count = 0;
    int      bam_found = 0;
    uint32_t bam_sector_index_in_bm_pages = 0;
    int      result = FN_OK;

    // fix bm_pages table
    if (adf->rootblock_sector) {
        RootBlock* rootblock = Block_new_sector(sizeof(RootBlock), adf, adf->rootblock_sector);
        // get BAM pointer
        uint32_t bam_pointer = 0;

        if (bam != -1) {
            int sector_type = adf_categorize_sector(adf, bam);
            if (sector_type == SECTOR_IS_BAM || sector_type == SECTOR_UNRECOGNIZED) {
                bam_pointer = swap_uint32_endian(bam);
                bam_found = 1;
                bam_sector_index_in_bm_pages = 1;
            }
        } else {
            for (size_t i = 0; i < BAM_PAGES_SIZE; i++) {
                uint32_t possible_bam = swap_uint32_endian(rootblock->bm_pages[i]);
                if (adf_is_sector_num_valid(adf, possible_bam, 2)) {
                    int sector_type = adf_categorize_sector(adf, possible_bam);
                    // BAM is hard to identify
                    if (sector_type == SECTOR_IS_BAM || sector_type == SECTOR_UNRECOGNIZED) {
                        bam_pointer = rootblock->bm_pages[i];
                        bam_found = 1;
                        bam_sector_index_in_bm_pages = i;
                        break;
                    }
                }
            }
        }

        if (bam_found) {
            if (bam_sector_index_in_bm_pages > 0) {
                // set BAM pointer in bm_pages
                rootblock->bm_pages[0] = bam_pointer;
            }
            // clear the rest - other ADF utils goes crazy if there is more than 1 BAM pointer in bm_pages
            for (size_t i = 1; i < BAM_PAGES_SIZE; i++) {
                rootblock->bm_pages[i] = 0;
            }
            adf_update_block(adf, adf->rootblock_sector, rootblock);
            result = FN_OK;
        } else if (show_messages) {
            printf("BAM not found. Unable to repair rootblock.\n");
        }

        free(rootblock);
    } else {
        return FN_FAIL;
    }

    // decode data sectors scrambled by Saddam
    for (uint32_t sector = 0; sector < adf->num_sectors; ++sector) {
        if (sector < 2) {
            continue;
        }
        uint8_t* sector_data = &adf->data[sector * SECTOR_SIZE];
        if (
            does_sector_starts_with(sector_data, SADDAM_SECTOR_PATTERN_1) ||
            does_sector_starts_with(sector_data, SADDAM_SECTOR_PATTERN_2) ||
            does_sector_starts_with(sector_data, SADDAM_SECTOR_PATTERN_3) && *(&(sector_data[4])) != 'R' ||
            does_sector_starts_with(sector_data, SADDAM_SECTOR_PATTERN_4) ||
            does_sector_starts_with(sector_data, SADDAM_SECTOR_PATTERN_5)) {
            print_sector(sector, unique_count++, PRINT_MODE_SECTOR, "encrypted by variant of Saddam virus");
            decrypt_saddam_sector(sector_data, sector);
            // if (show_verbose_messages) {
            if (adf_is_block_checksum_valid(sector_data, CHECKSUM_POSITION_IN_COMMON_BLOCK)) {
                if (show_messages) {
                    printf(" has been decrypted succesfully.\n");
                }
                result += 1;
            } else if (show_messages) {
                printf(" has been decrypted but checksum is wrong (unsupported virus variant or damaged block).\n");
            }
        }
    }
    return result;
}

/**
 * sector - sector with hash table (rootblock, dir header, file header)
 * header_key - file/dir header pointer to be found in ht or chain field
 * hash_index_in_ht - index of header_sector in ht (rootblock or dir)
 * next_chain - next sector in chain of removed sector, or new pointer to insert if header_key == 0
 */
int replace_hash_in_hashchain(const ADF_File* adf, uint32_t sector, uint32_t header_key, int hash_index_in_ht, uint32_t next_chain) {
    // check parent type
    int sector_type = adf_categorize_sector(adf, sector);
    if (sector_type == SECTOR_IS_ROOTBLOCK && hash_index_in_ht != -1) {
        RootBlock* rb = Block_new_sector(sizeof(RootBlock), adf, sector);
        // check for sector header key from hash table
        uint32_t hash = swap_uint32_endian(rb->ht[hash_index_in_ht]);
        if (hash == header_key || (header_key == 0 && hash == 0)) {
            if (show_verbose_messages) {
                printf("Hash found in Rootblock hash table, replacing with %d\n", next_chain);
            }
            rb->ht[hash_index_in_ht] = swap_uint32_endian(next_chain);

            // update block & checksum
            adf_update_block(adf, sector, rb);

            free(rb);
            return 1;
        } else {
            free(rb);
            if (show_verbose_messages) {
                printf("Hash not found in Rootblock hash table at given index, following chain...\n");
            }
            if (adf_is_sector_num_valid(adf, hash, 2)) {
                if (show_verbose_messages) {
                    printf("Following to the next block in chain (%d)...\n", hash);
                }
                return replace_hash_in_hashchain(adf, hash, header_key, -1, next_chain);
            } else {
                if (show_verbose_messages) {
                    log_message(LOG_ERROR, "Next block in chain has wrong value (%d).\n", hash);
                }
                return FN_FAIL;
            }
        }
    } else if (sector_type == SECTOR_IS_DIR_HEADER) {
        if (adf->is_lnfs) {
            LFNDirectoryHeaderBlock* dir = Block_new_sector(sizeof(LFNDirectoryHeaderBlock), adf, sector);

            if (hash_index_in_ht != -1) {
                uint32_t hash = swap_uint32_endian(dir->ht[hash_index_in_ht]);
                int      hash_sector_type = adf_categorize_sector(adf, hash);
                if (hash_sector_type != SECTOR_IS_DIR_HEADER && hash_sector_type != SECTOR_IS_FILE_HEADER) {
                    dir->ht[hash_index_in_ht] = swap_uint32_endian(next_chain);
                    adf_update_block(adf, sector, dir);
                    free(dir);
                    return 1;
                } else if (hash == header_key) {
                    dir->ht[hash_index_in_ht] = swap_uint32_endian(next_chain);
                    adf_update_block(adf, sector, dir);
                    free(dir);
                    return 1;
                } else {
                    free(dir);
                    if (adf_is_sector_num_valid(adf, hash, 2)) {
                        return replace_hash_in_hashchain(adf, hash, header_key, -1, next_chain);
                    }
                    return FN_FAIL;
                }
            } else {
                uint32_t hash = swap_uint32_endian(dir->hash_chain);
                if (hash == header_key) {
                    dir->hash_chain = swap_uint32_endian(next_chain);
                    adf_update_block(adf, sector, dir);
                    free(dir);
                    return 1;
                } else {
                    free(dir);
                    if (adf_is_sector_num_valid(adf, hash, 2)) {
                        return replace_hash_in_hashchain(adf, hash, header_key, -1, next_chain);
                    }
                    return FN_FAIL;
                }
            }
        }

        DirectoryHeaderBlock* dir = Block_new_sector(sizeof(DirectoryHeaderBlock), adf, sector);

        if (hash_index_in_ht != -1) {
            // check for sector header key from hash table
            uint32_t hash = swap_uint32_endian(dir->ht[hash_index_in_ht]);
            int      hash_sector_type = adf_categorize_sector(adf, hash);
            // if entry in hash table is not dir nor file - it's wrong, replace it as it was zero
            if (hash_sector_type != SECTOR_IS_DIR_HEADER && hash_sector_type != SECTOR_IS_FILE_HEADER) {
                if (show_verbose_messages) {
                    log_message(LOG_WARNING, "Entry in Dir Header hash table at given index points to sector %d which is not Dir nor File Header - replacing with %d\n", hash, next_chain);
                }
                dir->ht[hash_index_in_ht] = swap_uint32_endian(next_chain);

                // update block & checksum
                adf_update_block(adf, sector, dir);
                free(dir);
                return 1;
            } else if (hash == header_key) {
                if (show_verbose_messages) {
                    printf("Hash found in Dir Header hash table, replacing with %d\n", next_chain);
                }
                dir->ht[hash_index_in_ht] = swap_uint32_endian(next_chain);

                // update block & checksum
                adf_update_block(adf, sector, dir);
                free(dir);
                return 1;
            } else {
                free(dir);
                if (show_verbose_messages) {
                    printf("Hash not found in Dir Header hash table at given index, following chain...\n");
                }
                if (adf_is_sector_num_valid(adf, hash, 2)) {
                    if (show_verbose_messages) {
                        printf("Following to the next block in chain (%d)...\n", hash);
                    }
                    return replace_hash_in_hashchain(adf, hash, header_key, -1, next_chain);
                } else {
                    if (show_verbose_messages) {
                        log_message(LOG_ERROR, "Next block in chain has wrong value (%d).\n", hash);
                    }
                    return FN_FAIL;
                }
            }
        } else {
            uint32_t hash = swap_uint32_endian(dir->hash_chain);
            if (hash == header_key) {
                if (show_verbose_messages) {
                    printf("Hash found in Dir Header's hash chain pointer, replacing with %d\n", next_chain);
                }
                dir->hash_chain = swap_uint32_endian(next_chain);

                // update block & checksum
                adf_update_block(adf, sector, dir);

                free(dir);
                return 1;
            } else {
                free(dir);
                if (show_verbose_messages) {
                    printf("Hash not found in Dir Header's hash chain, following chain...\n");
                }
                if (adf_is_sector_num_valid(adf, hash, 2)) {
                    if (show_verbose_messages) {
                        printf("Following to the next block in chain (%d)...\n", hash);
                    }
                    return replace_hash_in_hashchain(adf, hash, header_key, -1, next_chain);
                } else {
                    if (show_verbose_messages) {
                        log_message(LOG_ERROR, "Next block in chain has wrong value (%d).\n", hash);
                    }
                    return FN_FAIL;
                }
            }
        }
    } else if (sector_type == SECTOR_IS_FILE_HEADER) {
        if (adf->is_lnfs) {
            LFNFileHeaderBlock* fh = Block_new_sector(sizeof(LFNFileHeaderBlock), adf, sector);
            uint32_t            hash = swap_uint32_endian(fh->hash_chain);
            if (hash == header_key) {
                fh->hash_chain = swap_uint32_endian(next_chain);
                adf_update_block(adf, sector, fh);
                free(fh);
                return 1;
            }

            free(fh);
            if (adf_is_sector_num_valid(adf, hash, 2)) {
                return replace_hash_in_hashchain(adf, hash, header_key, -1, next_chain);
            }
            return FN_FAIL;
        }

        FileHeaderBlock* fh = Block_new_sector(sizeof(FileHeaderBlock), adf, sector);
        uint32_t         hash = swap_uint32_endian(fh->hash_chain);
        if (hash == header_key) {
            if (show_verbose_messages) {
                printf("Hash found in File Header's hash chain pointer, replacing with %d\n", next_chain);
            }
            fh->hash_chain = swap_uint32_endian(next_chain);

            // update block & checksum
            adf_update_block(adf, sector, fh);

            free(fh);
            return 1;
        } else {
            free(fh);
            if (show_verbose_messages) {
                printf("Hash not found in File Header's hash chain, following chain...\n");
            }
            if (adf_is_sector_num_valid(adf, hash, 2)) {
                if (show_verbose_messages) {
                    printf("Following to the next block in chain (%d)...\n", hash);
                }
                return replace_hash_in_hashchain(adf, hash, header_key, -1, next_chain);
            } else {
                if (show_verbose_messages) {
                    log_message(LOG_ERROR, "Next block in chain has wrong value (%d).\n", hash);
                }
                return FN_FAIL;
            }
        }
    } else {
        log_message(LOG_WARNING, "Parent block does not have hash table - it seems parent block was overwritten. Try to use explicit --parent=XXX.\n");
    }
}

int adf_delete_file(const ADF_File* adf, char* file_path, uint32_t force_header, int wipe) {
    char     name[MAX_LFN_NAME_LENGTH + 1];
    uint32_t comment_block_sector = 0;
    int      comment_block_owned = 0;
    // To delete a file :
    // Find it's file header
    // Get it's parent
    // Go to parent and remove file header hash from hash table or hash chain field in one of hash in ht
    int header_sector = force_header != -1 ? force_header : adf_find_file_or_dir_header_block(adf, file_path);
    int result = -1;
    int sector_type = adf_categorize_sector(adf, header_sector);

    if (sector_type == SECTOR_IS_FILE_HEADER || sector_type == SECTOR_IS_DIR_HEADER) {
        if (show_verbose_messages) {
            printf("Found %s in sector %d, deleting...\n", file_path, header_sector);
        }

        vector_t data_blocks;
        vector_t file_ext_blocks;
        vector_init(&data_blocks);
        vector_init(&file_ext_blocks);

        adf_collect_data_blocks_keys(adf, header_sector, &data_blocks, &file_ext_blocks);

        if (sector_type == SECTOR_IS_FILE_HEADER) {
            if (adf->is_lnfs) {
                LFNFileHeaderBlock* fh = Block_new_sector(sizeof(LFNFileHeaderBlock), adf, header_sector);
                uint32_t            parent = swap_uint32_endian(fh->parent);
                uint32_t            hash_chain = swap_uint32_endian(fh->hash_chain);
                comment_block_sector = swap_uint32_endian(fh->comment_block);
                lfn_parse_nac(fh->NaC, sizeof(fh->NaC), name, sizeof(name), NULL, 0);
                uint8_t hash_index = adf_hash_name(name, adf->is_intl);
                result = replace_hash_in_hashchain(adf, parent, header_sector, hash_index, hash_chain);
                free(fh);
            } else {
                FileHeaderBlock* fh = Block_new_sector(sizeof(FileHeaderBlock), adf, header_sector);
                uint32_t         parent = swap_uint32_endian(fh->parent);
                uint32_t         hash_chain = swap_uint32_endian(fh->hash_chain);
                get_string_with_length(fh->filename, fh->name_len, MAX_NAME_LENGTH, name);
                uint8_t hash_index = adf_hash_name(name, adf->is_intl);
                result = replace_hash_in_hashchain(adf, parent, header_sector, hash_index, hash_chain);
                free(fh);
            }
        } else if (sector_type == SECTOR_IS_DIR_HEADER) {
            if (adf->is_lnfs) {
                LFNDirectoryHeaderBlock* dh = Block_new_sector(sizeof(LFNDirectoryHeaderBlock), adf, header_sector);
                uint32_t                 parent = swap_uint32_endian(dh->parent);
                uint32_t                 hash_chain = swap_uint32_endian(dh->hash_chain);
                comment_block_sector = swap_uint32_endian(dh->comment_block);
                lfn_parse_nac(dh->NaC, sizeof(dh->NaC), name, sizeof(name), NULL, 0);
                uint8_t hash_index = adf_hash_name(name, adf->is_intl);
                result = replace_hash_in_hashchain(adf, parent, header_sector, hash_index, hash_chain);
                free(dh);
            } else {
                DirectoryHeaderBlock* dh = Block_new_sector(sizeof(DirectoryHeaderBlock), adf, header_sector);
                uint32_t              parent = swap_uint32_endian(dh->parent);
                uint32_t              hash_chain = swap_uint32_endian(dh->hash_chain);
                get_string_with_length(dh->dirname, dh->name_len, MAX_NAME_LENGTH, name);
                uint8_t hash_index = adf_hash_name(name, adf->is_intl);
                result = replace_hash_in_hashchain(adf, parent, header_sector, hash_index, hash_chain);
                free(dh);
            }
        }

        // mark BAM as unused
        if (show_verbose_messages) {
            printf("Setting block %d as unused in BAM\n", header_sector);
        }
        adf_set_bam_block(adf, header_sector, false);

        if (data_blocks.size > 0) {
            if (show_verbose_messages) {
                printf("Setting %d data blocks as unused in BAM\n", data_blocks.size);
                vector_print(&data_blocks);
            }
            adf_set_bam_dt(adf, &data_blocks, false);
        }
        if (file_ext_blocks.size > 0) {
            if (show_verbose_messages) {
                printf("Setting %d file extension blocks as unused in BAM\n", file_ext_blocks.size);
                vector_print(&file_ext_blocks);
            }
            adf_set_bam_dt(adf, &file_ext_blocks, false);
        }

        if (adf->is_lnfs && comment_block_sector != 0 &&
            adf_is_sector_num_valid_quiet(adf, comment_block_sector, 2)) {
            CommentBlock* comment_block = Block_new_sector(sizeof(CommentBlock), adf, comment_block_sector);
            comment_block_owned = swap_uint32_endian(comment_block->type) == T_COMMENT &&
                                  swap_uint32_endian(comment_block->header_key) == comment_block_sector &&
                                  swap_uint32_endian(comment_block->entry_header_key) == (uint32_t)header_sector &&
                                  adf_is_block_checksum_valid(adf->data + comment_block_sector * SECTOR_SIZE,
                                                              CHECKSUM_POSITION_IN_COMMON_BLOCK);
            free(comment_block);
            if (comment_block_owned) {
                adf_set_bam_block(adf, comment_block_sector, false);
            }
        }

        // wipe unused sectors
        if (wipe) {
            if (show_verbose_messages) {
                printf("Wiping sectors of deleted file/dir.\n");
            }
            adf_wipe_sector(adf, header_sector);
            adf_wipe_sectors_dt(adf, &data_blocks);
            adf_wipe_sectors_dt(adf, &file_ext_blocks);

            if (comment_block_owned) {
                adf_wipe_sector(adf, comment_block_sector);
            }
        }

        vector_cleanup(&data_blocks);
        vector_cleanup(&file_ext_blocks);
    }
    return result;
}

static int adf_get_file_or_dir_parent(const ADF_File* adf, uint32_t header_sector, uint32_t* parent) {
    char name[MAX_LFN_NAME_LENGTH + 1];
    return adf_get_header_name_parent(adf, header_sector, name, sizeof(name), parent);
}

int adf_undelete_file(const ADF_File* adf, char* file_path, uint32_t preferred_parent, int force_header) {
    char     name[MAX_LFN_NAME_LENGTH + 1];
    uint32_t comment_block_sector = 0;
    char     restored_path[MAX_PATH_LENGTH] = {0};
    int      result = FN_FAIL;
    if (force_header != -1) {
        int forced_type = adf_categorize_sector(adf, (uint32_t)force_header);
        if (forced_type == SECTOR_IS_DIR_HARDLINK || forced_type == SECTOR_IS_FILE_HARDLINK ||
            forced_type == SECTOR_IS_SOFTLINK) {
            log_message(LOG_ERROR, "Cannot undelete link sector %d; link recovery is not supported.\n", force_header);
            return result;
        }
    }
    if (file_path != NULL && adf_find_file_or_dir_header_block(adf, file_path) != FN_FAIL) {
        log_message(LOG_ERROR, "Cannot undelete '%s': an active file or directory with the same path already exists.\n", file_path);
        return result;
    }
    int header_sector = force_header != -1 ? force_header : adf_find_deleted_file_or_dir_header_block(adf, file_path);

    if (preferred_parent != -1) {
        int sector_type = adf_categorize_sector(adf, preferred_parent);
        if (sector_type == SECTOR_IS_DIR_HEADER || sector_type == SECTOR_IS_ROOTBLOCK) {
            if (show_verbose_messages) {
                printf("Using sector %d as parent.\n", preferred_parent);
            }
        } else {
            log_message(LOG_ERROR, "Sector %d is not DirectoryHeaderBlock or RootBlock, and can't be used as parent.\n", preferred_parent);
            return result;
        }
    }

    if (header_sector != -1) {
        vector_t all_headers;
        vector_init(&all_headers);
        adf_collect_header_keys_dt(adf, &all_headers);

        if (!adf_is_header_key_deleted(adf, &all_headers, header_sector)) {
            log_message(LOG_ERROR, "Given file/dir is not deleted.\n");
            vector_cleanup(&all_headers);
            return result;
        }

        if (preferred_parent == -1) {
            uint32_t current_sector = (uint32_t)header_sector;
            uint32_t parent = 0;
            size_t   parent_depth = 0;

            while (parent_depth++ < adf->num_sectors &&
                   adf_get_file_or_dir_parent(adf, current_sector, &parent) == FN_OK &&
                   parent != adf->rootblock_sector) {
                if (parent == 0 || !adf_is_sector_num_valid(adf, parent, 2)) {
                    log_message(LOG_ERROR, "Parent directory reference is invalid, so the original recovery location is unknown.\n");
                    log_message(LOG_INFO, "HINT: Recover only this entry with --dir-header=<target-sector>.\n");
                    log_message(LOG_INFO, "HINT: Recreate its lost directory with lost-dir@<parent-sector> --dir-name=<name> --dir-header=<target-sector>.\n");
                    vector_cleanup(&all_headers);
                    return result;
                }
                if (adf_is_header_key_deleted(adf, &all_headers, parent)) {
                    header_sector = (int)parent;
                }
                current_sector = parent;
            }

            if (parent != adf->rootblock_sector) {
                log_message(LOG_ERROR, "Parent directory is missing or was wiped, so the original recovery location is unknown.\n");
                log_message(LOG_INFO, "HINT: Recover only this entry with --dir-header=<target-sector>.\n");
                log_message(LOG_INFO, "HINT: Recreate its lost directory with lost-dir@<parent-sector> --dir-name=<name> --dir-header=<target-sector>.\n");
                vector_cleanup(&all_headers);
                return result;
            }
        }

        vector_cleanup(&all_headers);

        if (show_verbose_messages) {
            printf("Found %s in sector %d, undeleting...\n", file_path ? file_path : "header", header_sector);
        }

        vector_t data_blocks;
        vector_t file_ext_blocks;
        vector_init(&data_blocks);
        vector_init(&file_ext_blocks);

        adf_collect_data_blocks_keys(adf, header_sector, &data_blocks, &file_ext_blocks);

        int sector_type = adf_categorize_sector(adf, header_sector);

        // restoring file
        if (sector_type == SECTOR_IS_FILE_HEADER) {
            if (adf->is_lnfs) {
                LFNFileHeaderBlock* fh = Block_new_sector(sizeof(LFNFileHeaderBlock), adf, header_sector);
                uint32_t            parent = preferred_parent != -1 ? preferred_parent : swap_uint32_endian(fh->parent);
                comment_block_sector = swap_uint32_endian(fh->comment_block);
                lfn_parse_nac(fh->NaC, sizeof(fh->NaC), name, sizeof(name), NULL, 0);
                uint8_t hash_index = adf_hash_name(name, adf->is_intl);

                // clear hash chain
                fh->hash_chain = 0;
                fh->parent = swap_uint32_endian(parent);
                adf_update_block(adf, header_sector, fh);

                // 0 as header_key means header_sector will be appended on the end of the hash chain
                result = replace_hash_in_hashchain(adf, parent, 0, hash_index, header_sector);

                free(fh);
            } else {
                FileHeaderBlock* fh = Block_new_sector(sizeof(FileHeaderBlock), adf, header_sector);
                uint32_t         parent = preferred_parent != -1 ? preferred_parent : swap_uint32_endian(fh->parent);
                get_string_with_length(fh->filename, fh->name_len, MAX_NAME_LENGTH, name);
                uint8_t hash_index = adf_hash_name(name, adf->is_intl);

                // clear hash chain
                fh->hash_chain = 0;
                fh->parent = swap_uint32_endian(parent);
                adf_update_block(adf, header_sector, fh);

                // 0 as header_key means header_sector will be appended on the end of the hash chain
                result = replace_hash_in_hashchain(adf, parent, 0, hash_index, header_sector);

                free(fh);
            }
            // restoring directory
        } else if (sector_type == SECTOR_IS_DIR_HEADER) {
            if (adf->is_lnfs) {
                LFNDirectoryHeaderBlock* dh = Block_new_sector(sizeof(LFNDirectoryHeaderBlock), adf, header_sector);
                uint32_t                 parent = preferred_parent != -1 ? preferred_parent : swap_uint32_endian(dh->parent);
                comment_block_sector = swap_uint32_endian(dh->comment_block);
                lfn_parse_nac(dh->NaC, sizeof(dh->NaC), name, sizeof(name), NULL, 0);
                uint8_t hash_index = adf_hash_name(name, adf->is_intl);

                // clear hash chain
                dh->hash_chain = 0;
                dh->parent = swap_uint32_endian(parent);
                adf_update_block(adf, header_sector, dh);

                // 0 as header_key means header_sector will be appended on the end of the hash chain
                result = replace_hash_in_hashchain(adf, parent, 0, hash_index, header_sector);
                free(dh);
            } else {
                DirectoryHeaderBlock* dh = Block_new_sector(sizeof(DirectoryHeaderBlock), adf, header_sector);
                uint32_t              parent = preferred_parent != -1 ? preferred_parent : swap_uint32_endian(dh->parent);
                get_string_with_length(dh->dirname, dh->name_len, MAX_NAME_LENGTH, name);
                uint8_t hash_index = adf_hash_name(name, adf->is_intl);

                // clear hash chain
                dh->hash_chain = 0;
                dh->parent = swap_uint32_endian(parent);
                adf_update_block(adf, header_sector, dh);

                // 0 as header_key means header_sector will be appended on the end of the hash chain
                result = replace_hash_in_hashchain(adf, parent, 0, hash_index, header_sector);
                free(dh);
            }
        }

        if (result == 1) {
            // mark BAM as used
            if (show_verbose_messages) {
                printf("Setting block %d as used in BAM\n", header_sector);
            }

            adf_set_bam_block(adf, header_sector, true);
            if (data_blocks.size > 0) {
                if (show_verbose_messages) {
                    printf("Setting %d data blocks as used in BAM\n", data_blocks.size);
                    vector_print(&data_blocks);
                }
                adf_set_bam_dt(adf, &data_blocks, true);
            }
            if (file_ext_blocks.size > 0) {
                if (show_verbose_messages) {
                    printf("Setting %d file extension blocks as used in BAM\n", file_ext_blocks.size);
                    vector_print(&file_ext_blocks);
                }
                adf_set_bam_dt(adf, &file_ext_blocks, true);
            }
            if (adf->is_lnfs && comment_block_sector != 0 &&
                adf_is_sector_num_valid_quiet(adf, comment_block_sector, 2)) {
                CommentBlock* comment_block = Block_new_sector(sizeof(CommentBlock), adf, comment_block_sector);
                int           owned = swap_uint32_endian(comment_block->type) == T_COMMENT &&
                            swap_uint32_endian(comment_block->header_key) == comment_block_sector &&
                            swap_uint32_endian(comment_block->entry_header_key) == (uint32_t)header_sector &&
                            adf_is_block_checksum_valid(adf->data + comment_block_sector * SECTOR_SIZE,
                                                        CHECKSUM_POSITION_IN_COMMON_BLOCK);
                free(comment_block);
                if (owned) {
                    adf_set_bam_block(adf, comment_block_sector, true);
                }
            }
        }

        vector_cleanup(&data_blocks);
        vector_cleanup(&file_ext_blocks);

        if (result == 1 && show_messages) {
            get_full_path(adf, header_sector, restored_path);
            if (file_path == NULL) {
                printf("Undeleted header %d as %s.\n", force_header, restored_path);
            } else if (strcmpi(file_path, restored_path) == 0) {
                printf("Undeleted %s.\n", file_path);
            } else {
                printf("Undeleted %s to restore %s.\n", restored_path, file_path);
            }
        }
    } else {
        log_message(LOG_ERROR, "Given file/dir not found.\n");
    }

    return result;
}

int adf_recreate_wiped_directory(ADF_File* adf, uint32_t directory_sector, uint32_t parent_sector, const char* dirname) {
    int      result = FN_FAIL;
    vector_t active_headers;
    vector_init(&active_headers);
    DirectoryEntries active_entries;
    DirectoryEntries_init(&active_entries);
    DirFlags dir_flags = {0};

    if (!adf_is_sector_num_valid(adf, directory_sector, 2)) {
        log_message(LOG_ERROR, "Sector %d is invalid.\n", directory_sector);
        goto cleanup;
    }

    int parent_type = adf_categorize_sector(adf, parent_sector);
    if (parent_type != SECTOR_IS_DIR_HEADER && parent_type != SECTOR_IS_ROOTBLOCK) {
        log_message(LOG_ERROR, "Sector %d is not DirectoryHeaderBlock or RootBlock, and can't be used as parent.\n", parent_sector);
        goto cleanup;
    }

    adf_collect_header_keys_dt(adf, &active_headers);
    adf_get_dir_light(adf, NULL, &active_entries, &dir_flags);
    if (vector_find(&active_headers, directory_sector) != -1 ||
        vector_find(&active_entries.used_blocks, directory_sector) != -1) {
        log_message(LOG_ERROR, "Sector %d is used by the active filesystem.\n", directory_sector);
        goto cleanup;
    }

    void* directory = adf->is_lnfs
                          ? LFNDirectoryHeaderBlock_create(directory_sector, parent_sector, 0, dirname)
                          : DirectoryHeaderBlock_create(directory_sector, parent_sector, 0, dirname);
    Block_write(directory, SECTOR_SIZE, &adf->data[directory_sector * SECTOR_SIZE]);
    free(directory);

    if (replace_hash_in_hashchain(adf, parent_sector, 0, adf_hash_name((char*)dirname, adf->is_intl), directory_sector) != 1) {
        log_message(LOG_ERROR, "Failed to link recreated directory to parent.\n");
        goto cleanup;
    }
    adf_set_bam_block(adf, directory_sector, true);

    for (uint32_t sector = 2; sector < adf->num_sectors; ++sector) {
        uint32_t child_parent = 0;
        if (vector_find(&active_headers, sector) == -1 &&
            adf_get_file_or_dir_parent(adf, sector, &child_parent) == FN_OK &&
            child_parent == directory_sector) {
            adf_undelete_file(adf, NULL, directory_sector, sector);
        }
    }

    result = FN_OK;

cleanup:
    DirectoryEntries_free(&active_entries);
    vector_cleanup(&active_headers);
    return result;
}

void write_bcpl_string_to_block(uint8_t* block, size_t block_offset, const char* string, size_t max_length) {
    // Determine the string length (capped at max_length)
    uint8_t string_length = (strlen(string) < max_length) ? (uint8_t)strlen(string) : (uint8_t)max_length;

    // Write the length byte before the string
    block[block_offset - 1] = string_length;

    // Copy the string into the block
    memcpy(&block[block_offset], string, string_length);
}

int adf_rename_file(const ADF_File* adf, char* file_path, char* new_file_name, uint32_t force_header_sector) {
    char name[MAX_LFN_NAME_LENGTH + 1];
    int  header_sector = force_header_sector != -1 ? force_header_sector : adf_find_file_or_dir_header_block(adf, file_path);
    if (header_sector != -1) {
        if (show_verbose_messages) {
            printf("Sector %d: Found %s, renaming to %s...\n", header_sector, file_path, new_file_name);
        }

        int sector_type = adf_categorize_sector(adf, header_sector);
        if (sector_type == SECTOR_IS_FILE_HEADER || sector_type == SECTOR_IS_DIR_HEADER) {
            char source_path[MAX_PATH_LENGTH] = {0};
            char target_path[MAX_PATH_LENGTH];
            get_full_path(adf, header_sector, source_path);
            char* slash = strrchr(source_path, '/');
            if (slash)
                slash[1] = '\0';
            else
                source_path[0] = '\0';
            if (snprintf(target_path, sizeof(target_path), "%s%s", source_path, new_file_name) >= (int)sizeof(target_path)) {
                return FN_FAIL;
            }
            int target = adf_find_file_or_dir_header_block(adf, target_path);
            if (target != FN_FAIL && target != header_sector) {
                log_message(LOG_ERROR, "Target already exists: %s\n", target_path);
                return FN_FAIL;
            }
            if (adf->is_lnfs) {
                uint8_t new_hash_index = adf_hash_name(new_file_name, adf->is_intl);

                if (sector_type == SECTOR_IS_FILE_HEADER) {
                    LFNFileHeaderBlock* block = Block_new_sector(sizeof(LFNFileHeaderBlock), adf, header_sector);
                    lfn_parse_nac(block->NaC, sizeof(block->NaC), name, sizeof(name), NULL, 0);
                    uint8_t  hash_index = adf_hash_name(name, adf->is_intl);
                    uint32_t parent = swap_uint32_endian(block->parent);
                    uint32_t next_hash_chain = swap_uint32_endian(block->hash_chain);

                    if (lfn_set_nac_name(block->NaC, sizeof(block->NaC), new_file_name) != FN_OK) {
                        free(block);
                        return FN_FAIL;
                    }
                    if (new_hash_index != hash_index) {
                        block->hash_chain = 0;
                        replace_hash_in_hashchain(adf, parent, header_sector, hash_index, next_hash_chain);
                        adf_update_block(adf, header_sector, block);
                        replace_hash_in_hashchain(adf, parent, 0, new_hash_index, header_sector);
                    } else {
                        adf_update_block(adf, header_sector, block);
                    }
                    free(block);
                } else {
                    LFNDirectoryHeaderBlock* block = Block_new_sector(sizeof(LFNDirectoryHeaderBlock), adf, header_sector);
                    lfn_parse_nac(block->NaC, sizeof(block->NaC), name, sizeof(name), NULL, 0);
                    uint8_t  hash_index = adf_hash_name(name, adf->is_intl);
                    uint32_t parent = swap_uint32_endian(block->parent);
                    uint32_t next_hash_chain = swap_uint32_endian(block->hash_chain);

                    if (lfn_set_nac_name(block->NaC, sizeof(block->NaC), new_file_name) != FN_OK) {
                        free(block);
                        return FN_FAIL;
                    }
                    if (new_hash_index != hash_index) {
                        block->hash_chain = 0;
                        replace_hash_in_hashchain(adf, parent, header_sector, hash_index, next_hash_chain);
                        adf_update_block(adf, header_sector, block);
                        replace_hash_in_hashchain(adf, parent, 0, new_hash_index, header_sector);
                    } else {
                        adf_update_block(adf, header_sector, block);
                    }
                    free(block);
                }
                return FN_OK;
            }

            // calculate new hash of new filename
            uint8_t  new_hash_index = adf_hash_name(new_file_name, adf->is_intl);
            uint8_t* block = Block_new_sector(SECTOR_SIZE, adf, header_sector);
            get_string_with_length(&block[offsetof(FileHeaderBlock, filename)], offsetof(FileHeaderBlock, name_len), MAX_NAME_LENGTH, name);
            uint8_t hash_index = adf_hash_name(name, adf->is_intl);

            // if new_hash_index != hash_index - remove header_sector from hash_index chain and add header_sector to new_hash_index_chain
            if (new_hash_index != hash_index) {
                uint32_t parent = swap_uint32_ptr_endian(&block[offsetof(FileHeaderBlock, parent)]);
                uint32_t next_hash_chain = swap_uint32_ptr_endian(&block[offsetof(FileHeaderBlock, hash_chain)]);
                //  terminating hash_chain at current header as it will be appended to the end of other hash chain
                uint32_t zero = 0;
                memcpy(&block[offsetof(FileHeaderBlock, hash_chain)], &zero, sizeof(zero));
                // if there is pointer to this sector in parent, replace it with next hash chain or terminate chain
                replace_hash_in_hashchain(adf, parent, header_sector, hash_index, next_hash_chain);
                // add pointer to this sector in new hash index
                replace_hash_in_hashchain(adf, parent, 0, new_hash_index, header_sector);
            }

            // replace old name with new name
            int name_offset = sector_type == SECTOR_IS_FILE_HEADER
                                  ? offsetof(FileHeaderBlock, filename)
                                  : offsetof(DirectoryHeaderBlock, dirname);
            write_bcpl_string_to_block(block, name_offset, new_file_name, MAX_NAME_LENGTH);
            adf_update_block(adf, header_sector, block);

            free(block);
        } else {
            if (show_messages) {
                log_message(LOG_ERROR, "File/dir not found.\n");
            }
            return FN_FAIL;
        }
    } else {
        if (show_messages) {
            log_message(LOG_ERROR, "File/dir not found.\n");
        }
        return FN_FAIL;
    }
    return FN_OK;
}

static int amiga_time_is_after(uint32_t days1, uint32_t mins1, uint32_t ticks1,
                               uint32_t days2, uint32_t mins2, uint32_t ticks2) {
    return days1 > days2 ||
           (days1 == days2 && mins1 > mins2) ||
           (days1 == days2 && mins1 == mins2 && ticks1 > ticks2);
}

int adf_fix_dates(const ADF_File* adf) {
    char date[DATE_LENGTH + 1];
    char name[MAX_NAME_LENGTH + 1] = {0};
    char path[MAX_PATH_LENGTH] = {0};

    if (adf->rootblock_sector == -1) {
        return FN_FAIL;
    }

    RootBlock* rootblock = Block_new_sector(sizeof(RootBlock), adf, adf->rootblock_sector);

    uint32_t root_r_days = swap_uint32_endian(rootblock->r_days);
    uint32_t root_r_mins = swap_uint32_endian(rootblock->r_mins);
    uint32_t root_r_ticks = swap_uint32_endian(rootblock->r_ticks);
    uint32_t root_v_days = swap_uint32_endian(rootblock->v_days);
    uint32_t root_v_mins = swap_uint32_endian(rootblock->v_mins);
    uint32_t root_v_ticks = swap_uint32_endian(rootblock->v_ticks);
    int      root_r_valid = validate_amiga_time(root_r_days, root_r_mins, root_r_ticks);
    int      root_v_valid = validate_amiga_time(root_v_days, root_v_mins, root_v_ticks);
    int      root_dates_changed = 0;

    for (uint32_t sector = 0; sector < adf->num_sectors; ++sector) {
        if (sector < 2) {
            continue;
        }
        int sector_type = adf_categorize_sector(adf, sector);
        if (sector_type == SECTOR_IS_DIR_HEADER) {
            DirectoryHeaderBlockN* dir = DirectoryHeaderBlock_new(adf, sector);
            if (dir == NULL) {
                continue;
            }

            uint32_t days = swap_uint32_endian(dir->days);
            uint32_t mins = swap_uint32_endian(dir->mins);
            uint32_t ticks = swap_uint32_endian(dir->ticks);
            if (validate_amiga_time(days, mins, ticks)) {
                if (!root_v_valid || amiga_time_is_after(days, mins, ticks, root_v_days, root_v_mins, root_v_ticks)) {
                    root_v_days = days;
                    root_v_mins = mins;
                    root_v_ticks = ticks;
                    root_v_valid = 1;
                    root_dates_changed = 1;
                }
                if (swap_uint32_endian(dir->parent) == (uint32_t)adf->rootblock_sector &&
                    (!root_r_valid || amiga_time_is_after(days, mins, ticks, root_r_days, root_r_mins, root_r_ticks))) {
                    root_r_days = days;
                    root_r_mins = mins;
                    root_r_ticks = ticks;
                    root_r_valid = 1;
                    root_dates_changed = 1;
                }
            }

            free(dir);
        } else if (sector_type == SECTOR_IS_FILE_HEADER) {
            FileHeaderBlockN* fh = FileHeaderBlock_new(adf, sector);
            if (fh == NULL) {
                continue;
            }

            uint32_t days = swap_uint32_endian(fh->days);
            uint32_t mins = swap_uint32_endian(fh->mins);
            uint32_t ticks = swap_uint32_endian(fh->ticks);
            if (validate_amiga_time(days, mins, ticks)) {
                if (!root_v_valid || amiga_time_is_after(days, mins, ticks, root_v_days, root_v_mins, root_v_ticks)) {
                    root_v_days = days;
                    root_v_mins = mins;
                    root_v_ticks = ticks;
                    root_v_valid = 1;
                    root_dates_changed = 1;
                }
                if (swap_uint32_endian(fh->parent) == (uint32_t)adf->rootblock_sector &&
                    (!root_r_valid || amiga_time_is_after(days, mins, ticks, root_r_days, root_r_mins, root_r_ticks))) {
                    root_r_days = days;
                    root_r_mins = mins;
                    root_r_ticks = ticks;
                    root_r_valid = 1;
                    root_dates_changed = 1;
                }
            }

            free(fh);
        }
    }

    if (!root_r_valid) {
        if (root_v_valid) {
            root_r_days = root_v_days;
            root_r_mins = root_v_mins;
            root_r_ticks = root_v_ticks;
        } else {
            AmigaTime now = get_current_amiga_time();
            root_r_days = now.days;
            root_r_mins = now.mins;
            root_r_ticks = now.ticks;
        }
        root_dates_changed = 1;
    }
    if (!root_v_valid) {
        root_v_days = root_r_days;
        root_v_mins = root_r_mins;
        root_v_ticks = root_r_ticks;
        root_dates_changed = 1;
    }

    if (root_dates_changed) {
        rootblock->r_days = swap_uint32_endian(root_r_days);
        rootblock->r_mins = swap_uint32_endian(root_r_mins);
        rootblock->r_ticks = swap_uint32_endian(root_r_ticks);
        rootblock->v_days = swap_uint32_endian(root_v_days);
        rootblock->v_mins = swap_uint32_endian(root_v_mins);
        rootblock->v_ticks = swap_uint32_endian(root_v_ticks);
        adf_update_block(adf, adf->rootblock_sector, rootblock);
    }

    for (uint32_t sector = 2; sector < adf->num_sectors; ++sector) {
        int sector_type = adf_categorize_sector(adf, sector);
        if (sector_type == SECTOR_IS_DIR_HEADER) {
            DirectoryHeaderBlockN* dir = DirectoryHeaderBlock_new(adf, sector);
            if (dir == NULL) {
                continue;
            }
            if (!validate_amiga_time(swap_uint32_endian(dir->days), swap_uint32_endian(dir->mins), swap_uint32_endian(dir->ticks))) {
                datetime_to_string(dir->days, dir->mins, dir->ticks, date);
                strncpy(name, dir->dirname, sizeof(name) - 1);
                name[sizeof(name) - 1] = '\0';
                get_full_path(adf, sector, path);

                if (show_messages) {
                    printf("Directory: %s - incorrect date: %s\n", path, date);
                }

                if (adf->is_lnfs) {
                    LFNDirectoryHeaderBlock* raw_dir = Block_new_sector(sizeof(*raw_dir), adf, sector);
                    raw_dir->days = swap_uint32_endian(root_r_days);
                    raw_dir->mins = swap_uint32_endian(root_r_mins);
                    raw_dir->ticks = swap_uint32_endian(root_r_ticks);
                    adf_update_block(adf, sector, raw_dir);
                    free(raw_dir);
                } else {
                    DirectoryHeaderBlock* raw_dir = Block_new_sector(sizeof(*raw_dir), adf, sector);
                    raw_dir->days = swap_uint32_endian(root_r_days);
                    raw_dir->mins = swap_uint32_endian(root_r_mins);
                    raw_dir->ticks = swap_uint32_endian(root_r_ticks);
                    adf_update_block(adf, sector, raw_dir);
                    free(raw_dir);
                }
            }
            free(dir);
        } else if (sector_type == SECTOR_IS_FILE_HEADER) {
            FileHeaderBlockN* fh = FileHeaderBlock_new(adf, sector);
            if (fh == NULL) {
                continue;
            }
            if (!validate_amiga_time(swap_uint32_endian(fh->days), swap_uint32_endian(fh->mins), swap_uint32_endian(fh->ticks))) {
                datetime_to_string(fh->days, fh->mins, fh->ticks, date);
                strncpy(name, fh->filename, sizeof(name) - 1);
                name[sizeof(name) - 1] = '\0';
                get_full_path(adf, sector, path);

                if (show_messages) {
                    printf("File: %s - incorrect date: %s\n", path, date);
                }

                if (adf->is_lnfs) {
                    LFNFileHeaderBlock* raw_fh = Block_new_sector(sizeof(*raw_fh), adf, sector);
                    raw_fh->days = swap_uint32_endian(root_v_days);
                    raw_fh->mins = swap_uint32_endian(root_v_mins);
                    raw_fh->ticks = swap_uint32_endian(root_v_ticks);
                    adf_update_block(adf, sector, raw_fh);
                    free(raw_fh);
                } else {
                    FileHeaderBlock* raw_fh = Block_new_sector(sizeof(*raw_fh), adf, sector);
                    raw_fh->days = swap_uint32_endian(root_v_days);
                    raw_fh->mins = swap_uint32_endian(root_v_mins);
                    raw_fh->ticks = swap_uint32_endian(root_v_ticks);
                    adf_update_block(adf, sector, raw_fh);
                    free(raw_fh);
                }
            }
            free(fh);
        }
    }

    free(rootblock);
    return FN_OK;
}

void adf_update_block(const ADF_File* adf, uint32_t sector_number, void* block) {
    // update block & checksum
    adf_fix_block_checksum((uint8_t*)block, CHECKSUM_POSITION_IN_COMMON_BLOCK);
    Block_write(block, SECTOR_SIZE, &adf->data[sector_number * SECTOR_SIZE]);
}

void adf_get_date(const ADF_File* adf, char* amiga_file_path) {
    char date[DATE_LENGTH + 1];
    int  header_sector = adf_find_file_or_dir_header_block(adf, amiga_file_path);
    // int result = FN_FAIL;

    if (header_sector != -1) {
        if (show_verbose_messages) {
            printf("Found %s in sector %d...\n", amiga_file_path, header_sector);
        }

        int sector_type = adf_categorize_sector(adf, header_sector);

        if (sector_type == SECTOR_IS_FILE_HEADER) {
            if (adf->is_lnfs) {
                LFNFileHeaderBlock* fh = Block_new_sector(sizeof(LFNFileHeaderBlock), adf, header_sector);
                datetime_to_string(fh->days, fh->mins, fh->ticks, date);
                free(fh);
            } else {
                FileHeaderBlock* fh = Block_new_sector(sizeof(FileHeaderBlock), adf, header_sector);
                datetime_to_string(fh->days, fh->mins, fh->ticks, date);
                free(fh);
            }
        } else if (sector_type == SECTOR_IS_DIR_HEADER) {
            if (adf->is_lnfs) {
                LFNDirectoryHeaderBlock* dh = Block_new_sector(sizeof(LFNDirectoryHeaderBlock), adf, header_sector);
                datetime_to_string(dh->days, dh->mins, dh->ticks, date);
                free(dh);
            } else {
                DirectoryHeaderBlock* dh = Block_new_sector(sizeof(DirectoryHeaderBlock), adf, header_sector);
                datetime_to_string(dh->days, dh->mins, dh->ticks, date);
                free(dh);
            }
        }

        printf("%s\n", date);
    } else {
        printf("File/dir not found.\n");
    }
}

int adf_set_date(const ADF_File* adf, char* amiga_file_path, char* new_date) {
    char date[DATE_LENGTH + 1];
    int  header_sector = adf_find_file_or_dir_header_block(adf, amiga_file_path);
    int  result = FN_FAIL;

    uint32_t days = 0, mins = 0, ticks = 0;

    if (!string_to_datetime(new_date, &days, &mins, &ticks)) {
        log_message(LOG_ERROR, "Invalid date. Expected DD.MM.YYYY or DD.MM.YYYY HH:MM:SS[.XX].\n");
        return FN_FAIL;
    }

    if (header_sector != -1) {
        if (show_verbose_messages) {
            printf("Found %s in sector %d...\n", amiga_file_path, header_sector);
        }

        int sector_type = adf_categorize_sector(adf, header_sector);

        if (sector_type == SECTOR_IS_FILE_HEADER) {
            if (adf->is_lnfs) {
                LFNFileHeaderBlock* fh = Block_new_sector(sizeof(LFNFileHeaderBlock), adf, header_sector);
                fh->days = swap_uint32_endian(days);
                fh->mins = swap_uint32_endian(mins);
                fh->ticks = swap_uint32_endian(ticks);
                adf_update_block(adf, header_sector, fh);
                free(fh);
            } else {
                FileHeaderBlock* fh = Block_new_sector(sizeof(FileHeaderBlock), adf, header_sector);
                fh->days = swap_uint32_endian(days);
                fh->mins = swap_uint32_endian(mins);
                fh->ticks = swap_uint32_endian(ticks);
                adf_update_block(adf, header_sector, fh);
                free(fh);
            }
            result = FN_OK;
        } else if (sector_type == SECTOR_IS_DIR_HEADER) {
            if (adf->is_lnfs) {
                LFNDirectoryHeaderBlock* dh = Block_new_sector(sizeof(LFNDirectoryHeaderBlock), adf, header_sector);
                dh->days = swap_uint32_endian(days);
                dh->mins = swap_uint32_endian(mins);
                dh->ticks = swap_uint32_endian(ticks);
                adf_update_block(adf, header_sector, dh);
                free(dh);
            } else {
                DirectoryHeaderBlock* dh = Block_new_sector(sizeof(DirectoryHeaderBlock), adf, header_sector);
                dh->days = swap_uint32_endian(days);
                dh->mins = swap_uint32_endian(mins);
                dh->ticks = swap_uint32_endian(ticks);
                adf_update_block(adf, header_sector, dh);
                free(dh);
            }
            result = FN_OK;
        }
    }
    return result;
}

static void apply_protection_attributes(uint32_t* protection, const char* attributes) {
    ProtectionFlags flags = decode_protection_flags(swap_uint32_endian(*protection));
    bool            enabled = attributes[0] != '-';

    for (const char* attribute = attributes + (attributes[0] == '+' || attributes[0] == '-'); *attribute; ++attribute) {
        switch (*attribute) {
            case 'h':
                flags.is_hold = enabled;
                break;
            case 's':
                flags.is_script = enabled;
                break;
            case 'p':
                flags.is_pure = enabled;
                break;
            case 'a':
                flags.is_archived = enabled;
                break;
            case 'r':
                flags.is_readable = enabled;
                break;
            case 'w':
                flags.is_writable = enabled;
                break;
            case 'e':
                flags.is_executable = enabled;
                break;
            case 'd':
                flags.is_deletable = enabled;
                break;
        }
    }

    *protection = swap_uint32_endian(encode_protection_flags(flags));
}

int adf_set_comment(const ADF_File* adf, char* amiga_file_path, const char* comment) {
    int header_sector = adf_find_file_or_dir_header_block(adf, amiga_file_path);
    if (header_sector == -1) {
        printf("File/dir not found.\n");
        return FN_FAIL;
    }

    int    sector_type = adf_categorize_sector(adf, header_sector);
    size_t comment_length = strlen(comment);

    if (adf->is_lnfs && (sector_type == SECTOR_IS_FILE_HEADER || sector_type == SECTOR_IS_DIR_HEADER)) {
        void*     header = NULL;
        char*     nac = NULL;
        size_t    nac_size = 0;
        uint32_t* comment_block = NULL;

        if (sector_type == SECTOR_IS_FILE_HEADER) {
            LFNFileHeaderBlock* lfn_header = Block_new_sector(sizeof(LFNFileHeaderBlock), adf, header_sector);
            header = lfn_header;
            nac = lfn_header->NaC;
            nac_size = sizeof(lfn_header->NaC);
            comment_block = &lfn_header->comment_block;
        } else {
            LFNDirectoryHeaderBlock* lfn_header = Block_new_sector(sizeof(LFNDirectoryHeaderBlock), adf, header_sector);
            header = lfn_header;
            nac = lfn_header->NaC;
            nac_size = sizeof(lfn_header->NaC);
            comment_block = &lfn_header->comment_block;
        }

        if ((uint8_t)nac[0] + 2 > nac_size) {
            free(header);
            return FN_FAIL;
        }

        uint32_t old_comment_sector = swap_uint32_endian(*comment_block);
        int      old_comment_owned = 0;
        int      old_comment_reusable = 0;

        if (old_comment_sector != 0 && adf_is_sector_num_valid_quiet(adf, old_comment_sector, 2)) {
            CommentBlock* old_comment = Block_new_sector(sizeof(CommentBlock), adf, old_comment_sector);
            old_comment_owned = swap_uint32_endian(old_comment->type) == T_COMMENT &&
                                swap_uint32_endian(old_comment->header_key) == old_comment_sector &&
                                swap_uint32_endian(old_comment->entry_header_key) == (uint32_t)header_sector;
            old_comment_reusable = old_comment_owned &&
                                   adf_is_block_checksum_valid(adf->data + old_comment_sector * SECTOR_SIZE,
                                                               CHECKSUM_POSITION_IN_COMMON_BLOCK);
            free(old_comment);
        }

        if (lfn_set_nac_comment(nac, nac_size, comment) == FN_OK) {
            *comment_block = 0;
            adf_update_block(adf, header_sector, header);
            free(header);

            if (old_comment_owned) {
                adf_set_bam_block(adf, old_comment_sector, false);
                adf_wipe_sector(adf, old_comment_sector);
            }
            return FN_OK;
        }

        uint32_t comment_sector = old_comment_reusable ? old_comment_sector : 0;
        if (comment_sector == 0) {
            vector_t free_sectors;
            vector_init(&free_sectors);
            if (adf_get_free_sectors(adf, &free_sectors, 1) != 1) {
                vector_cleanup(&free_sectors);
                free(header);
                return FN_FAIL;
            }
            comment_sector = free_sectors.data[0];
            vector_cleanup(&free_sectors);
        }

        CommentBlock* new_comment = CommentBlock_create(comment_sector, (uint32_t)header_sector, comment);
        adf_set_bam_block(adf, comment_sector, true);
        adf_update_block(adf, comment_sector, new_comment);
        free(new_comment);

        *comment_block = swap_uint32_endian(comment_sector);
        adf_update_block(adf, header_sector, header);
        free(header);

        if (old_comment_owned && old_comment_sector != comment_sector) {
            adf_set_bam_block(adf, old_comment_sector, false);
            adf_wipe_sector(adf, old_comment_sector);
        }
        return FN_OK;
    } else if (sector_type == SECTOR_IS_FILE_HEADER) {
        FileHeaderBlock* header = Block_new_sector(sizeof(FileHeaderBlock), adf, header_sector);
        memset(header->comment, 0, sizeof(header->comment));
        memcpy(header->comment, comment, comment_length);
        header->comm_len = (uint8_t)comment_length;
        adf_update_block(adf, header_sector, header);
        free(header);
    } else if (sector_type == SECTOR_IS_DIR_HEADER) {
        DirectoryHeaderBlock* header = Block_new_sector(sizeof(DirectoryHeaderBlock), adf, header_sector);
        memset(header->comment, 0, sizeof(header->comment));
        memcpy(header->comment, comment, comment_length);
        header->comm_len = (uint8_t)comment_length;
        adf_update_block(adf, header_sector, header);
        free(header);
    } else {
        return FN_FAIL;
    }

    return FN_OK;
}

int adf_set_protection(const ADF_File* adf, char* amiga_file_path, const char* attributes) {
    int header_sector = adf_find_file_or_dir_header_block(adf, amiga_file_path);
    if (header_sector == -1) {
        printf("File/dir not found.\n");
        return FN_FAIL;
    }

    int sector_type = adf_categorize_sector(adf, header_sector);
    if (sector_type == SECTOR_IS_FILE_HEADER) {
        if (adf->is_lnfs) {
            LFNFileHeaderBlock* header = Block_new_sector(sizeof(LFNFileHeaderBlock), adf, header_sector);
            apply_protection_attributes(&header->protect, attributes);
            adf_update_block(adf, header_sector, header);
            free(header);
        } else {
            FileHeaderBlock* header = Block_new_sector(sizeof(FileHeaderBlock), adf, header_sector);
            apply_protection_attributes(&header->protect, attributes);
            adf_update_block(adf, header_sector, header);
            free(header);
        }
    } else if (sector_type == SECTOR_IS_DIR_HEADER) {
        if (adf->is_lnfs) {
            LFNDirectoryHeaderBlock* header = Block_new_sector(sizeof(LFNDirectoryHeaderBlock), adf, header_sector);
            apply_protection_attributes(&header->protect, attributes);
            adf_update_block(adf, header_sector, header);
            free(header);
        } else {
            DirectoryHeaderBlock* header = Block_new_sector(sizeof(DirectoryHeaderBlock), adf, header_sector);
            apply_protection_attributes(&header->protect, attributes);
            adf_update_block(adf, header_sector, header);
            free(header);
        }
    } else {
        return FN_FAIL;
    }

    return FN_OK;
}

int adf_set_disk_time(ADF_File* adf, const char* field, const AmigaTime* timestamp) {
    if (!adf || !timestamp || adf->rootblock_sector == -1) {
        return FN_FAIL;
    }

    RootBlock* rootblock = Block_new_sector(sizeof(RootBlock), adf, adf->rootblock_sector);
    if (strcmp(field, "created") == 0) {
        rootblock->c_days = swap_uint32_endian(timestamp->days);
        rootblock->c_mins = swap_uint32_endian(timestamp->mins);
        rootblock->c_ticks = swap_uint32_endian(timestamp->ticks);
    } else if (strcmp(field, "modified") == 0) {
        rootblock->v_days = swap_uint32_endian(timestamp->days);
        rootblock->v_mins = swap_uint32_endian(timestamp->mins);
        rootblock->v_ticks = swap_uint32_endian(timestamp->ticks);
    } else if (strcmp(field, "root-modified") == 0) {
        rootblock->r_days = swap_uint32_endian(timestamp->days);
        rootblock->r_mins = swap_uint32_endian(timestamp->mins);
        rootblock->r_ticks = swap_uint32_endian(timestamp->ticks);
    } else {
        free(rootblock);
        return FN_FAIL;
    }

    adf_update_block(adf, adf->rootblock_sector, rootblock);
    free(rootblock);
    return FN_OK;
}

void BootblockMemBlock_print(const void* a) {
    const BootblockMemBlock* b = (const BootblockMemBlock*)a;
    printf("{offset: 0x%x, size: 0x%x, data: 0x%x}", b->disk_offset, b->block_size, b->data_address);
}

static void append_bootblock_memblock(struct_vector_t* memblocks, uint32_t block_size, uint32_t disk_offset, uint32_t data_address) {
    BootblockMemBlock block = {block_size, disk_offset, data_address};
    struct_vector_push(memblocks, &block);
}

static int find_table_driven_io_request(const uint8_t* buffer, size_t size, size_t* table_offset) {
    for (size_t i = 0; i + 4 <= size; ++i) {
        if (buffer[i] != 0x41 || buffer[i + 1] != 0xFA) {
            continue;
        }

        int16_t displacement = (int16_t)swap_uint16_ptr_endian(&buffer[i + 2]);
        int     table = (int)i + 2 + displacement;
        if (table < 0 || (size_t)table + 12 > size) {
            continue;
        }

        size_t sequence_end = i + 4 + 12;
        for (size_t j = i + 4; j + 12 <= size && j < sequence_end + 32; ++j) {
            if (buffer[j] != 0x23 || buffer[j + 1] != 0x58 || buffer[j + 2] != 0x00 || buffer[j + 3] != 0x24 ||
                buffer[j + 4] != 0x23 || buffer[j + 5] != 0x58 || buffer[j + 6] != 0x00 || buffer[j + 7] != 0x28 ||
                buffer[j + 8] != 0x23 || buffer[j + 9] != 0x58 || buffer[j + 10] != 0x00 || buffer[j + 11] != 0x2C) {
                continue;
            }

            for (size_t k = j + 12; k + 4 <= size && k < j + 64; ++k) {
                if (buffer[k] == 0x4E && buffer[k + 1] == 0xAE &&
                    swap_uint16_ptr_endian(&buffer[k + 2]) == JSR_PARAM) {
                    *table_offset = (size_t)table;
                    return 1;
                }
            }
        }
    }

    return 0;
}

static void extract_table_driven_blocks(const uint8_t* buffer, size_t size, size_t table_offset, struct_vector_t* memblocks) {
    for (size_t offset = table_offset; offset + 12 <= size; offset += 12) {
        uint32_t block_size = swap_uint32_ptr_endian(&buffer[offset]);
        if (block_size == 0) {
            return;
        }

        uint32_t data_address = swap_uint32_ptr_endian(&buffer[offset + 4]);
        uint32_t disk_offset = swap_uint32_ptr_endian(&buffer[offset + 8]);
        if (block_size % SECTOR_SIZE != 0 || disk_offset % SECTOR_SIZE != 0) {
            return;
        }

        append_bootblock_memblock(memblocks, block_size, disk_offset, data_address);
    }
}

void extract_blocks_2(uint8_t* buffer, size_t size, struct_vector_t* memblocks) {
    if (!buffer || !memblocks || (size >= SECTOR_SIZE && find_repeating_string_pattern_in_sector(buffer, (char[SECTOR_SIZE + 1]){0}) != 0)) {
        return;
    }

    size_t table_offset = 0;
    if (find_table_driven_io_request(buffer, size, &table_offset)) {
        extract_table_driven_blocks(buffer, size, table_offset, memblocks);
    }

    size_t   i = 0;
    uint32_t block_size = 0, disk_offset = 0, data_address = 0;
    int      has_size = 0, has_offset = 0, has_data = 0;

    while (i + 8 <= size) {                                // Ensure we don't read past buffer
        if (buffer[i] == 0x23 && buffer[i + 1] == 0x7C) {  // MOVE.L #imm
            uint16_t offset = swap_uint16_ptr_endian(&buffer[i + 6]);
            uint32_t value = swap_uint32_ptr_endian(&buffer[i + 2]);

            if (offset == 0x24) {  // Found block size
                block_size = value;
                has_size = 1;
            } else if (offset == 0x28) {
                data_address = value;
                has_data = 1;
            } else if (offset == 0x2C) {
                disk_offset = value;
                has_offset = 1;
            }
            i += 8;  // Move to next instruction
        } else if (buffer[i] == 0x4E && buffer[i + 1] == 0xAE &&
                   buffer[i + 2] == 0xFE && buffer[i + 3] == 0x38) {  // JSR -$1C8
            if (has_size && has_offset && has_data && block_size > 0 &&
                block_size % SECTOR_SIZE == 0 && disk_offset % SECTOR_SIZE == 0) {
                append_bootblock_memblock(memblocks, block_size, disk_offset, data_address);
            }
            // Reset for next block
            has_size = 0;
            has_offset = 0;
            has_data = 0;
            block_size = 0;
            disk_offset = 0;
            data_address = 0;
            i += 4;  // Move past JSR instruction
        } else {
            i++;
        }
    }
}

void adf_get_bootblock_sectors(const ADF_File* adf, vector_t* sectors) {
    if (!adf || !adf->data || !sectors || adf->num_sectors <= 2 || adf->filesize < SECTOR_SIZE * 2) {
        return;
    }

    struct_vector_t memblocks;
    struct_vector_init(&memblocks, sizeof(BootblockMemBlock));
    extract_blocks_2(adf->data, SECTOR_SIZE * 2, &memblocks);

    for (size_t i = 0; i < memblocks.size; ++i) {
        const BootblockMemBlock* block = (const BootblockMemBlock*)struct_vector_get(&memblocks, i);
        if (block->disk_offset > adf->filesize || block->block_size > adf->filesize - block->disk_offset) {
            continue;
        }

        size_t end_offset = (size_t)block->disk_offset + block->block_size;
        if (end_offset <= SECTOR_SIZE * 2) {
            continue;
        }

        size_t first_sector = block->disk_offset / SECTOR_SIZE;
        size_t last_sector = (end_offset - 1) / SECTOR_SIZE;
        if (first_sector < 2) {
            first_sector = 2;
        }
        if (last_sector >= adf->num_sectors) {
            last_sector = adf->num_sectors - 1;
        }

        for (size_t sector = first_sector; sector <= last_sector; ++sector) {
            vector_push_distinct(sectors, (uint32_t)sector);
        }
    }

    struct_vector_cleanup(&memblocks);
}

int compare_field_with_sectors_array(uint32_t sector, size_t* counter, uint32_t field, char* field_name, vector_t* sectors, int sector_type) {
    uint32_t field_be = swap_uint32_endian(field);
    int      found_index = vector_find(sectors, field_be);
    if (found_index != -1) {
        print_sector(sector, *counter, PRINT_MODE_SECTOR, "[%s%s%s] field %s%s%s points to sector %s%u%s\n",
                     C_BLK, get_sector_category_name(sector_type), C_RST,
                     C_LBL, field_name, C_RST,
                     C_SEC, sectors->data[found_index], C_RST);
        (*counter)++;
    }
}

int compare_hashtable_with_sectors_array(uint32_t sector, size_t* counter, uint32_t* hashtable, size_t hashtable_size, char* field_name, vector_t* sectors, int sector_type) {
    for (size_t i = 0; i < hashtable_size; ++i) {
        uint32_t hash_value = swap_uint32_endian(hashtable[i]);

        int found_index = vector_find(sectors, hash_value);
        if (found_index != -1) {
            print_sector(sector, *counter, PRINT_MODE_SECTOR, "[%s%s%s] hash table %s%s%s[%s%d%s] points to sector %s%u%s\n",
                         C_BLK, get_sector_category_name(sector_type), C_RST,
                         C_LBL, field_name, C_RST,
                         C_LBL, i, C_RST,
                         C_SEC, sectors->data[found_index], C_RST);
            (*counter)++;
        }
    }
}

void adf_find_sector_references(const ADF_File* adf, vector_t* sectors) {
    size_t counter = 0;
    for (uint32_t sector = 2; sector < adf->num_sectors; ++sector) {
        int sector_type = adf_categorize_sector(adf, sector);

        if (sector_type == SECTOR_IS_OFS_DATA) {
            DataBlockOFS* b = Block_new_sector_verify(sizeof(DataBlockOFS), adf, sector, SECTOR_IS_OFS_DATA);
            if (b != NULL) {
                compare_field_with_sectors_array(sector, &counter, b->header_key, "header_key", sectors, sector_type);
                compare_field_with_sectors_array(sector, &counter, b->next_data, "next_data", sectors, sector_type);
                free(b);
            }
        } else if (sector_type == SECTOR_IS_ROOTBLOCK) {
            RootBlock* b = Block_new_sector_verify(sizeof(RootBlock), adf, sector, SECTOR_IS_ROOTBLOCK);
            if (b != NULL) {
                compare_field_with_sectors_array(sector, &counter, b->extension, "extension", sectors, sector_type);
                compare_hashtable_with_sectors_array(sector, &counter, b->bm_pages, BAM_PAGES_SIZE, "bm_pages", sectors, sector_type);
                compare_hashtable_with_sectors_array(sector, &counter, b->ht, HASH_TABLE_SIZE, "bm_pages", sectors, sector_type);
                free(b);
            }
        } else if (sector_type == SECTOR_IS_FILE_HEADER) {
            FileHeaderBlock* b = Block_new_sector_verify(sizeof(FileHeaderBlock), adf, sector, SECTOR_IS_FILE_HEADER);
            if (b != NULL) {
                compare_field_with_sectors_array(sector, &counter, b->header_key, "header_key", sectors, sector_type);
                compare_field_with_sectors_array(sector, &counter, b->first_data, "first_data", sectors, sector_type);
                compare_field_with_sectors_array(sector, &counter, b->next_link, "next_link", sectors, sector_type);
                compare_field_with_sectors_array(sector, &counter, b->hash_chain, "hash_chain", sectors, sector_type);
                compare_field_with_sectors_array(sector, &counter, b->parent, "parent", sectors, sector_type);
                compare_field_with_sectors_array(sector, &counter, b->extension, "extension", sectors, sector_type);

                compare_hashtable_with_sectors_array(sector, &counter, b->data_blocks, HASH_TABLE_SIZE, "data_blocks", sectors, sector_type);
                free(b);
            }
        } else if (sector_type == SECTOR_IS_DIR_HEADER) {
            DirectoryHeaderBlock* b = Block_new_sector_verify(sizeof(DirectoryHeaderBlock), adf, sector, SECTOR_IS_DIR_HEADER);
            if (b != NULL) {
                compare_field_with_sectors_array(sector, &counter, b->header_key, "header_key", sectors, sector_type);
                compare_field_with_sectors_array(sector, &counter, b->next_link, "next_link", sectors, sector_type);
                compare_field_with_sectors_array(sector, &counter, b->hash_chain, "hash_chain", sectors, sector_type);
                compare_field_with_sectors_array(sector, &counter, b->parent, "parent", sectors, sector_type);
                compare_field_with_sectors_array(sector, &counter, b->extension, "extension", sectors, sector_type);

                compare_hashtable_with_sectors_array(sector, &counter, b->ht, HASH_TABLE_SIZE, "ht", sectors, sector_type);
                free(b);
            }
        } else if (sector_type == SECTOR_IS_FILE_EXTENSION_BLOCK) {
            FileExtensionBlock* b = Block_new_sector_verify(sizeof(FileExtensionBlock), adf, sector, SECTOR_IS_FILE_EXTENSION_BLOCK);
            if (b != NULL) {
                compare_field_with_sectors_array(sector, &counter, b->header_key, "header_key", sectors, sector_type);
                compare_field_with_sectors_array(sector, &counter, b->parent, "parent", sectors, sector_type);
                compare_field_with_sectors_array(sector, &counter, b->extension, "extension", sectors, sector_type);

                compare_hashtable_with_sectors_array(sector, &counter, b->data_blocks, HASH_TABLE_SIZE, "data_blocks", sectors, sector_type);
                free(b);
            }
        } else if (sector_type == SECTOR_IS_DIR_HARDLINK || sector_type == SECTOR_IS_FILE_HARDLINK) {
            HardLink* b = Block_new_sector_verify(sizeof(HardLink), adf, sector, sector_type);
            if (b != NULL) {
                compare_field_with_sectors_array(sector, &counter, b->header_key, "header_key", sectors, sector_type);
                compare_field_with_sectors_array(sector, &counter, b->parent, "parent", sectors, sector_type);
                compare_field_with_sectors_array(sector, &counter, b->real_entry, "real_entry", sectors, sector_type);
                compare_field_with_sectors_array(sector, &counter, b->next_link, "next_link", sectors, sector_type);
                compare_field_with_sectors_array(sector, &counter, b->hash_chain, "hash_chain", sectors, sector_type);

                free(b);
            }
        } else if (sector_type == SECTOR_IS_SOFTLINK) {
            SoftLink* b = Block_new_sector_verify(sizeof(SoftLink), adf, sector, sector_type);
            if (b != NULL) {
                compare_field_with_sectors_array(sector, &counter, b->header_key, "header_key", sectors, sector_type);
                compare_field_with_sectors_array(sector, &counter, b->parent, "parent", sectors, sector_type);
                compare_field_with_sectors_array(sector, &counter, b->hash_chain, "hash_chain", sectors, sector_type);

                free(b);
            }
        }
    }
}

char* adf_get_entry_name_at_sector_with_entries(DirectoryEntries* entries, uint32_t sector) {
    if (entries->size == 0) {
        return NULL;
    }
    DirectoryEntry* de = DirectoryEntries_find_by_sector(entries, sector);
    return de != NULL ? de->path : NULL;
}

char* adf_get_entry_name_at_sector(const ADF_File* adf, uint32_t sector) {
    static char      entry_name[MAX_PATH_LENGTH + 1] = {0};
    DirectoryEntries entries;
    DirectoryEntries_init(&entries);
    DirFlags dir_flags = {
      .show_sectors = 1};

    if (adf->rootblock_sector) {
        adf_get_dir_light(adf, NULL, &entries, &dir_flags);
        char* name = adf_get_entry_name_at_sector_with_entries(&entries, sector);
        if (name != NULL) {
            strcat(entry_name, name);
        } else {
            entry_name[0] = '\0';
        }
    }

    DirectoryEntries_free(&entries);
    return entry_name;
}

char* adf_get_header_name_at_sector(const ADF_File* adf, uint32_t sector) {
    static char path[MAX_PATH_LENGTH + 3] = {0};
    get_parent_dir_path(adf, sector, path, 0);
    return path;
}

void collect_entries_from_sector(const ADF_File* adf, uint32_t sector, const SearchPattern* path_matcher, DirectoryEntries* entries, DirFlags* dir_flags) {
    // char dirname[MAX_NAME_LENGTH + 1] = {0};
    // char filename[MAX_NAME_LENGTH + 1] = {0};
    // char path[MAX_PATH_LENGTH] = {0};

    if (debug) {
        printf("Collecting entries from sector %d\n", sector);
    }

    int sector_type = adf_categorize_sector(adf, sector);
    if (sector_type == SECTOR_IS_ROOTBLOCK) {
        RootBlock* root_block = Block_new_sector(sizeof(RootBlock), adf, sector);

        if (!vector_push_distinct(&entries->used_blocks, sector)) {
            if (debug) {
                log_message(LOG_WARNING, "Sector %d: Sector already visited, possible loop detected!\n", sector);
            }
        } else {
            collect_entries_from_hash_table(adf, sector, root_block->ht, path_matcher, entries, dir_flags);
        }

        free(root_block);
    } else if (sector_type == SECTOR_IS_DIR_HEADER && !adf->is_lnfs) {
        adf_get_dir_process_dir_header(adf, sector, path_matcher, entries, NULL, dir_flags);
        DirectoryHeaderBlock* dir = Block_new_sector(sizeof(DirectoryHeaderBlock), adf, sector);

        collect_entries_from_hash_table(adf, sector, dir->ht, path_matcher, entries, dir_flags);

        // prevent loop
        uint32_t next_hash_chain = swap_uint32_endian(dir->hash_chain);
        if (next_hash_chain != sector && next_hash_chain != 0) {
            collect_entries_from_hash_chain(adf, sector, next_hash_chain, path_matcher, entries, dir_flags);
        }
        free(dir);
    } else if (sector_type == SECTOR_IS_DIR_HEADER && adf->is_lnfs) {
        adf_get_dir_process_dir_header(adf, sector, path_matcher, entries, NULL, dir_flags);
        LFNDirectoryHeaderBlock* dir = Block_new_sector(sizeof(LFNDirectoryHeaderBlock), adf, sector);

        collect_entries_from_hash_table(adf, sector, dir->ht, path_matcher, entries, dir_flags);

        // prevent loop
        uint32_t next_hash_chain = swap_uint32_endian(dir->hash_chain);
        if (next_hash_chain != sector && next_hash_chain != 0) {
            collect_entries_from_hash_chain(adf, sector, next_hash_chain, path_matcher, entries, dir_flags);
        }
        free(dir);
    } else if (sector_type == SECTOR_IS_FILE_HEADER) {
        adf_get_dir_process_file_header(adf, sector, path_matcher, entries, NULL, dir_flags);
        uint32_t next_hash_chain;
        if (adf->is_lnfs) {
            LFNFileHeaderBlock* file_header = Block_new_sector(sizeof(LFNFileHeaderBlock), adf, sector);
            next_hash_chain = swap_uint32_endian(file_header->hash_chain);
            free(file_header);
        } else {
            FileHeaderBlock* file_header = Block_new_sector(sizeof(FileHeaderBlock), adf, sector);
            next_hash_chain = swap_uint32_endian(file_header->hash_chain);
            free(file_header);
        }

        // prevent loop
        if (next_hash_chain != sector && next_hash_chain != 0) {
            collect_entries_from_hash_chain(adf, sector, next_hash_chain, path_matcher, entries, dir_flags);
        }
    } else if (sector_type == SECTOR_IS_DIR_HARDLINK || sector_type == SECTOR_IS_FILE_HARDLINK ||
               sector_type == SECTOR_IS_SOFTLINK) {
        uint32_t next_hash_chain;

        adf_get_dir_process_link_header(adf, sector, path_matcher, entries, NULL, dir_flags);
        if (sector_type == SECTOR_IS_SOFTLINK) {
            SoftLink* link = Block_new_sector(sizeof(*link), adf, sector);
            next_hash_chain = swap_uint32_endian(link->hash_chain);
            free(link);
        } else {
            HardLink* link = Block_new_sector(sizeof(*link), adf, sector);
            next_hash_chain = swap_uint32_endian(link->hash_chain);
            free(link);
        }

        if (next_hash_chain != sector && next_hash_chain != 0) {
            collect_entries_from_hash_chain(adf, sector, next_hash_chain, path_matcher, entries, dir_flags);
        }
    }
}

void collect_entries_from_hash_table(const ADF_File* adf, uint32_t sector, uint32_t* ht, const SearchPattern* path_matcher, DirectoryEntries* entries, DirFlags* dir_flags) {
    for (size_t i = 0; i < HASH_TABLE_SIZE; ++i) {
        uint32_t hash = swap_uint32_endian(ht[i]);
        if (hash != 0 && adf_is_sector_num_valid(adf, hash, 2)) {
            if (!vector_push_distinct(&entries->used_blocks, hash)) {
                if (debug) {
                    log_message(LOG_WARNING, "Sector %d: Sector %d from hash table already visited, possible loop detected!\n", sector, hash);
                }
            } else {
                collect_entries_from_sector(adf, hash, path_matcher, entries, dir_flags);
            }
        }
    }
}

void collect_entries_from_hash_chain(const ADF_File* adf, uint32_t sector, uint32_t next_hash, const SearchPattern* path_matcher, DirectoryEntries* entries, DirFlags* dir_flags) {
    if (next_hash != 0 && !DirectoryEntries_has_hash(entries, next_hash)) {
        vector_push_distinct(&entries->used_blocks, next_hash);
        collect_entries_from_sector(adf, next_hash, path_matcher, entries, dir_flags);
    } else if (debug) {
        log_message(LOG_ERROR, "Sector %d: loop in hash chain detected, next_hash = %d\n", sector, next_hash);
    }
}

static int adf_get_dir_light_with_matcher(const ADF_File* adf, const SearchPattern* path_matcher, DirectoryEntries* entries, DirFlags* dir_flags) {
    if (adf->rootblock_sector != -1) {
        // Collect non-zero hashes starting from the root block
        collect_entries_from_sector(adf, adf->rootblock_sector, path_matcher, entries, dir_flags);
    }
    if (adf->bitmap_sector != -1) {
        if (!vector_push_distinct(&entries->used_blocks, adf->bitmap_sector) && debug) {
            log_message(LOG_WARNING, "Sector %d already mentioned in other block!\n", adf->bitmap_sector);
        }
    }
    return entries->size;
}

int adf_get_dir_light(const ADF_File* adf, char* search_filename_pattern, DirectoryEntries* entries, DirFlags* dir_flags) {
    SearchPattern        matcher;
    const SearchPattern* path_matcher = NULL;
    if (search_filename_pattern) {
        if (!search_pattern_init(&matcher, search_filename_pattern, false, false)) return 0;
        path_matcher = &matcher;
    }
    return adf_get_dir_light_with_matcher(adf, path_matcher, entries, dir_flags);
}

int adf_format(ADF_File* adf, uint8_t fs, bool bootable) {
    uint8_t* bootcode = NULL;
    size_t   bootcode_size = 0;
    /* A minimal blank disk has a Bootblock, a Rootblock and a Bitmap block. */

    // Wipe disk first
    adf_wipe_disk(adf);

    /* The Bootblock (0 and 1) */

    /*  0	char	4	ID		'D''O''S' + flags
        4	long	1023	full of zeros */

    // Setup minimal bootblock
    if (bootable) {
        if (fs == 0x00) {
            bootcode = &OFS2[12];
            bootcode_size = sizeof(OFS2) - 12;
        } else if (fs == 0x01) {
            bootcode = &FFS[12];
            bootcode_size = sizeof(FFS) - 12;
        }
    }
    BootBlock* bb = BootBlock_create(fs, bootcode, bootcode_size);
    Block_write(bb, SECTOR_SIZE * 2, adf->data);
    free(bb);

    // Setup RootBlock
    /*
    * The Rootblock (880)
        0	    long	1	type		2
        12/c	long	1	ht_size		0x48
        20/14	long	1	checksum	computed
        312/138	long	1	bm_flag		-1 (valid bitmap)
        316/13c	long	1	bm_pages[0]	bitmap sector #

        420/1a4	long	1	last access date
        424/1a8	long	1	last access time
        428/1ac	long	1	last access time

        432/1b0	char	1	disk_name size
        433/1b1	char	?	disk_name

        472/1d8	long	1	last access date
        476/1dc	long	1	last access time
        480/1e0	long	1	last access time

        484/1e4 long    1       creation date
        488/1e8 long    1       creation time
        492/1ec long    1       creation time

        504/1f8	long	1	FFS : first dir cache sector  or 0
        508/1fc	long	1	sub_type	1

        Unspecified fields are set to 0.
    */

    uint32_t   bitmap_sector = (uint32_t)((adf->is_hd ? ROOT_BLOCK_SECTOR_HD : ROOT_BLOCK_SECTOR) + 1);
    RootBlock* rb = RootBlock_create("Empty", bitmap_sector);
    uint32_t   rootblock_sector = adf->is_hd ? ROOT_BLOCK_SECTOR_HD : ROOT_BLOCK_SECTOR;
    Block_write(rb, SECTOR_SIZE, &adf->data[rootblock_sector * SECTOR_SIZE]);
    free(rb);

    /* The Bitmap block (here 881) for a DD disk

        0	long	1	checksum
        4	long	27	free sectors	0xffffffff
        112/70	long	1	root+bitmap	0xffff3fff
        116/74	long	27	free sectors	0xffffffff
        120/78	long	72	unused		!=0
    */

    // Bitmap Block
    // assume bitmap sector is in 881 for SD and 1761 for HD
    adf->bitmap_sector = bitmap_sector;
    adf->bitmap_block = (uint32_t*)(adf->data + (bitmap_sector * SECTOR_SIZE));
    memset(adf->bitmap_block, 0xff, SECTOR_SIZE);

    vector_t sectors;
    vector_init(&sectors);
    vector_push_distinct(&sectors, rootblock_sector);
    vector_push_distinct(&sectors, bitmap_sector);
    adf_set_bam_dt(adf, &sectors, true);
    vector_cleanup(&sectors);

    return FN_OK;
}

int adf_mkdir(ADF_File* adf, char* dirname, uint32_t preferred_sector) {
    int status = FN_FAIL;

    char             path[MAX_PATH_LENGTH];
    DirectoryEntries entries;
    DirectoryEntries_init(&entries);
    vector_t sectors;
    vector_init(&sectors);
    vector_t bootblock_sectors;
    vector_init(&bootblock_sectors);
    adf_get_bootblock_sectors(adf, &bootblock_sectors);
    DirFlags dir_flags = {0};
    uint32_t parent = 0;
    uint32_t dir_sector;

    adf_get_dir_light(adf, NULL, &entries, &dir_flags);

    const char* dir_name = get_last_path_component(dirname);
    get_path_name_but_last(dirname, path);

    if (show_verbose_messages) {
        printf("Dir path: %s, new dir name: %s\n", path, dir_name);
    }

    if (preferred_sector != -1) {
        if (vector_find(&bootblock_sectors, preferred_sector) == -1 && adf_is_block_free_in_bitmap(adf->bitmap_block, preferred_sector)) {
            vector_push_distinct(&sectors, preferred_sector);
            if (show_verbose_messages) {
                printf("Using sector %d for Directory Header Block.\n", preferred_sector);
            }
        }
    }

    // find free sector
    if (sectors.size > 0 || adf_get_free_sectors(adf, &sectors, 1)) {
        dir_sector = sectors.data[0];

        // find parent
        for (int i = 0; i < entries.size; i++) {
            if (strcmpi(entries.array[i].path, dirname) == 0) {
                if (show_messages) {
                    printf("Dir already exists.\n");
                }
                status = FN_FAIL;
                goto cleanup;
            }
            if (strlen(path) != 0 && strcmpi(entries.array[i].path, path) == 0) {
                parent = entries.array[i].header_key;
            }
        }

        if (parent == 0 && strlen(path) == 0) {
            parent = adf->is_hd ? ROOT_BLOCK_SECTOR_HD : ROOT_BLOCK_SECTOR;
        } else if (parent == 0) {
            log_message(LOG_ERROR, "Parent directory '%s' does not exist.\n", path);
            goto cleanup;
        } else if (adf_categorize_sector(adf, parent) != SECTOR_IS_DIR_HEADER) {
            log_message(LOG_ERROR, "Parent is not a directory: %s\n", path);
            goto cleanup;
        }

        // create & write directory block
        void* d = adf->is_lnfs
                      ? LFNDirectoryHeaderBlock_create(dir_sector, parent, 0, dir_name)
                      : DirectoryHeaderBlock_create(dir_sector, parent, 0, dir_name);
        Block_write(d, SECTOR_SIZE, &adf->data[dir_sector * SECTOR_SIZE]);
        free(d);

        // link it to parent (or root)
        uint8_t hash_index = adf_hash_name((char*)dir_name, adf->is_intl);

        replace_hash_in_hashchain(adf, parent, 0, hash_index, dir_sector);

        // mark in bam as used
        adf_set_bam_dt(adf, &sectors, true);

        status = FN_OK;
    }

cleanup:
    vector_cleanup(&sectors);
    vector_cleanup(&bootblock_sectors);
    DirectoryEntries_free(&entries);
    return status;
}

int adf_mkdir_parents(ADF_File* adf, char* dirname, uint32_t preferred_sector) {
    char  current_path[MAX_PATH_LENGTH] = {0};
    char* component_start = dirname;

    for (char* path_end = dirname;; ++path_end) {
        if (*path_end != '/' && *path_end != '\0') {
            continue;
        }

        if (path_end == component_start) {
            log_message(LOG_ERROR, "Directory path contains an empty component.\n");
            return FN_FAIL;
        }

        char saved_character = *path_end;
        *path_end = '\0';
        if (current_path[0] != '\0') {
            strcat(current_path, "/");
        }
        strcat(current_path, component_start);

        int header_sector = adf_find_file_or_dir_header_block(adf, current_path);
        if (header_sector != FN_FAIL) {
            if (adf_categorize_sector(adf, header_sector) != SECTOR_IS_DIR_HEADER) {
                *path_end = saved_character;
                log_message(LOG_ERROR, "Path component '%s' is not a directory.\n", current_path);
                return FN_FAIL;
            }
        } else if (adf_mkdir(adf, current_path, saved_character == '\0' ? preferred_sector : -1) != FN_OK) {
            *path_end = saved_character;
            return FN_FAIL;
        }

        *path_end = saved_character;
        if (saved_character == '\0') {
            return FN_OK;
        }
        component_start = path_end + 1;
    }
}

int get_file_to_buffer(const ADF_File* adf, char* amiga_file_path, uint8_t** file_buffer, uint32_t* file_buffer_length) {
    int return_status = FN_FAIL;

    int file_header_sector = adf_find_file_header_block(adf, amiga_file_path);
    if (file_header_sector != -1 && adf_extract_file_from_fileheader_to_buffer_dt(adf, file_header_sector, file_buffer, file_buffer_length, 1, 1) == FN_OK) {
        return_status = FN_OK;
    } else {
        if (show_verbose_messages) {
            printf("File header not found for \"%s\" or no data blocks available.\n", amiga_file_path);
        }
    }
    return return_status;
}

int get_file_to_mem_buffer(const ADF_File* adf, char* amiga_file_path, mem_buffer_t* file_buffer) {
    int      return_status = FN_FAIL;
    uint8_t* data = NULL;
    uint32_t size = 0;
    if (!file_buffer) return return_status;
    mem_buffer_free(file_buffer);
    int file_header_sector = adf_find_file_header_block(adf, amiga_file_path);
    if (file_header_sector != -1 && adf_extract_file_from_fileheader_to_buffer_dt(adf, file_header_sector, &data, &size, 1, 1) == FN_OK) {
        *file_buffer = mem_buffer_own(data, size);
        return_status = FN_OK;
    } else {
        if (show_verbose_messages) {
            printf("File header not found for \"%s\" or no data blocks available.\n", amiga_file_path);
        }
    }
    if (return_status != FN_OK && data) free(data);
    return return_status;
}

mem_buffer_t adf_read_file_to_mem_buffer(const ADF_File* adf, char* amiga_file_path) {
    uint8_t* data = NULL;
    uint32_t length = 0;
    if (get_file_to_buffer(adf, amiga_file_path, &data, &length) == FN_OK) {
        return mem_buffer_own(data, length);
    }
    if (data) free(data);
    return mem_buffer_init();
}

void print_buffer_data(mem_buffer_t buffer, int force_as_text, int force_as_hex, int should_trim_whitespace) {
    uint8_t* data = buffer.data;
    size_t   data_size = buffer.size;

    // check if it's ascii text
    double ascii_factor = calculate_ascii(buffer);
    int    is_buffer_text = ascii_factor > 0.8;
    int    print_text = force_as_text || (!force_as_hex && is_buffer_text);
    int    print_binary = force_as_hex || (!force_as_text && !is_buffer_text);

    if (print_text) {
        if (pl_enc != NULL) {
            translate_buffer_to_pl(&buffer);
        }
        if (should_trim_whitespace) {
            data = trim_whitespace(data);
        }
        // printing as text
        printf("%s\n", data);
    }

    if (print_binary) {
        // printing as hex
        print_buffer_as_hex(data, data_size, 0);
    }
}
