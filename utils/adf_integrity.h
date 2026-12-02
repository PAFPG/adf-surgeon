#ifndef ADF_INTEGRITY_H
#define ADF_INTEGRITY_H

#include <stdbool.h>
#include <stdint.h>

#include "adf_operations.h"

typedef struct
{
    uint32_t sector;
    char     block_type[24];
    char     field_name[24];
    char     problem[64];
} AdfIntegrityProblem;

typedef struct
{
    bool            file_or_dir_header;
    bool            parent;
    bool            date;
    bool            file_extension;
    bool            blocks;
    bool            bam;
    struct_vector_t problems;
} AdfEntryIntegrity;

void adf_entry_integrity_init(AdfEntryIntegrity *integrity);
void adf_entry_integrity_cleanup(AdfEntryIntegrity *integrity);
bool adf_is_amiga_date_valid(uint32_t days_be, uint32_t mins_be, uint32_t ticks_be);
bool adf_is_valid_ofs_data_block(const ADF_File *adf, uint32_t sector);
bool adf_entry_can_be_undeleted(const DirectoryEntry *entry, const AdfEntryIntegrity *integrity);
bool adf_entry_can_be_relocated(const DirectoryEntry *entry, const AdfEntryIntegrity *integrity);
void adf_validate_directory_entry_integrity(const ADF_File *adf, const DirectoryEntry *entry, AdfEntryIntegrity *integrity);

#endif  // ADF_INTEGRITY_H
