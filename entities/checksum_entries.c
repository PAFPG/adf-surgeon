#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "checksum_entries.h"
#include "../utils/globals.h"
#include "../utils/utils.h"

// Create and destroy managers
CRC16Manager *crc16_manager_create(void) {
    CRC16Manager *manager = (CRC16Manager *)calloc(1, sizeof(CRC16Manager));
    if (!manager) return NULL;

    manager->entries = struct_vector_create(sizeof(CRC16Entry));
    if (!manager->entries) {
        free(manager);
        return NULL;
    }

    manager->index = NULL;  // Built later
    return manager;
}

CRC32Manager *crc32_manager_create(void) {
    CRC32Manager *manager = (CRC32Manager *)calloc(1, sizeof(CRC32Manager));
    if (!manager) return NULL;

    manager->entries = struct_vector_create(sizeof(CRC32Entry));
    if (!manager->entries) {
        free(manager);
        return NULL;
    }

    manager->index = NULL;  // Built later
    return manager;
}

void crc16_manager_destroy(CRC16Manager *manager) {
    if (!manager) return;
    if (manager->entries) {
        struct_vector_destroy(manager->entries);
    }
    if (manager->index) {
        free(manager->index->offsets);
        free(manager->index->adf_ids);
        free(manager->index);
    }
    free(manager);
}

void crc32_manager_destroy(CRC32Manager *manager) {
    if (!manager) return;
    if (manager->entries) {
        struct_vector_destroy(manager->entries);
    }
    if (manager->index) {
        free(manager->index->offsets);
        free(manager->index->crc32s);
        free(manager->index->adf_ids);
        free(manager->index);
    }
    free(manager);
}

// Add entries
int crc16_entry_add(CRC16Manager *manager, uint16_t crc16, uint32_t adf_id) {
    if (!manager || !manager->entries) return -1;

    CRC16Entry entry = {crc16, adf_id};
    return struct_vector_push(manager->entries, &entry);
}

int crc32_entry_add(CRC32Manager *manager, uint32_t crc32, uint32_t adf_id) {
    if (!manager || !manager->entries) return -1;

    CRC32Entry entry = {crc32, adf_id};
    return struct_vector_push(manager->entries, &entry);
}

// Radix sort for CRC16 entries
static void radix_sort_crc16(CRC16Entry *entries, size_t count) {
    if (count <= 1) return;

    // Allocate arrays for radix sort
    CRC16Entry *source = entries;
    CRC16Entry *dest = (CRC16Entry *)malloc(count * sizeof(CRC16Entry));
    if (!dest) return;  // fallback to unsorted if allocation fails

    // Radix sort: process 8 bits at a time (2 passes for 16-bit values)
    const int bits_per_pass = 8;
    const int radix = 1 << bits_per_pass;  // 256

    int needs_cleanup = 0;

    for (int pass = 0; pass < 2; pass++) {
        int shift = pass * bits_per_pass;
        int count_array[radix];

        // Clear count array
        for (int i = 0; i < radix; i++) {
            count_array[i] = 0;
        }

        // Count occurrences of each digit
        for (size_t i = 0; i < count; i++) {
            int digit = (source[i].crc16 >> shift) & 0xFF;
            count_array[digit]++;
        }

        // Convert to starting positions (cumulative sum)
        for (int i = 1; i < radix; i++) {
            count_array[i] += count_array[i - 1];
        }

        // Build output array from right to left to maintain stability
        for (size_t i = count; i > 0; i--) {
            int digit = (source[i - 1].crc16 >> shift) & 0xFF;
            dest[--count_array[digit]] = source[i - 1];
        }

        // Swap source and dest for next iteration
        CRC16Entry *temp = source;
        source = dest;
        dest = temp;
        needs_cleanup = !needs_cleanup;
    }

    // If final result is in dest (not original entries), copy back
    if (source != entries) {
        memcpy(entries, source, count * sizeof(CRC16Entry));
    }

    // Free the temporary array
    free(needs_cleanup ? source : dest);
}

