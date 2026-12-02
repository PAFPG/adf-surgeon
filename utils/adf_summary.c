#include <stdlib.h>
#include <string.h>

#include "adf_summary.h"

#include "adf_filesystem_integrity.h"
#include "adf_integrity.h"
#include "adf_issues.h"
#include "bootblock.h"
#include "constants.h"
#include "globals.h"

static void collect_bootblock(ADF_File *adf, AdfSummary *summary) {
    summary->bootblock_checksum_valid = adf_is_bootblock_checksum_correct(adf->data);

    const BootBlockRecognitionResult result = identify_bootblock_from_adf(adf);
    const bootblock_t               *bootblock = result.bootblock;
    if (bootblock == NULL || result.recognized_by == RECOGNIZED_BY_UNRECOGNIZED) {
        return;
    }

    summary->bootblock_recognized = true;
    summary->bootblock_bootable = bootblock->bootable != 0;
    summary->bootblock_virus = strcmp(bootblock->class, "v") == 0;
    summary->bootblock_name = bootblock->name;
}

static void collect_media(const ADF_File *adf, AdfSummary *summary) {
    /* The summary only needs counts, so mute the console for the operations
     * that can print their findings. */
    const bool saved_show_messages = show_messages;
    show_messages = false;

    summary->duplicated_tracks = adf_find_duplicated_tracks(adf, true);

    vector_t sectors;
    vector_init(&sectors);
    BlockIntegrityParams params = {
      .only_bad = true,
      .block_type = -1,
      .internal_only = true};
    ReturnListBlocks blocks = adf_list_blocks(adf, &params, &sectors);
    summary->bad_sectors = blocks.bad_sectors;
    adf_free_list_blocks(&blocks);
    vector_cleanup(&sectors);

    show_messages = saved_show_messages;
}

static void collect_directory(const ADF_File *adf, AdfSummary *summary) {
    DirectoryEntries entries;
    DirectoryEntries_init(&entries);
    DirFlags dir_flags = {0};

    adf_get_dir_light(adf, NULL, &entries, &dir_flags);
    for (size_t index = 0; index < entries.size; ++index) {
        AdfEntryIntegrity integrity;
        adf_validate_directory_entry_integrity(adf, &entries.array[index], &integrity);
        if (!(integrity.file_or_dir_header && integrity.parent && integrity.date &&
              integrity.file_extension && integrity.blocks && integrity.bam)) {
            summary->files_damaged++;
        }
        adf_entry_integrity_cleanup(&integrity);
    }
    summary->files_total = entries.size;
    DirectoryEntries_free(&entries);
}

static AdfSummaryVerdict get_verdict(const AdfSummary *summary) {
    /* A NoDOS image has no filesystem to judge, so only the media matters; an
     * image whose bootblock claims AmigaDOS but has no usable rootblock is
     * damaged. */
    if (summary->bootblock_virus ||
        summary->bad_sectors > 0 ||
        summary->files_damaged > 0 ||
        summary->is_underdump ||
        (!summary->is_nodos && !summary->is_dos) ||
        (summary->is_dos && (!summary->rootblock_valid || !summary->bam_valid))) {
        return ADF_SUMMARY_VERDICT_BAD;
    }

    if (summary->issues > 0 ||
        summary->duplicated_tracks > 0 ||
        summary->is_overdump ||
        !summary->bootblock_checksum_valid ||
        (summary->is_dos && !summary->bitmap_flag_valid)) {
        return ADF_SUMMARY_VERDICT_WARNING;
    }

    return ADF_SUMMARY_VERDICT_OK;
}

void adf_collect_summary(ADF_File *adf, AdfSummary *summary) {
    memset(summary, 0, sizeof(*summary));

    summary->is_nodos = adf->is_nodos != 0;
    summary->is_dos = !summary->is_nodos && adf->rootblock_sector != -1;
    summary->is_overdump = adf->is_overdump != 0;
    summary->is_underdump = adf->is_underdump != 0;
    summary->disk_type = get_disk_type_string(adf);

    collect_bootblock(adf, summary);

    if (summary->is_dos) {
        AdfFilesystemIntegrity integrity;
        adf_validate_filesystem_integrity(adf, &integrity);

        summary->rootblock_present = integrity.rootblock.present;
        summary->rootblock_valid = integrity.rootblock.present &&
                                   integrity.rootblock.type_valid &&
                                   integrity.rootblock.checksum_valid;
        summary->bitmap_flag_valid = integrity.rootblock.bitmap_flag_valid;
        summary->bam_present = integrity.bam.present;
        summary->bam_valid = integrity.bam.present &&
                             integrity.rootblock.bitmap_pointer_valid &&
                             integrity.bam.checksum_valid &&
                             integrity.bam.rootblock_allocated &&
                             integrity.bam.bam_allocated;

        collect_directory(adf, summary);
    }

    collect_media(adf, summary);

    AdfIssueList issues;
    adf_detect_issues(adf, &issues);
    summary->issues = issues.size;
    adf_issue_list_cleanup(&issues);

    summary->verdict = get_verdict(summary);
}

const char *adf_summary_verdict_name(AdfSummaryVerdict verdict) {
    switch (verdict) {
        case ADF_SUMMARY_VERDICT_OK:
            return VALUE_OK;
        case ADF_SUMMARY_VERDICT_WARNING:
            return "Warning";
        case ADF_SUMMARY_VERDICT_BAD:
            return VALUE_NOT_OK;
        default:
            return MARK_NA_WORD;
    }
}
