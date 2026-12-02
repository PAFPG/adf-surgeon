#ifndef INDEX_COMMON_H
#define INDEX_COMMON_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Common radix sort implementation that can be used for different key types
// Template-like implementation using macros

// Generic radix sort for 32-bit keys
static inline void radix_sort_u32_entries(void *entries, size_t count, size_t entry_size,
                                          size_t key_offset, uint32_t (*extract_key)(const void *entry)) {
    if (count <= 1) return;

    // Allocate arrays for radix sort
    void *source = entries;
    void *dest = malloc(count * entry_size);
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
            const void *entry = (const char *)source + i * entry_size;
            uint32_t    key = extract_key(entry);
            int         digit = (key >> shift) & 0xFF;
            count_array[digit]++;
        }

        // Convert to starting positions (cumulative sum)
        for (int i = 1; i < radix; i++) {
            count_array[i] += count_array[i - 1];
        }

        // Build output array from right to left to maintain stability
        for (size_t i = count; i > 0; i--) {
            const void *entry = (const char *)source + (i - 1) * entry_size;
            uint32_t    key = extract_key(entry);
            int         digit = (key >> shift) & 0xFF;
            void       *dest_entry = (char *)dest + (--count_array[digit]) * entry_size;
            memcpy(dest_entry, entry, entry_size);
        }

        // Swap source and dest for next iteration
        void *temp = source;
        source = dest;
        dest = temp;
        needs_cleanup = !needs_cleanup;
    }

    // If final result is in dest (not original entries), copy back
    if (source != entries) {
        memcpy(entries, source, count * entry_size);
    }

    // Free the temporary array
    free(needs_cleanup ? source : dest);
}

// Generic radix sort for 16-bit keys
static inline void radix_sort_u16_entries(void *entries, size_t count, size_t entry_size,
                                          uint16_t (*extract_key)(const void *entry)) {
    if (count <= 1) return;

    // Allocate arrays for radix sort
    void *source = entries;
    void *dest = malloc(count * entry_size);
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
            const void *entry = (const char *)source + i * entry_size;
            uint16_t    key = extract_key(entry);
            int         digit = (key >> shift) & 0xFF;
            count_array[digit]++;
        }

        // Convert to starting positions (cumulative sum)
        for (int i = 1; i < radix; i++) {
            count_array[i] += count_array[i - 1];
        }

        // Build output array from right to left to maintain stability
        for (size_t i = count; i > 0; i--) {
            const void *entry = (const char *)source + (i - 1) * entry_size;
            uint16_t    key = extract_key(entry);
            int         digit = (key >> shift) & 0xFF;
            void       *dest_entry = (char *)dest + (--count_array[digit]) * entry_size;
            memcpy(dest_entry, entry, entry_size);
        }

        // Swap source and dest for next iteration
        void *temp = source;
        source = dest;
        dest = temp;
        needs_cleanup = !needs_cleanup;
    }

    // If final result is in dest (not original entries), copy back
    if (source != entries) {
        memcpy(entries, source, count * entry_size);
    }

    // Free the temporary array
    free(needs_cleanup ? source : dest);
}

// Common index building utilities
typedef struct
{
    uint32_t *offsets;
    uint32_t *adf_ids;
    size_t    num_keys;
    size_t    num_entries;
} CommonIndex;

// Helper function to build offset arrays
static inline int build_offsets_from_sorted_entries(CommonIndex *index,
                                                    const void  *sorted_entries,
                                                    size_t       entry_size,
                                                    uint32_t (*extract_key)(const void *entry)) {
    if (!index || !sorted_entries) return -1;

    // Allocate offsets
    index->offsets = (uint32_t *)calloc(index->num_keys + 1, sizeof(uint32_t));
    if (!index->offsets) return -1;

    // Fill offsets: for each key, where its entries start
    size_t e = 0;
    for (size_t k = 0; k < index->num_keys; k++) {
        index->offsets[k] = (uint32_t)e;
        // advance e until entries[e].key != k
        uint32_t key = (uint32_t)k;
        while (e < index->num_entries) {
            const void *entry = (const char *)sorted_entries + e * entry_size;
            uint32_t    entry_key = extract_key(entry);
            if (entry_key != key) break;
            e++;
        }
    }
    index->offsets[index->num_keys] = (uint32_t)e;
    return 0;
}

// Common serialization functions
static inline int serialize_common_index(const CommonIndex *index, FILE *f) {
    int    bytes_written = 0;
    size_t items_written = 0;

    if (!index || !f) return 0;

    // Write number of keys and entries first
    items_written = fwrite(&index->num_keys, sizeof(size_t), 1, f);
    bytes_written += items_written * sizeof(size_t);
    items_written = fwrite(&index->num_entries, sizeof(size_t), 1, f);
    bytes_written += items_written * sizeof(size_t);

    // Write offsets array
    items_written = fwrite(index->offsets, sizeof(uint32_t), index->num_keys + 1, f);
    bytes_written += items_written * sizeof(uint32_t);

    // Write adf_ids array
    items_written = fwrite(index->adf_ids, sizeof(uint32_t), index->num_entries, f);
    bytes_written += items_written * sizeof(uint32_t);

    return bytes_written;
}

static inline int deserialize_common_index(CommonIndex *index, FILE *f) {
    if (!index || !f) return -1;

    // Read number of keys and entries
    if (fread(&index->num_keys, sizeof(size_t), 1, f) != 1 ||
        fread(&index->num_entries, sizeof(size_t), 1, f) != 1) {
        return -1;
    }

    // Allocate and read offsets array
    index->offsets = (uint32_t *)malloc((index->num_keys + 1) * sizeof(uint32_t));
    if (!index->offsets ||
        fread(index->offsets, sizeof(uint32_t), index->num_keys + 1, f) != index->num_keys + 1) {
        free(index->offsets);
        index->offsets = NULL;
        return -1;
    }

    // Allocate and read adf_ids array
    index->adf_ids = (uint32_t *)malloc(index->num_entries * sizeof(uint32_t));
    if (!index->adf_ids ||
        fread(index->adf_ids, sizeof(uint32_t), index->num_entries, f) != index->num_entries) {
        free(index->offsets);
        free(index->adf_ids);
        index->offsets = NULL;
        index->adf_ids = NULL;
        return -1;
    }

    return 0;
}

static inline void free_common_index(CommonIndex *index) {
    if (!index) return;
    free(index->offsets);
    free(index->adf_ids);
    index->offsets = NULL;
    index->adf_ids = NULL;
}

#endif  // INDEX_COMMON_H
