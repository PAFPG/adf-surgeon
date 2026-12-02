#ifndef CHECKSUM_ENTRIES_H
#define CHECKSUM_ENTRIES_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include "vector.h"

// Entry types
typedef struct
{
    uint16_t crc16;
    uint32_t adf_id;
} CRC16Entry;

typedef struct
{
    uint32_t crc32;
    uint32_t adf_id;
} CRC32Entry;

// Index structures (following tracks_flat_index pattern)
typedef struct
{
    uint32_t *offsets;      // size = 65536+1 (full CRC16 space)
    uint32_t *adf_ids;      // corresponding adf_ids
    size_t    num_keys;     // 65536 for CRC16
    size_t    num_entries;  // total number of entries
} CRC16Index;

typedef struct
{
    uint32_t *offsets;      // offsets for hash buckets (for proper serialization/lookup)
    uint32_t *crc32s;       // sorted CRC32 values
    uint32_t *adf_ids;      // corresponding adf_ids
    size_t    num_keys;     // number of hash buckets
    size_t    num_entries;  // total number of entries
} CRC32Index;

// Manager structures
typedef struct
{
    struct_vector_t *entries;  // vector of CRC16Entry during building (freed after index build)
    CRC16Index      *index;    // built index for fast lookup
} CRC16Manager;

typedef struct
{
    struct_vector_t *entries;  // vector of CRC32Entry during building (freed after index build)
    CRC32Index      *index;    // built index for fast lookup
} CRC32Manager;

// Create and destroy managers
CRC16Manager *crc16_manager_create(void);
CRC32Manager *crc32_manager_create(void);
void          crc16_manager_destroy(CRC16Manager *manager);
void          crc32_manager_destroy(CRC32Manager *manager);

// Add entries
int crc16_entry_add(CRC16Manager *manager, uint16_t crc16, uint32_t adf_id);
int crc32_entry_add(CRC32Manager *manager, uint32_t crc32, uint32_t adf_id);

// Build indexes
int build_crc16_index(CRC16Manager *manager);
int build_crc16_index_radix(CRC16Manager *manager);
int build_crc32_index(CRC32Manager *manager);
int build_crc32_index_radix(CRC32Manager *manager);

// New lookup functions that return adf_ids directly (recommended)
int crc16_lookup_adf_ids(const CRC16Manager *manager, uint16_t crc16, uint32_t **adf_ids_out, size_t *count_out);
int crc32_lookup_adf_ids(const CRC32Manager *manager, uint32_t crc32, uint32_t **adf_ids_out, size_t *count_out);

// Utility functions
size_t crc16_entries_count(const CRC16Manager *manager);
size_t crc32_entries_count(const CRC32Manager *manager);

// Serialization
int crc16_index_serialize(const CRC16Manager *manager, FILE *f);
int crc32_index_serialize(const CRC32Manager *manager, FILE *f);
int crc16_index_deserialize(CRC16Manager *manager, FILE *f);
int crc32_index_deserialize(CRC32Manager *manager, FILE *f);

// Specific manager creation functions (convenience aliases)
CRC16Manager *bootblock_crc16_manager_create(void);
CRC16Manager *without_bootblock_crc16_manager_create(void);
CRC16Manager *rootblock_crc16_manager_create(void);
CRC16Manager *diskname_crc16_manager_create(void);
CRC32Manager *adf_crc32_manager_create(void);
CRC32Manager *doscopy_crc32_manager_create(void);
CRC32Manager *bamcopy_crc32_manager_create(void);

#endif  // CHECKSUM_ENTRIES_H
