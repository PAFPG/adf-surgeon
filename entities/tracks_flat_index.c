#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "vector.h"
#include "tracks_flat_index.h"

// ----------------------
// VByte encode/decode
// ----------------------
static size_t vbyte_encode_uint32(uint32_t value, uint8_t *out) {
    size_t i = 0;
    while (value >= 0x80) {
        out[i++] = (uint8_t)((value & 0x7F) | 0x80);
        value >>= 7;
    }
    out[i++] = (uint8_t)value;
    return i;
}

static size_t vbyte_decode_uint32(const uint8_t *in, uint32_t *value) {
    uint32_t result = 0;
    int      shift = 0;
    size_t   i = 0;
    while (1) {
        uint8_t byte = in[i++];
        result |= (uint32_t)(byte & 0x7F) << shift;
        if (!(byte & 0x80)) break;
        shift += 7;
    }
    *value = result;
    return i;
}

// ----------------------
// Delta+VByte encode/decode arrays
// ----------------------
static size_t delta_vbyte_encode(const uint32_t *in, size_t n, uint8_t *out) {
    if (n == 0) return 0;
    size_t   outpos = 0;
    uint32_t prev = 0;
    for (size_t i = 0; i < n; i++) {
        uint32_t delta = (i == 0) ? in[0] : (in[i] - prev);
        prev = in[i];
        outpos += vbyte_encode_uint32(delta, out + outpos);
    }
    return outpos;
}

static size_t delta_vbyte_decode(const uint8_t *in, size_t in_size,
                                 uint32_t *out, size_t n) {
    size_t   inpos = 0;
    uint32_t prev = 0;
    for (size_t i = 0; i < n; i++) {
        uint32_t delta;
        inpos += vbyte_decode_uint32(in + inpos, &delta);
        uint32_t value = (i == 0) ? delta : (prev + delta);
        out[i] = value;
        prev = value;
    }
    return inpos;
}

// Create and destroy manager
TrackManager *track_manager_create(void) {
    TrackManager *manager = (TrackManager *)calloc(1, sizeof(TrackManager));
    if (!manager) return NULL;

    manager->entries = struct_vector_create(sizeof(TrackEntry));
    if (!manager->entries) {
        free(manager);
        return NULL;
    }

    manager->index = NULL;  // Built later
    return manager;
}

void track_manager_destroy(TrackManager *manager) {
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

// Add entries
int track_entry_add(TrackManager *manager, uint16_t track_no, uint16_t crc16, uint32_t adf_id) {
    if (!manager || !manager->entries) return -1;

    TrackEntry entry = {adf_id, crc16, track_no};
    return struct_vector_push(manager->entries, &entry);
}

// Comparison function for uint32_t sorting
static int cmp_uint32(const void *a, const void *b) {
    uint32_t ua = *(const uint32_t *)a;
    uint32_t ub = *(const uint32_t *)b;
    if (ua < ub) return -1;
    if (ua > ub) return 1;
    return 0;
}

// Comparison function for sorting by (track_no<<16 | crc16)
static int cmp_trackentry(const void *a, const void *b) {
    const TrackEntry *ea = (const TrackEntry *)a;
    const TrackEntry *eb = (const TrackEntry *)b;

    uint32_t ka = ((uint32_t)ea->track_no << 16) | ea->crc16;
    uint32_t kb = ((uint32_t)eb->track_no << 16) | eb->crc16;
    if (ka < kb) return -1;
    if (ka > kb) return 1;
    // For equal keys, sort by adf_id to ensure stable sort
    if (ea->adf_id < eb->adf_id) return -1;
    if (ea->adf_id > eb->adf_id) return 1;
    return 0;
}

// Radix sort implementation for TrackEntry
// Sorts by composite key (track_no << 16) | crc16
static void radix_sort_tracks(TrackEntry *entries, size_t count) {
    if (count <= 1) return;

    // Allocate arrays for radix sort
    TrackEntry *source = entries;
    TrackEntry *dest = (TrackEntry *)malloc(count * sizeof(TrackEntry));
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
            uint32_t key = ((uint32_t)source[i].track_no << 16) | source[i].crc16;
            int      digit = (key >> shift) & 0xFF;
            count_array[digit]++;
        }

        // Convert to starting positions (cumulative sum)
        for (int i = 1; i < radix; i++) {
            count_array[i] += count_array[i - 1];
        }

        // Build output array from right to left to maintain stability
        for (size_t i = count; i > 0; i--) {
            uint32_t key = ((uint32_t)source[i - 1].track_no << 16) | source[i - 1].crc16;
            int      digit = (key >> shift) & 0xFF;
            dest[--count_array[digit]] = source[i - 1];
        }

        // Swap source and dest for next iteration
        TrackEntry *temp = source;
        source = dest;
        dest = temp;
        needs_cleanup = !needs_cleanup;
    }

    // If final result is in dest (not original entries), copy back
    if (source != entries) {
        memcpy(entries, source, count * sizeof(TrackEntry));
    }

    // Free the temporary array
    free(needs_cleanup ? source : dest);
}