// Build CRC16 index using radix sort
int build_crc16_index_radix(CRC16Manager *manager) {
    if (!manager || !manager->entries) return -1;

    size_t count = struct_vector_size(manager->entries);
    if (count == 0) return 0;

    // Clean up existing index
    if (manager->index) {
        free(manager->index->offsets);
        free(manager->index->adf_ids);
        free(manager->index);
    }

    // Sort the manager->entries vector directly using radix sort
    // First, create a temporary array for radix sort
    CRC16Entry *temp_entries = (CRC16Entry *)malloc(count * sizeof(CRC16Entry));
    if (!temp_entries) return -1;

    // Copy entries to temp array
    for (size_t i = 0; i < count; i++) {
        const CRC16Entry *entry = (const CRC16Entry *)struct_vector_get(manager->entries, i);
        if (!entry) {
            free(temp_entries);
            return -1;
        }
        temp_entries[i] = *entry;
    }

    // Sort using radix sort
    radix_sort_crc16(temp_entries, count);

    // Create new index
    manager->index = (CRC16Index *)calloc(1, sizeof(CRC16Index));
    if (!manager->index) {
        free(temp_entries);
        return -1;
    }

    manager->index->num_keys = 65536;  // full CRC16 space
    manager->index->num_entries = count;

    // Allocate array for adf_ids only (CRC16 values are implicit from offset position)
    manager->index->adf_ids = (uint32_t *)malloc(count * sizeof(uint32_t));
    if (!manager->index->adf_ids) {
        free(manager->index);
        manager->index = NULL;
        free(temp_entries);
        return -1;
    }

    // Copy only the adf_ids from sorted temp array
    for (size_t i = 0; i < count; i++) {
        manager->index->adf_ids[i] = temp_entries[i].adf_id;
    }

    // Allocate offsets
    manager->index->offsets = (uint32_t *)calloc(manager->index->num_keys + 1, sizeof(uint32_t));
    if (!manager->index->offsets) {
        free(manager->index->adf_ids);
        free(manager->index);
        manager->index = NULL;
        free(temp_entries);
        return -1;
    }

    // Fill offsets: for each CRC16 value, where its entries start
    size_t e = 0;
    for (size_t k = 0; k < manager->index->num_keys; k++) {
        manager->index->offsets[k] = (uint32_t)e;
        // advance e until entries[e].crc16 != k
        uint16_t crc16 = (uint16_t)k;
        while (e < manager->index->num_entries && temp_entries[e].crc16 == crc16) {
            e++;
        }
    }
    manager->index->offsets[manager->index->num_keys] = (uint32_t)e;

    // Update the original vector with sorted entries
    for (size_t i = 0; i < count; i++) {
        CRC16Entry *entry = (CRC16Entry *)struct_vector_get(manager->entries, i);
        if (entry) {
            *entry = temp_entries[i];
        }
    }

    free(temp_entries);

    // Free the entries vector after building the index - it's no longer needed
    struct_vector_destroy(manager->entries);
    manager->entries = NULL;

    return 0;
}

// Radix sort for CRC32 entries
static void radix_sort_crc32(CRC32Entry *entries, size_t count) {
    if (count <= 1) return;

    // Allocate arrays for radix sort
    CRC32Entry *source = entries;
    CRC32Entry *dest = (CRC32Entry *)malloc(count * sizeof(CRC32Entry));
    if (!dest) return;  // fallback to unsorted if allocation fails

    // Radix sort: process 8 bits at a time (4 passes for 32-bit values)
    const int bits_per_pass = 8;
    const int radix = 1 << bits_per_pass;  // 256

    int needs_cleanup = 0;

    for (int pass = 0; pass < 4; pass++) {
        int shift = pass * bits_per_pass;
        int count_array[radix];

        // Clear count array
        for (int i = 0; i < radix; i++) {
            count_array[i] = 0;
        }

        // Count occurrences of each digit
        for (size_t i = 0; i < count; i++) {
            int digit = (source[i].crc32 >> shift) & 0xFF;
            count_array[digit]++;
        }

        // Convert to starting positions (cumulative sum)
        for (int i = 1; i < radix; i++) {
            count_array[i] += count_array[i - 1];
        }

        // Build output array from right to left to maintain stability
        for (size_t i = count; i > 0; i--) {
            int digit = (source[i - 1].crc32 >> shift) & 0xFF;
            dest[--count_array[digit]] = source[i - 1];
        }

        // Swap source and dest for next iteration
        CRC32Entry *temp = source;
        source = dest;
        dest = temp;
        needs_cleanup = !needs_cleanup;
    }

    // If final result is in dest (not original entries), copy back
    if (source != entries) {
        memcpy(entries, source, count * sizeof(CRC32Entry));
    }

    // Free the temporary array
    free(needs_cleanup ? source : dest);
}

