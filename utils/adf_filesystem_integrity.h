#ifndef ADF_FILESYSTEM_INTEGRITY_H
#define ADF_FILESYSTEM_INTEGRITY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "adf_operations.h"

typedef struct
{
    bool     present;
    uint32_t sector;
    bool     type_valid;
    bool     checksum_valid;
    bool     bitmap_flag_valid;
    uint32_t bitmap_sector;
    bool     bitmap_pointer_valid;
    uint32_t created_days;
    uint32_t created_mins;
    uint32_t created_ticks;
    uint32_t modified_days;
    uint32_t modified_mins;
    uint32_t modified_ticks;
    uint32_t root_modified_days;
    uint32_t root_modified_mins;
    uint32_t root_modified_ticks;
} AdfRootblockIntegrity;

typedef struct
{
    bool     present;
    uint32_t sector;
    bool     checksum_valid;
    bool     rootblock_allocated;
    bool     bam_allocated;
    size_t   bootblock_free_sectors;
    int      used_sectors;
    int      free_sectors;
} AdfBamIntegrity;

typedef struct
{
    AdfRootblockIntegrity rootblock;
    AdfBamIntegrity       bam;
} AdfFilesystemIntegrity;

void adf_validate_filesystem_integrity(const ADF_File *adf, AdfFilesystemIntegrity *integrity);

#endif  // ADF_FILESYSTEM_INTEGRITY_H