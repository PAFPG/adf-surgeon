#ifndef TRACKS_FLAT_INDEX_H
#define TRACKS_FLAT_INDEX_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include "vector.h"

// An entry in the posting list (during building phase)
typedef struct
{
    uint32_t adf_id;    // 0..1M
    uint16_t crc16;     // track CRC16
    uint16_t track_no;  // 0..159
} TrackEntry;

// Index structure (follows checksum_entries pattern)
typedef struct
{
    uint32_t *offsets;      // size = num_keys+1 (160 * 65536 + 1)
    uint32_t *adf_ids;      // corresponding adf_ids (size = num_entries) - uncompressed for fast lookup
    size_t    num_keys;     // 160 * 65536 ≈ 10.5M
    size_t    num_entries;  // total number of entries (160M)
} TrackIndex;

// Manager structure (follows checksum_entries pattern)
typedef struct
{
    struct_vector_t *entries;  // vector of TrackEntry during building (freed after index build)
    TrackIndex      *index;    // built index for fast lookup
} TrackManager;

// Create and destroy manager
TrackManager *track_manager_create(void);
void          track_manager_destroy(TrackManager *manager);

// Add entries
int track_entry_add(TrackManager *manager, uint16_t track_no, uint16_t crc16, uint32_t adf_id);

// New manager-based index building
int build_track_index_radix(TrackManager *manager);

// Lookup functions
int track_lookup_adf_ids(const TrackManager *manager, uint16_t track_no, uint16_t crc16, uint32_t **adf_ids_out, size_t *count_out);

// Utility functions
size_t track_entries_count(const TrackManager *manager);

// Cleanup
void track_manager_destroy(TrackManager *manager);

// Serialization
int track_manager_serialize(const TrackManager *manager, FILE *f);
int track_manager_deserialize(TrackManager *manager, FILE *f);

#endif  // TRACKS_FLAT_INDEX_H