// Build CRC32 index using radix sort
int build_crc32_index_radix(CRC32Manager *manager) {
    if (!manager || !manager->entries) return -1;

    size_t count = struct_vector_size(manager->entries);
    if (count == 0) return 0;

    // Clean up existing index
    if (manager->index) {
        free(manager->index->offsets);
        free(manager->index->crc32s);
        free(manager->index->adf_ids);
        free(manager->index);
    }

    // Sort the manager->entries vector directly using radix sort
    // First, create a temporary array for radix sort
    CRC32Entry *temp_entries = (CRC32Entry *)malloc(count * sizeof(CRC32Entry));
    if (!temp_entries) return -1;

    // Copy entries to temp array
    for (size_t i = 0; i < count; i++) {
        const CRC32Entry *entry = (const CRC32Entry *)struct_vector_get(manager->entries, i);
        if (!entry) {
            free(temp_entries);
            return -1;
        }
        temp_entries[i] = *entry;
    }

    // Sort using radix sort
    radix_sort_crc32(temp_entries, count);

    // Create new index
    manager->index = (CRC32Index *)calloc(1, sizeof(CRC32Index));
    if (!manager->index) {
        free(temp_entries);
        return -1;
    }

    // For CRC32, we use a hash table approach with a reasonable number of buckets
    // This is a compromise between memory usage and lookup speed
    manager->index->num_keys = 65536;  // 64K buckets (using upper 16 bits of CRC32)
    manager->index->num_entries = count;

    // Allocate arrays for both CRC32s and adf_ids
    manager->index->crc32s = (uint32_t *)malloc(count * sizeof(uint32_t));
    manager->index->adf_ids = (uint32_t *)malloc(count * sizeof(uint32_t));
    if (!manager->index->crc32s || !manager->index->adf_ids) {
        free(manager->index->crc32s);
        free(manager->index->adf_ids);
        free(manager->index);
        manager->index = NULL;
        free(temp_entries);
        return -1;
    }

    // Copy both CRC32s and adf_ids from sorted temp array
    for (size_t i = 0; i < count; i++) {
        manager->index->crc32s[i] = temp_entries[i].crc32;
        manager->index->adf_ids[i] = temp_entries[i].adf_id;
    }

    // Allocate offsets (using upper 16 bits of CRC32 as bucket index)
    manager->index->offsets = (uint32_t *)calloc(manager->index->num_keys + 1, sizeof(uint32_t));
    if (!manager->index->offsets) {
        free(manager->index->crc32s);
        free(manager->index->adf_ids);
        free(manager->index);
        manager->index = NULL;
        free(temp_entries);
        return -1;
    }

    // Fill offsets: for each bucket (upper 16 bits), where its entries start
    size_t e = 0;
    for (size_t k = 0; k < manager->index->num_keys; k++) {
        manager->index->offsets[k] = (uint32_t)e;
        // advance e until entries[e].crc32 upper 16 bits != k
        uint16_t bucket = (uint16_t)k;
        while (e < manager->index->num_entries && (temp_entries[e].crc32 >> 16) == bucket) {
            e++;
        }
    }
    manager->index->offsets[manager->index->num_keys] = (uint32_t)e;

    // Update the original vector with sorted entries
    for (size_t i = 0; i < count; i++) {
        CRC32Entry *entry = (CRC32Entry *)struct_vector_get(manager->entries, i);
        if (entry) {
            *entry = temp_entries[i];
        }
    }

    free(temp_entries);

    // Free the entries vector after building the index - it's no longer needed
    struct_vector_destroy(manager->entries);
    manager->entries = NULL;

    return 0;
}

// Lookup functions - now return adf_ids since we can't return CRC entries directly
int crc16_lookup_adf_ids(const CRC16Manager *manager, uint16_t crc16, uint32_t **adf_ids_out, size_t *count_out) {
    if (!manager || !manager->index || !adf_ids_out || !count_out) {
        if (count_out) *count_out = 0;
        if (adf_ids_out) *adf_ids_out = NULL;
        return -1;
    }

    uint32_t start = manager->index->offsets[crc16];
    uint32_t end = manager->index->offsets[crc16 + 1];
    *count_out = end - start;

    if (*count_out == 0) {
        *adf_ids_out = NULL;
        return 0;
    }

    // Return pointer to the adf_ids array starting at the correct offset
    *adf_ids_out = &manager->index->adf_ids[start];
    return 0;
}

