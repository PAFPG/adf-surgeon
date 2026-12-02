#ifndef ADF_REPAIR_H
#define ADF_REPAIR_H

#include <stdint.h>

#include "adf_operations.h"
#include "adf_issues.h"

#define ADF_REPAIR_FALLBACK_LABEL "PAFPG Salvaged Disk"

typedef struct
{
    int          bootblock_repaired;
    int          rootblock_repaired;
    int          bam_repaired;
    int          hash_table_repaired;
    int          checksums_repaired;
    int          dates_repaired;
    int          validation_ok;
    int          already_valid;
    uint32_t     recovered_entries;
    uint32_t     allocated_sectors;
    uint32_t     todo_count;
    AdfIssueList issues;
} AdfRepairReport;

int  adf_repair(ADF_File* adf, AdfRepairReport* report);
void adf_repair_report_cleanup(AdfRepairReport* report);
/* Restore only verified OFS data blocks; never change boot or allocation metadata. */
int adf_repair_saddam_data(ADF_File* adf, size_t* restored, size_t* rejected);
/* Describe actual sector changes against original_data; caller owns details. */
int adf_repair_describe_changes(const ADF_File* adf, string_vector_t* details);
int adf_repair_describe_issues(const ADF_File* adf, const AdfIssueList* issues,
                               bool include_code, string_vector_t* details);

#endif
