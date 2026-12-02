#ifndef ADF_CHECKSUMS_H
#define ADF_CHECKSUMS_H

#include <stdint.h>
#include "adf_operations.h"

typedef struct
{
    uint32_t adf_crc32;
    uint32_t doscopy_crc32;
    uint32_t bamcopy_crc32;
} AdfCrcSet;

// ADF checksum calculation functions

// Calculate CRC32 of entire ADF file
uint32_t calculate_adf_crc32(ADF_File* adf);

// Calculate CRC32 of ADF BAM copy
uint32_t calculate_adf_crc32_bamcopy(ADF_File* adf);

// Calculate CRC32 of ADF DOS copy
uint32_t calculate_adf_crc32_doscopy(ADF_File* adf);

AdfCrcSet calculate_adf_crcs(ADF_File* adf);

#endif  // ADF_CHECKSUMS_H