int crc32_lookup_adf_ids(const CRC32Manager *manager, uint32_t crc32, uint32_t **adf_ids_out, size_t *count_out) {
    if (!manager || !manager->index || !adf_ids_out || !count_out) {
        if (count_out) *count_out = 0;
        if (adf_ids_out) *adf_ids_out = NULL;
        return -1;
    }

    // Use upper 16 bits as bucket index
    uint16_t bucket = (uint16_t)(crc32 >> 16);
    uint32_t start = manager->index->offsets[bucket];
    uint32_t end = manager->index->offsets[bucket + 1];

    if (start >= end) {
        *count_out = 0;
        *adf_ids_out = NULL;
        return 0;
    }

    // Within the bucket, search for exact CRC32 match using binary search
    uint32_t left = start, right = end;
    uint32_t first = end;  // not found

    while (left < right) {
        uint32_t mid = left + (right - left) / 2;
        if (manager->index->crc32s[mid] >= crc32) {
            if (manager->index->crc32s[mid] == crc32) {
                first = mid;
            }
            right = mid;
        } else {
            left = mid + 1;
        }
    }

    if (first == end) {
        *count_out = 0;
        *adf_ids_out = NULL;
        return 0;
    }

    // Count consecutive entries with same CRC32
    size_t count = 0;
    for (uint32_t i = first; i < end; i++) {
        if (manager->index->crc32s[i] != crc32) break;
        count++;
    }

    *count_out = count;
    *adf_ids_out = &manager->index->adf_ids[first];
    return 0;
}

// Utility functions
size_t crc16_entries_count(const CRC16Manager *manager) {
    if (!manager) return 0;
    // After building index, entries vector is freed, so use index count
    if (manager->index) {
        return manager->index->num_entries;
    }
    // Before building index, use entries vector
    if (manager->entries) {
        return struct_vector_size(manager->entries);
    }
    return 0;
}

size_t crc32_entries_count(const CRC32Manager *manager) {
    if (!manager) return 0;
    // After building index, entries vector is freed, so use index count
    if (manager->index) {
        return manager->index->num_entries;
    }
    // Before building index, use entries vector
    if (manager->entries) {
        return struct_vector_size(manager->entries);
    }
    return 0;
}

// Serialization functions
int crc16_index_serialize(const CRC16Manager *manager, FILE *f) {
    int    bytes_written = 0;
    size_t items_written = 0;

    if (!manager || !manager->index || !f) return 0;

    // Write number of keys and entries first
    items_written = fwrite(&manager->index->num_keys, sizeof(size_t), 1, f);
    bytes_written += items_written * sizeof(size_t);
    items_written = fwrite(&manager->index->num_entries, sizeof(size_t), 1, f);
    bytes_written += items_written * sizeof(size_t);

    // Write offsets array
    items_written = fwrite(manager->index->offsets, sizeof(uint32_t), manager->index->num_keys + 1, f);
    bytes_written += items_written * sizeof(uint32_t);

    // Write adf_ids array (CRC16 values are implicit from offset positions)
    items_written = fwrite(manager->index->adf_ids, sizeof(uint32_t), manager->index->num_entries, f);
    bytes_written += items_written * sizeof(uint32_t);

    return bytes_written;
}

int crc32_index_serialize(const CRC32Manager *manager, FILE *f) {
    int    bytes_written = 0;
    size_t items_written = 0;

    if (!manager || !manager->index || !f) return 0;

    // Write number of keys and entries
    items_written = fwrite(&manager->index->num_keys, sizeof(size_t), 1, f);
    bytes_written += items_written * sizeof(size_t);
    items_written = fwrite(&manager->index->num_entries, sizeof(size_t), 1, f);
    bytes_written += items_written * sizeof(size_t);

    // Write offsets array
    items_written = fwrite(manager->index->offsets, sizeof(uint32_t), manager->index->num_keys + 1, f);
    bytes_written += items_written * sizeof(uint32_t);

    // Write crc32s array
    items_written = fwrite(manager->index->crc32s, sizeof(uint32_t), manager->index->num_entries, f);
    bytes_written += items_written * sizeof(uint32_t);

    // Write adf_ids array
    items_written = fwrite(manager->index->adf_ids, sizeof(uint32_t), manager->index->num_entries, f);
    bytes_written += items_written * sizeof(uint32_t);

    return bytes_written;
}