// Build track index using radix sort (new manager-based function)
int build_track_index_radix(TrackManager *manager) {
    if (!manager || !manager->entries) return -1;

    size_t count = struct_vector_size(manager->entries);
    if (count == 0) return 0;

    // Clean up existing index
    if (manager->index) {
        free(manager->index->offsets);
        free(manager->index->adf_ids);
        free(manager->index);
        manager->index = NULL;
    }

    // Sort the manager->entries vector directly using radix sort
    // First, create a temporary array for radix sort
    TrackEntry *temp_entries = (TrackEntry *)malloc(count * sizeof(TrackEntry));
    if (!temp_entries) return -1;

    // Copy entries to temp array
    for (size_t i = 0; i < count; i++) {
        temp_entries[i] = *(TrackEntry *)struct_vector_get(manager->entries, i);
    }

    // Sort using radix sort
    radix_sort_tracks(temp_entries, count);

    // Create new index
    manager->index = (TrackIndex *)calloc(1, sizeof(TrackIndex));
    if (!manager->index) {
        free(temp_entries);
        return -1;
    }

    manager->index->num_keys = 160u * 65536u;  // full key space
    manager->index->num_entries = count;

    // Allocate arrays
    manager->index->offsets = (uint32_t *)calloc(manager->index->num_keys + 1, sizeof(uint32_t));
    manager->index->adf_ids = (uint32_t *)malloc(count * sizeof(uint32_t));

    if (!manager->index->offsets || !manager->index->adf_ids) {
        free(manager->index->offsets);
        free(manager->index->adf_ids);
        free(manager->index);
        manager->index = NULL;
        free(temp_entries);
        return -1;
    }

    // First pass: build offsets and copy adf_ids
    size_t adf_pos = 0;
    size_t e = 0;

    for (size_t k = 0; k < manager->index->num_keys; k++) {
        manager->index->offsets[k] = (uint32_t)adf_pos;

        // Find bucket start and size
        size_t   bucket_start = e;
        uint32_t key = (uint32_t)k;

        while (e < manager->index->num_entries) {
            uint32_t entry_key = ((uint32_t)temp_entries[e].track_no << 16) |
                                 temp_entries[e].crc16;
            if (entry_key != key) break;
            e++;
        }

        size_t bucket_size = e - bucket_start;

        if (bucket_size > 0) {
            // Extract adf_ids for this bucket
            uint32_t *bucket_adf_ids = (uint32_t *)malloc(bucket_size * sizeof(uint32_t));
            if (!bucket_adf_ids) {
                free(manager->index->offsets);
                free(manager->index->adf_ids);
                free(manager->index);
                manager->index = NULL;
                free(temp_entries);
                return -1;
            }

            for (size_t i = 0; i < bucket_size; i++) {
                bucket_adf_ids[i] = temp_entries[bucket_start + i].adf_id;
            }

            // Sort bucket using qsort (simpler for small buckets)
            qsort(bucket_adf_ids, bucket_size, sizeof(uint32_t), cmp_uint32);

            // Copy sorted adf_ids to final array
            for (size_t i = 0; i < bucket_size; i++) {
                manager->index->adf_ids[adf_pos + i] = bucket_adf_ids[i];
            }

            adf_pos += bucket_size;
            free(bucket_adf_ids);
        }
    }
    manager->index->offsets[manager->index->num_keys] = (uint32_t)adf_pos;

    free(temp_entries);

    // Free the entries vector after building the index - it's no longer needed
    struct_vector_destroy(manager->entries);
    manager->entries = NULL;

    return 0;
}

