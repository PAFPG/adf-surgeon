#ifndef ADF_CHECKSUM_MANAGERS_H
#define ADF_CHECKSUM_MANAGERS_H

#include "checksum_entries.h"

// Individual manager types for each checksum category
typedef CRC32Manager AdfCRC32Manager;
typedef CRC16Manager BootblockCRC16Manager;
typedef CRC16Manager WithoutBootblockCRC16Manager;
typedef CRC16Manager RootblockCRC16Manager;
typedef CRC16Manager DisknameCRC16Manager;
typedef CRC32Manager DoscopyCRC32Manager;
typedef CRC32Manager BamcopyCRC32Manager;

// Creation functions for each manager type (just aliases)
#define bootblock_crc16_manager_create() bootblock_crc16_manager_create()
#define without_bootblock_crc16_manager_create() without_bootblock_crc16_manager_create()
#define rootblock_crc16_manager_create() rootblock_crc16_manager_create()
#define diskname_crc16_manager_create() diskname_crc16_manager_create()
#define adf_crc32_manager_create() adf_crc32_manager_create()
#define doscopy_crc32_manager_create() doscopy_crc32_manager_create()
#define bamcopy_crc32_manager_create() bamcopy_crc32_manager_create()

// Destruction functions
#define bootblock_crc16_manager_destroy(manager) crc16_manager_destroy(manager)
#define without_bootblock_crc16_manager_destroy(manager) crc16_manager_destroy(manager)
#define rootblock_crc16_manager_destroy(manager) crc16_manager_destroy(manager)
#define diskname_crc16_manager_destroy(manager) crc16_manager_destroy(manager)
#define adf_crc32_manager_destroy(manager) crc32_manager_destroy(manager)
#define doscopy_crc32_manager_destroy(manager) crc32_manager_destroy(manager)
#define bamcopy_crc32_manager_destroy(manager) crc32_manager_destroy(manager)

// Add entry functions
#define bootblock_crc16_entry_add(manager, crc16, adf_id) crc16_entry_add(manager, crc16, adf_id)
#define without_bootblock_crc16_entry_add(manager, crc16, adf_id) crc16_entry_add(manager, crc16, adf_id)
#define rootblock_crc16_entry_add(manager, crc16, adf_id) crc16_entry_add(manager, crc16, adf_id)
#define diskname_crc16_entry_add(manager, crc16, adf_id) crc16_entry_add(manager, crc16, adf_id)
#define adf_crc32_entry_add(manager, crc32, adf_id) crc32_entry_add(manager, crc32, adf_id)
#define doscopy_crc32_entry_add(manager, crc32, adf_id) crc32_entry_add(manager, crc32, adf_id)
#define bamcopy_crc32_entry_add(manager, crc32, adf_id) crc32_entry_add(manager, crc32, adf_id)

// Build index functions
#define bootblock_crc16_build_index(manager) build_crc16_index_radix_radix(manager)
#define without_bootblock_crc16_build_index(manager) build_crc16_index_radix(manager)
#define rootblock_crc16_build_index(manager) build_crc16_index_radix(manager)
#define diskname_crc16_build_index(manager) build_crc16_index_radix(manager)
#define adf_crc32_build_index(manager) build_crc32_index_radix(manager)
#define doscopy_crc32_build_index(manager) build_crc32_index_radix(manager)
#define bamcopy_crc32_build_index(manager) build_crc32_index_radix(manager)

// Lookup functions (return all entries with matching checksum)
#define bootblock_crc16_lookup(manager, key, count_out) crc16_lookup(manager, key, count_out)
#define without_bootblock_crc16_lookup(manager, key, count_out) crc16_lookup(manager, key, count_out)
#define rootblock_crc16_lookup(manager, key, count_out) crc16_lookup(manager, key, count_out)
#define diskname_crc16_lookup(manager, key, count_out) crc16_lookup(manager, key, count_out)
#define adf_crc32_lookup(manager, key, count_out) crc32_lookup(manager, key, count_out)
#define doscopy_crc32_lookup(manager, key, count_out) crc32_lookup(manager, key, count_out)
#define bamcopy_crc32_lookup(manager, key, count_out) crc32_lookup(manager, key, count_out)

// New lookup functions that return adf_ids directly (recommended)
#define bootblock_crc16_lookup_adf_ids(manager, key, adf_ids_out, count_out) crc16_lookup_adf_ids(manager, key, adf_ids_out, count_out)
#define without_bootblock_crc16_lookup_adf_ids(manager, key, adf_ids_out, count_out) crc16_lookup_adf_ids(manager, key, adf_ids_out, count_out)
#define rootblock_crc16_lookup_adf_ids(manager, key, adf_ids_out, count_out) crc16_lookup_adf_ids(manager, key, adf_ids_out, count_out)
#define diskname_crc16_lookup_adf_ids(manager, key, adf_ids_out, count_out) crc16_lookup_adf_ids(manager, key, adf_ids_out, count_out)
#define adf_crc32_lookup_adf_ids(manager, key, adf_ids_out, count_out) crc32_lookup_adf_ids(manager, key, adf_ids_out, count_out)
#define doscopy_crc32_lookup_adf_ids(manager, key, adf_ids_out, count_out) crc32_lookup_adf_ids(manager, key, adf_ids_out, count_out)
#define bamcopy_crc32_lookup_adf_ids(manager, key, adf_ids_out, count_out) crc32_lookup_adf_ids(manager, key, adf_ids_out, count_out)

// Count functions
#define bootblock_crc16_entries_count(manager) crc16_entries_count(manager)
#define without_bootblock_crc16_entries_count(manager) crc16_entries_count(manager)
#define rootblock_crc16_entries_count(manager) crc16_entries_count(manager)
#define diskname_crc16_entries_count(manager) crc16_entries_count(manager)
#define adf_crc32_entries_count(manager) crc32_entries_count(manager)
#define doscopy_crc32_entries_count(manager) crc32_entries_count(manager)
#define bamcopy_crc32_entries_count(manager) crc32_entries_count(manager)

// Serialization functions
#define bootblock_crc16_index_serialize(manager, f) crc16_index_serialize(manager, f)
#define without_bootblock_crc16_index_serialize(manager, f) crc16_index_serialize(manager, f)
#define rootblock_crc16_index_serialize(manager, f) crc16_index_serialize(manager, f)
#define diskname_crc16_index_serialize(manager, f) crc16_index_serialize(manager, f)
#define adf_crc32_index_serialize(manager, f) crc32_index_serialize(manager, f)
#define doscopy_crc32_index_serialize(manager, f) crc32_index_serialize(manager, f)
#define bamcopy_crc32_index_serialize(manager, f) crc32_index_serialize(manager, f)

#define bootblock_crc16_index_deserialize(manager, f) crc16_index_deserialize(manager, f)
#define without_bootblock_crc16_index_deserialize(manager, f) crc16_index_deserialize(manager, f)
#define rootblock_crc16_index_deserialize(manager, f) crc16_index_deserialize(manager, f)
#define diskname_crc16_index_deserialize(manager, f) crc16_index_deserialize(manager, f)
#define adf_crc32_index_deserialize(manager, f) crc32_index_deserialize(manager, f)
#define doscopy_crc32_index_deserialize(manager, f) crc32_index_deserialize(manager, f)
#define bamcopy_crc32_index_deserialize(manager, f) crc32_index_deserialize(manager, f)

#endif  // ADF_CHECKSUM_MANAGERS_H