int crc16_index_deserialize(CRC16Manager *manager, FILE *f) {
    if (!manager || !f) return -1;

    // Clean up existing index
    if (manager->index) {
        free(manager->index->offsets);
        free(manager->index->adf_ids);
        free(manager->index);
    }

    // Create new index
    manager->index = (CRC16Index *)calloc(1, sizeof(CRC16Index));
    if (!manager->index) return -1;

    // Read number of keys and entries
    if (fread(&manager->index->num_keys, sizeof(size_t), 1, f) != 1 ||
        fread(&manager->index->num_entries, sizeof(size_t), 1, f) != 1) {
        free(manager->index);
        manager->index = NULL;
        return -1;
    }

    // Allocate and read offsets array
    manager->index->offsets = (uint32_t *)malloc((manager->index->num_keys + 1) * sizeof(uint32_t));
    if (!manager->index->offsets ||
        fread(manager->index->offsets, sizeof(uint32_t), manager->index->num_keys + 1, f) != manager->index->num_keys + 1) {
        free(manager->index->offsets);
        free(manager->index);
        manager->index = NULL;
        return -1;
    }

    // Allocate and read adf_ids array
    manager->index->adf_ids = (uint32_t *)malloc(manager->index->num_entries * sizeof(uint32_t));
    if (!manager->index->adf_ids ||
        fread(manager->index->adf_ids, sizeof(uint32_t), manager->index->num_entries, f) != manager->index->num_entries) {
        free(manager->index->offsets);
        free(manager->index->adf_ids);
        free(manager->index);
        manager->index = NULL;
        return -1;
    }

    return 0;
}

int crc32_index_deserialize(CRC32Manager *manager, FILE *f) {
    if (!manager || !f) return -1;

    // Clean up existing index
    if (manager->index) {
        free(manager->index->offsets);
        free(manager->index->crc32s);
        free(manager->index->adf_ids);
        free(manager->index);
    }

    // Create new index
    manager->index = (CRC32Index *)calloc(1, sizeof(CRC32Index));
    if (!manager->index) return -1;

    // Read number of keys and entries
    if (fread(&manager->index->num_keys, sizeof(size_t), 1, f) != 1 ||
        fread(&manager->index->num_entries, sizeof(size_t), 1, f) != 1) {
        free(manager->index);
        manager->index = NULL;
        return -1;
    }

    // Allocate and read offsets array
    manager->index->offsets = (uint32_t *)malloc((manager->index->num_keys + 1) * sizeof(uint32_t));
    if (!manager->index->offsets ||
        fread(manager->index->offsets, sizeof(uint32_t), manager->index->num_keys + 1, f) != manager->index->num_keys + 1) {
        free(manager->index->offsets);
        free(manager->index);
        manager->index = NULL;
        return -1;
    }

    // Allocate and read crc32s array
    manager->index->crc32s = (uint32_t *)malloc(manager->index->num_entries * sizeof(uint32_t));
    if (!manager->index->crc32s ||
        fread(manager->index->crc32s, sizeof(uint32_t), manager->index->num_entries, f) != manager->index->num_entries) {
        free(manager->index->offsets);
        free(manager->index->crc32s);
        free(manager->index);
        manager->index = NULL;
        return -1;
    }

    // Allocate and read adf_ids array
    manager->index->adf_ids = (uint32_t *)malloc(manager->index->num_entries * sizeof(uint32_t));
    if (!manager->index->adf_ids ||
        fread(manager->index->adf_ids, sizeof(uint32_t), manager->index->num_entries, f) != manager->index->num_entries) {
        free(manager->index->offsets);
        free(manager->index->crc32s);
        free(manager->index->adf_ids);
        free(manager->index);
        manager->index = NULL;
        return -1;
    }

    return 0;
}

// Specific manager creation functions (convenience aliases)
CRC16Manager *bootblock_crc16_manager_create(void) {
    return crc16_manager_create();
}

CRC16Manager *without_bootblock_crc16_manager_create(void) {
    return crc16_manager_create();
}

CRC16Manager *rootblock_crc16_manager_create(void) {
    return crc16_manager_create();
}

CRC16Manager *diskname_crc16_manager_create(void) {
    return crc16_manager_create();
}

CRC32Manager *adf_crc32_manager_create(void) {
    return crc32_manager_create();
}

CRC32Manager *doscopy_crc32_manager_create(void) {
    return crc32_manager_create();
}

CRC32Manager *bamcopy_crc32_manager_create(void) {
    return crc32_manager_create();
}