// New lookup function that returns adf_ids directly (follows checksum_entries pattern)
int track_lookup_adf_ids(const TrackManager *manager, uint16_t track_no, uint16_t crc16, uint32_t **adf_ids_out, size_t *count_out) {
    if (!manager || !manager->index || !adf_ids_out || !count_out) {
        if (count_out) *count_out = 0;
        if (adf_ids_out) *adf_ids_out = NULL;
        return -1;
    }

    uint32_t key = ((uint32_t)track_no << 16) | crc16;
    uint32_t start = manager->index->offsets[key];
    uint32_t end = manager->index->offsets[key + 1];
    *count_out = end - start;

    if (*count_out == 0) {
        *adf_ids_out = NULL;
        return 0;
    }

    // Return pointer to the adf_ids array starting at the correct offset
    *adf_ids_out = &manager->index->adf_ids[start];
    return 0;
}

// Utility functions
size_t track_entries_count(const TrackManager *manager) {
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

// Manager-based serialization functions (follows checksum_entries pattern)
int track_manager_serialize(const TrackManager *manager, FILE *f) {
    int    bytes_written = 0;
    size_t items_written = 0;
    size_t offsets_size = 0;
    size_t compressed_adf_ids_size = 0;

    if (!manager || !manager->index || !f) return 0;

    // Calculate total compressed size by compressing each bucket separately
    size_t total_compressed_size = 0;
    for (size_t k = 0; k < manager->index->num_keys; k++) {
        uint32_t start = manager->index->offsets[k];
        uint32_t end = manager->index->offsets[k + 1];
        size_t   bucket_size = end - start;

        if (bucket_size > 0) {
            uint8_t *temp_buffer = (uint8_t *)malloc(bucket_size * 5);  // max 5 bytes per uint32
            if (temp_buffer) {
                size_t compressed_size = delta_vbyte_encode(&manager->index->adf_ids[start], bucket_size, temp_buffer);
                total_compressed_size += compressed_size;
                free(temp_buffer);
            }
        }
    }

    // Allocate compressed data buffer
    uint8_t *compressed_adf_ids = (uint8_t *)malloc(total_compressed_size);
    if (!compressed_adf_ids) {
        return 0;
    }

    // Compress each bucket
    size_t compressed_pos = 0;
    for (size_t k = 0; k < manager->index->num_keys; k++) {
        uint32_t start = manager->index->offsets[k];
        uint32_t end = manager->index->offsets[k + 1];
        size_t   bucket_size = end - start;

        if (bucket_size > 0) {
            size_t compressed_size = delta_vbyte_encode(&manager->index->adf_ids[start], bucket_size,
                                                        compressed_adf_ids + compressed_pos);
            compressed_pos += compressed_size;
        }
    }

    // Write header: num_keys, num_entries, compressed_size
    items_written = fwrite(&manager->index->num_keys, sizeof(size_t), 1, f);
    bytes_written += items_written * sizeof(size_t);
    items_written = fwrite(&manager->index->num_entries, sizeof(size_t), 1, f);
    bytes_written += items_written * sizeof(size_t);
    items_written = fwrite(&total_compressed_size, sizeof(size_t), 1, f);
    bytes_written += items_written * sizeof(size_t);

    // Write original offsets array (points to positions in uncompressed adf_ids)
    items_written = fwrite(manager->index->offsets, sizeof(uint32_t), manager->index->num_keys + 1, f);
    offsets_size = items_written * sizeof(uint32_t);
    bytes_written += offsets_size;

    // Write compressed adf_ids data
    items_written = fwrite(compressed_adf_ids, sizeof(uint8_t), total_compressed_size, f);
    compressed_adf_ids_size = items_written * sizeof(uint8_t);
    bytes_written += compressed_adf_ids_size;

    if (debug) {
        size_t uncompressed_size = manager->index->num_entries * sizeof(uint32_t);
        printf("Track Index serialized (");
        printf("offsets: %s", format_size(offsets_size));
        printf(", compressed_adf_ids: %s", format_size(compressed_adf_ids_size));
        printf(", compression ratio: %.1f%%", (double)total_compressed_size / uncompressed_size * 100.0);
        printf(", total: %s)\n", format_size(bytes_written));
    }

    free(compressed_adf_ids);
    return bytes_written;
}

int track_manager_deserialize(TrackManager *manager, FILE *f) {
    if (!manager || !f) return -1;

    // Clean up existing index
    if (manager->index) {
        free(manager->index->offsets);
        free(manager->index->adf_ids);
        free(manager->index);
        manager->index = NULL;
    }

    // Create new index
    manager->index = (TrackIndex *)calloc(1, sizeof(TrackIndex));
    if (!manager->index) return -1;

    // Read header: num_keys, num_entries, compressed_size
    size_t compressed_size;
    if (fread(&manager->index->num_keys, sizeof(size_t), 1, f) != 1 ||
        fread(&manager->index->num_entries, sizeof(size_t), 1, f) != 1 ||
        fread(&compressed_size, sizeof(size_t), 1, f) != 1) {
        free(manager->index);
        manager->index = NULL;
        return -1;
    }

    // Allocate and read original offsets array
    manager->index->offsets = (uint32_t *)malloc((manager->index->num_keys + 1) * sizeof(uint32_t));
    if (!manager->index->offsets ||
        fread(manager->index->offsets, sizeof(uint32_t), manager->index->num_keys + 1, f) != manager->index->num_keys + 1) {
        free(manager->index->offsets);
        free(manager->index);
        manager->index = NULL;
        return -1;
    }

    // Allocate and read compressed adf_ids data
    uint8_t *compressed_adf_ids = (uint8_t *)malloc(compressed_size * sizeof(uint8_t));
    if (!compressed_adf_ids ||
        fread(compressed_adf_ids, sizeof(uint8_t), compressed_size, f) != compressed_size) {
        free(manager->index->offsets);
        free(compressed_adf_ids);
        free(manager->index);
        manager->index = NULL;
        return -1;
    }

    // Allocate adf_ids array
    manager->index->adf_ids = (uint32_t *)malloc(manager->index->num_entries * sizeof(uint32_t));
    if (!manager->index->adf_ids) {
        free(manager->index->offsets);
        free(compressed_adf_ids);
        free(manager->index);
        manager->index = NULL;
        return -1;
    }

    // Decompress each bucket back to original positions
    size_t compressed_pos = 0;
    for (size_t k = 0; k < manager->index->num_keys; k++) {
        uint32_t start = manager->index->offsets[k];
        uint32_t end = manager->index->offsets[k + 1];
        size_t   bucket_size = end - start;

        if (bucket_size > 0) {
            // Decompress this bucket
            size_t bytes_consumed = delta_vbyte_decode(
                compressed_adf_ids + compressed_pos,
                compressed_size - compressed_pos,  // remaining compressed data
                &manager->index->adf_ids[start],
                bucket_size);

            if (bytes_consumed == 0) {
                // Decompression failed
                free(manager->index->offsets);
                free(manager->index->adf_ids);
                free(compressed_adf_ids);
                free(manager->index);
                manager->index = NULL;
                return -1;
            }

            compressed_pos += bytes_consumed;
        }
    }

    free(compressed_adf_ids);
    return 0;
}
