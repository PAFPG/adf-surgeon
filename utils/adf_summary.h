#ifndef ADF_SUMMARY_H
#define ADF_SUMMARY_H

#include <stdbool.h>
#include <stddef.h>

#include "adf_operations.h"

/* Condensed health verdict of a whole ADF image, gathered without printing
 * anything, so the same calculation can be reused outside the console output
 * (batch reports). */
typedef enum
{
    ADF_SUMMARY_VERDICT_OK = 0,      /* nothing suspicious found */
    ADF_SUMMARY_VERDICT_WARNING = 1, /* image readable but not pristine */
    ADF_SUMMARY_VERDICT_BAD = 2      /* filesystem or media is damaged */
} AdfSummaryVerdict;

typedef struct
{
    /* Image */
    bool        is_nodos; /* bootblock does not declare an AmigaDOS filesystem */
    bool        is_dos;   /* AmigaDOS filesystem with a locatable rootblock */
    bool        is_overdump;
    bool        is_underdump;
    const char *disk_type; /* borrowed, never NULL */

    /* Bootblock */
    bool        bootblock_recognized;
    bool        bootblock_bootable;
    bool        bootblock_virus;
    bool        bootblock_checksum_valid;
    const char *bootblock_name; /* borrowed, NULL when unrecognized */

    /* Filesystem */
    bool rootblock_present;
    bool rootblock_valid; /* type + checksum */
    bool bitmap_flag_valid;
    bool bam_present;
    bool bam_valid; /* checksum + pointer + rootblock/BAM allocation */

    /* Media */
    size_t bad_sectors;
    size_t duplicated_tracks;

    /* Directory */
    size_t files_total;
    size_t files_damaged;
    size_t issues;

    AdfSummaryVerdict verdict;
} AdfSummary;

/* Collects the summary of adf. Never prints and never modifies the image. */
void adf_collect_summary(ADF_File *adf, AdfSummary *summary);

/* "OK" / "Warning" / "Damaged" for the given verdict. */
const char *adf_summary_verdict_name(AdfSummaryVerdict verdict);

#endif  // ADF_SUMMARY_H
