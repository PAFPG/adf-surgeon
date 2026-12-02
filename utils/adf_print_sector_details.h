// adf_print_sector_details.h

#ifndef ADF_PRINT_SECTOR_DETAILS_H
#define ADF_PRINT_SECTOR_DETAILS_H

#include "adf_operations.h"

void adf_display_sector_hex(const ADF_File* adf, vector_t* sectors);
void print_buffer_as_hex(uint8_t* buffer, size_t buffer_size, uint32_t buffer_offset_in_adf);

void print_block_bam(const ADF_File* adf, uint32_t sector);
void print_block_bam_diff(const ADF_File* adf, const ADF_File* adf2, uint32_t sector_1, uint32_t sector_2);
void print_bam_rebuild_changes(const ADF_File* before, const ADF_File* after);

void print_block_diff_details(const ADF_File* adf, uint32_t sector, const ADF_File* adf2, uint32_t sector2, int only_diff, int block_type);
void adf_show_sector_details(const ADF_File* adf, vector_t* sectors, int block_type);

void print_bootblock_block_details(const ADF_File* adf, uint32_t sector, int print_header);
void print_bam_block_details(const ADF_File* adf, uint32_t sector, int force_type);

#endif  // ADF_PRINT_SECTOR_DETAILS_H
