#include <stdio.h>
#include <string.h>

#include "../utils/adf_filesystem_integrity.h"
#include "../utils/adf_integrity.h"
#include "../utils/adf_issues.h"
#include "../utils/adf_operations.h"
#include "../utils/adf_print_sector_details.h"
#include "../utils/adf_summary.h"
#include "../utils/blocks.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "../utils/color.h"
#include "../utils/pl_enc.h"
#include "../utils/bootblock.h"
#include "../utils/print.h"
#include "command.h"
#include "commands.h"

#define CMD_REPORT "report"
#define CMD_REPORT_PARAMS "<adf> [--brief] [--verbose]"
#define CMD_REPORT_DESC "Display ADF information and report issues"
#define CMD_REPORT_PARAMS_VALUES                                                    \
    "  " PARAM_ADF                                                                  \
    "  --brief          = print only a few lines with the overall health verdict\n" \
    "  --verbose, -v    = include detailed block dumps and integrity information\n"
#define CMD_REPORT_EXAMPLE                                         \
    "  " CMD_REPORT                                                \
    " disk.adf = display disk.adf information and report issues\n" \
    "  " CMD_REPORT                                                \
    " disk.adf --brief = display a short health summary of disk.adf"

static void print_detected_issues(const ADF_File* adf) {
    AdfIssueList issues;
    bool         found = false;

    /* Only "Issue"/"Problems" appear here, so align to the longer of the two
     * instead of the full field width, which would indent every line. */
    const size_t label_len = strlen("Problems");

    adf_detect_issues(adf, &issues);
    print_header("Detected issues", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);

    for (size_t issue_index = 0; issue_index < issues.size; ++issue_index) {
        char description[256];

        adf_issue_format(adf, &issues.items[issue_index], show_verbose_messages,
                         description, sizeof(description));
        print_field_label_len("Issue", label_len);
        print_field_string(description, FIELD_LEN, C_BAD, SD_NL);
        found = true;
    }

    if (!found) {
        print_field_label_len("Problems", label_len);
        print_field_string("none", FIELD_LEN, C_GOOD, SD_NL);
    }
    adf_issue_list_cleanup(&issues);
}

/* Appends "<marker><label>" to text, comma-separating from what is already
 * there, so each item of a brief line carries its own status marker and colour
 * (the separators stay neutral, so a mixed line reads at a glance). */
static void append_brief_item_labelled(char* text, size_t text_size, const char* label, bool ok) {
    size_t length = strlen(text);

    snprintf(text + length, text_size - length, "%s%s%s%s%s",
             length > 0 ? ", " : "",
             ok ? C_GOOD : C_BAD,
             ok ? MARKER_OK : MARKER_ERR,
             label,
             C_RST);
}

/* Same, for items whose label is the name followed by "OK"/"NOT OK". */
static void append_brief_item(char* text, size_t text_size, const char* item, bool ok) {
    char label[64];

    snprintf(label, sizeof(label), "%s %s", item, ok ? VALUE_OK : VALUE_NOT_OK);
    append_brief_item_labelled(text, text_size, label, ok);
}

/* One "Label : value" row coloured and marked by ok. */
static void print_brief_status(const char* label, bool ok, const char* text) {
    print_field_label_len(label, FIELD_LEN);
    print_field_string_with_icon(text, FIELD_LEN, ok ? C_GOOD : C_BAD, SD_NL,
                                 ok ? MARKER_OK : MARKER_ERR);
}

/* Same row, but for text whose items already carry their own markers and
 * colours, so it is printed verbatim rather than coloured and padded as a
 * whole (embedded escapes would break the field width anyway). */
static void print_brief_items(const char* label, const char* text) {
    print_field_label_len(label, FIELD_LEN);
    print_field_string_preformatted(text, SD_NL);
}

/* Prints the health verdict and just the lines that need attention: a healthy
 * area says nothing, so a clean disk is a single Verdict line. */
static void print_brief_report(ADF_File* adf) {
    AdfSummary summary;
    char       text[512] = {0};  // roomy enough for the per-item colour escapes

    adf_collect_summary(adf, &summary);

    if (summary.bootblock_virus || !summary.bootblock_checksum_valid) {
        snprintf(text, sizeof(text), "%s%s%s",
                 summary.bootblock_virus ? "VIRUS: " : "",
                 summary.bootblock_recognized ? summary.bootblock_name : "unrecognized",
                 summary.bootblock_checksum_valid ? "" : ", bad checksum");
        print_brief_status("Bootblock", false, text);
    }

    if (summary.is_dos) {
        if (!summary.rootblock_valid || !summary.bam_valid || !summary.bitmap_flag_valid) {
            text[0] = '\0';
            append_brief_item(text, sizeof(text), "Rootblock", summary.rootblock_valid);
            append_brief_item(text, sizeof(text), "BAM", summary.bam_valid);
            append_brief_item_labelled(text, sizeof(text),
                                       summary.bitmap_flag_valid ? "Disk Validated" : "Disk NOT Validated",
                                       summary.bitmap_flag_valid);
            print_brief_items("Filesystem", text);
        }

        if (summary.files_damaged > 0) {
            snprintf(text, sizeof(text), "%zu of %zu damaged", summary.files_damaged, summary.files_total);
            print_brief_status("Files", false, text);
        }
    } else if (!summary.is_nodos) {
        print_brief_status("Filesystem", false, "AmigaDOS declared, but no rootblock found");
    }

    if (summary.bad_sectors > 0 || summary.duplicated_tracks > 0 ||
        summary.is_overdump || summary.is_underdump) {
        text[0] = '\0';
        if (summary.bad_sectors > 0) {
            snprintf(text, sizeof(text), "%zu bad blocks", summary.bad_sectors);
        }
        if (summary.duplicated_tracks > 0) {
            size_t length = strlen(text);
            snprintf(text + length, sizeof(text) - length, "%s%zu duplicated tracks",
                     length > 0 ? ", " : "", summary.duplicated_tracks);
        }
        if (summary.is_overdump || summary.is_underdump) {
            size_t length = strlen(text);
            snprintf(text + length, sizeof(text) - length, "%s%s",
                     length > 0 ? ", " : "",
                     summary.is_underdump ? "underdump" : "overdump");
        }
        print_brief_status("Media", false, text);
    }

    if (summary.issues > 0) {
        snprintf(text, sizeof(text), "%zu detected", summary.issues);
        print_brief_status("Issues", false, text);
    }

    const char* verdict_color = C_BAD;
    const char* verdict_marker = MARKER_ERR;
    if (summary.verdict == ADF_SUMMARY_VERDICT_OK) {
        verdict_color = C_GOOD;
        verdict_marker = MARKER_OK;
    } else if (summary.verdict == ADF_SUMMARY_VERDICT_WARNING) {
        verdict_color = C_WARNING;
        verdict_marker = MARKER_WARN;
    }
    print_field_label_len("Verdict", FIELD_LEN);
    print_field_string_with_icon(adf_summary_verdict_name(summary.verdict), FIELD_LEN,
                                 verdict_color, SD_NL, verdict_marker);
}

static int execute(int params_count, char* params[]) {
    int errorlevel = EXIT_SUCCESS;

    ADF_File* adf = NULL;

    bool brief = check_param(&params_count, params, "--brief");

    errorlevel = open_adf_arg(params_count, params, 3, &command_report, 2, &adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (brief) {
        print_brief_report(adf);
        goto cleanup;
    }

    AdfFilesystemIntegrity filesystem_integrity;
    adf_validate_filesystem_integrity(adf, &filesystem_integrity);

    // Print ADF file information
    // Disk file system, Bootable, Bootblock ?, Rootblock OK?, Validation OK?, BAM @, BAM OK?, Used sectors/bytes/%/BAM %, Free sectors/bytes/%/BAM %,
    /*
ADF
-------------------------------
    Size: xxxx (DD/HD/underdump/overdump)
Filename: xxxx
Write protected: Yes (Read only)
   Crc32:
     Md5:
    sha1:

   TOSEC tags:
      Title:
      Year:
      Publisher/Author:
      Cracked by:
      Translated:
      Bad dump:
      Virus:
   TOSEC:
   ADF-W:

Bootblock
Disk Type: DOS - OFS
Checksum correct ? Yes/No
Bootable: Yes
---------
|       |
---------

AmigaDOS only :

AmigaDOS (Rootblock)
----------
Disk Name:
Old Disk Name: ______xcxsds
Creation Date:
Last root modification date:
Last disk modification date:

AmigaDOS (BAM)
----------
BAM sector: 881
BAM Valid: YES
Used blocks: X
Free blocks: X
Used sectors: 1000
Used sectors (by sector identification): 1002
Used %: 40%

Free sectors: 1500
Free %: 60%
Checksum correct: Yes

s/startup-sequence
------------
........

system-configuration
------------


Directory
Files:
Directories:
PL chars format: xJP/AmigaPL

...

Deleted entries
...[del]

Orphans
...orphan

Problems found:

- Wrong dates:
- Wrong entries in rootblock BAM table
- Virus in bootblock
-
- duplicated sectors/tracks
- bad sectors/crc errors
- inconsistent BAM
- unrecognized sectors
- underdump/overdump
*/
    int   label_len = FIELD_LEN;
    char  date[DATE_LENGTH + 1] = {0};
    char* hash = NULL;

    print_header("ADF Image Info", C_HEADER, NULL, HDR_STYLE_DOUBLE);

    print_field_label_len("File Name", label_len);
    print_field_string(adf->filename, FIELD_LEN, C_DEF, SD_NL);

    print_field_label_len("File Size", label_len);
    char file_size[255 + 1] = {0};
    snprintf(file_size, sizeof(file_size), "%zu (%s%s%s)",
             adf->filesize,
             adf->is_hd ? "HD" : "DD",
             adf->is_overdump ? " / Overdump" : "",
             adf->is_underdump ? " / Underdump" : "");
    print_field_string(file_size, FIELD_LEN, C_DEF, SD_NL);

    print_field_label_len("Sectors", label_len);
    print_field_number(adf->num_sectors, FIELD_LEN, C_DEF, SD_NL);

    print_field_label_len("Write Protected", label_len);
    print_field_string(adf->is_read_only ? "Yes" : "No", FIELD_LEN, C_DEF, SD_NL);

    hash = get_buffer_crc32(mem_buffer_borrow(adf->data, adf->filesize), 0);
    print_field_label_len("CRC32", label_len);
    print_field_string(hash, strlen(hash), C_DEF, SD_NL);

    hash = get_buffer_md5(mem_buffer_borrow(adf->data, adf->filesize));
    print_field_label_len("MD5", label_len);
    print_field_string(hash, strlen(hash), C_DEF, SD_NL);

    hash = get_buffer_sha1(mem_buffer_borrow(adf->data, adf->filesize));
    print_field_label_len("SHA1", label_len);
    print_field_string(hash, strlen(hash), C_DEF, SD_NL);

    // Bootblock
    print_header("BootBlock Identification", C_HEADER, NULL, HDR_STYLE_DOUBLE);

    // C3FFFFFFFFFE00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000;3A255387;00000000;STD;ALT;Commodore Install WB v2.04 OFS
    // uint32_t crc32_adfw = calculate_crc32_with_mask(adf->data, 1024, "C3FFFFFFFFFE00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"); // warm up the function
    // printf("Bootblock (first 1024 bytes) CRC32: %s%08x%s\n", C_UN, crc32_adfw, C_RST);

    BootBlockRecognitionResult bb_result = (BootBlockRecognitionResult)identify_bootblock_from_adf(adf);
    if (bb_result.bootblock != NULL) {
        const bootblock_t* bb = bb_result.bootblock;

        // print_bootblock(bb);

        print_field_label_len("Recognized by", label_len);
        if (bb_result.recognized_by == RECOGNIZED_BY_UNRECOGNIZED) {
            print_field_string("Unrecognized", FIELD_LEN, C_UN, SD_NL);
        } else if (bb_result.recognized_by == RECOGNIZED_BY_RECOG) {
            print_field_string("Recognition tuplets", FIELD_LEN, C_DEF, SD_NL);
        } else if (bb_result.recognized_by == RECOGNIZED_BY_CRC32) {
            print_field_string("CRC32", FIELD_LEN, C_DEF, SD_NL);
        }
        if (strlen(bb->class) > 0) {
            print_field_label_len("Class", label_len);
            /*
                s:Standard
                u:Utility
                v:Virus
                g:Boot Game
                bl:Boot loader
                l:Logo
                i:Bootintro
                p:Copy protection
                xc:X-Copy Bootblock
                sc:Scroller
                bm:Boot Menu
                rs:RAM Switch
                vfm:Virus Free Message
                ds:Demoscene
                ga:Game
            */
            // print names instead of classes
            if (strcmp(bb->class, "s") == 0) {
                print_field_string("Standard", FIELD_LEN, C_DEF, SD_NL);
            } else if (strcmp(bb->class, "u") == 0) {
                print_field_string("Utility", FIELD_LEN, C_DEF, SD_NL);
            } else if (strcmp(bb->class, "v") == 0) {
                print_field_string("Virus", FIELD_LEN, C_BAD, SD_NL);
            } else if (strcmp(bb->class, "g") == 0) {
                print_field_string("Boot Game", FIELD_LEN, C_DEF, SD_NL);
            } else if (strcmp(bb->class, "bl") == 0) {
                print_field_string("Boot Loader", FIELD_LEN, C_DEF, SD_NL);
            } else if (strcmp(bb->class, "l") == 0) {
                print_field_string("Logo", FIELD_LEN, C_DEF, SD_NL);
            } else if (strcmp(bb->class, "i") == 0) {
                print_field_string("Boot Intro", FIELD_LEN, C_DEF, SD_NL);
            } else if (strcmp(bb->class, "p") == 0) {
                print_field_string("Copy Protection", FIELD_LEN, C_DEF, SD_NL);
            } else if (strcmp(bb->class, "xc") == 0) {
                print_field_string("X-Copy Bootblock", FIELD_LEN, C_DEF, SD_NL);
            } else if (strcmp(bb->class, "sc") == 0) {
                print_field_string("Scroller", FIELD_LEN, C_DEF, SD_NL);
            } else if (strcmp(bb->class, "bm") == 0) {
                print_field_string("Boot Menu", FIELD_LEN, C_DEF, SD_NL);
            } else if (strcmp(bb->class, "rs") == 0) {
                print_field_string("RAM Switch", FIELD_LEN, C_DEF, SD_NL);
            } else if (strcmp(bb->class, "vfm") == 0) {
                print_field_string("Virus Free Message", FIELD_LEN, C_DEF, SD_NL);
            } else if (strcmp(bb->class, "ds") == 0) {
                print_field_string("Demoscene", FIELD_LEN, C_DEF, SD_NL);
            } else if (strcmp(bb->class, "ga") == 0) {
                print_field_string("Game", FIELD_LEN, C_DEF, SD_NL);
            }
        }
        print_field_label_len("Name", label_len);
        print_field_string(bb->name, FIELD_LEN, C_DEF, SD_NL);

        print_field_label_len("Bootable", label_len);
        print_field_string(bb->bootable ? "Yes" : "No", FIELD_LEN, C_DEF, SD_NL);

        print_field_label_len("Min. kickstart", label_len);
        print_field_string(bb->kickstart, FIELD_LEN, C_DEF, SD_NL);

        if (strlen(bb->notes) > 0) {
            print_field_label_len("Notes", label_len);
            print_field_string(bb->notes, FIELD_LEN, C_DEF, SD_NL);
        }
        if (bb->has_crc) {  // Check if CRC is defined
            print_field_label_len("CRC32", label_len);
            print_field_string(get_crc32_as_string(bb->crc, 0), FIELD_LEN, C_DEF, SD_NL);
        }
    } else {
        print_field_string("Unrecognized", FIELD_LEN, C_UN, SD_NL);
    }

    // Bootblock dump
    if (show_verbose_messages) {
        print_header("BootBlock dump", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
        print_bootblock_block_details(adf, 0, 1);
    }

    if (!adf->is_nodos && adf->rootblock_sector != -1) {
        print_header("AmigaDOS Info", C_HEADER, NULL, HDR_STYLE_DOUBLE);

        print_field_label_len("Disk Type", label_len);
        print_field_string(get_disk_type_string(adf), FIELD_LEN, C_DEF, SD_NL);

        // print_field_label_len("Bootblock CRC32", label_len);
        // print_field_string(get_buffer_crc32(mem_buffer_borrow(adf->data, SECTOR_SIZE * 2), 0), FIELD_LEN, C_DEF, SD_NL);

        // print_field_label_len("Bootblock Chksum", label_len);
        // bool bootblock_checksum_correct = adf_is_bootblock_checksum_correct(adf->data);
        // print_field_string(bootblock_checksum_correct ? VALUE_VALID : VALUE_INVALID, FIELD_LEN, bootblock_checksum_correct ? C_GOOD : C_BAD, SD_NL);

        DiskLabels disk_labels = adf_get_disk_labels(adf, 1);
        // Print the disk label

        // Rootblock
        print_field_label_len("Disk Label", label_len);
        print_field_string(get_pl_string(disk_labels.label), MAX_NAME_LENGTH, C_FIL, SD_NL);

        if (strlen(disk_labels.old_label) > 0) {
            print_field_label_len("Previous Disk Label", label_len);
            print_field_string(get_pl_string(disk_labels.old_label), MAX_NAME_LENGTH, C_FIL, SD_NL);
        }

        print_field_label_len("Bitmap Flag", label_len);
        print_field_string_with_icon(filesystem_integrity.rootblock.bitmap_flag_valid ? VALUE_VALID : VALUE_INVALID,
                                     FIELD_LEN,
                                     filesystem_integrity.rootblock.bitmap_flag_valid ? C_GOOD : C_BAD,
                                     SD_NL,
                                     filesystem_integrity.rootblock.bitmap_flag_valid ? ICON_OK : ICON_ERR);

        print_field_label_len("Rootblock Type", label_len);
        print_field_string_with_icon(filesystem_integrity.rootblock.type_valid ? VALUE_VALID : VALUE_INVALID,
                                     FIELD_LEN,
                                     filesystem_integrity.rootblock.type_valid ? C_GOOD : C_BAD,
                                     SD_NL,
                                     filesystem_integrity.rootblock.type_valid ? ICON_OK : ICON_ERR);

        print_field_label_len("Rootblock Checksum", label_len);
        print_field_string_with_icon(filesystem_integrity.rootblock.checksum_valid ? VALUE_VALID : VALUE_INVALID,
                                     FIELD_LEN,
                                     filesystem_integrity.rootblock.checksum_valid ? C_GOOD : C_BAD,
                                     SD_NL,
                                     filesystem_integrity.rootblock.checksum_valid ? ICON_OK : ICON_ERR);

        print_field_label_len("BAM Pointer", label_len);
        print_field_string_with_icon(filesystem_integrity.rootblock.bitmap_pointer_valid ? VALUE_VALID : VALUE_INVALID,
                                     FIELD_LEN,
                                     filesystem_integrity.rootblock.bitmap_pointer_valid ? C_GOOD : C_BAD,
                                     SD_NL,
                                     filesystem_integrity.rootblock.bitmap_pointer_valid ? ICON_OK : ICON_ERR);

        datetime_to_string(filesystem_integrity.rootblock.created_days,
                           filesystem_integrity.rootblock.created_mins,
                           filesystem_integrity.rootblock.created_ticks, date);
        print_field_label_len("Created", label_len);
        print_field_string(date, FIELD_LEN, C_DEF, SD_NL);

        datetime_to_string(filesystem_integrity.rootblock.modified_days,
                           filesystem_integrity.rootblock.modified_mins,
                           filesystem_integrity.rootblock.modified_ticks, date);
        print_field_label_len("Modified", label_len);
        print_field_string(date, FIELD_LEN, C_DEF, SD_NL);

        datetime_to_string(filesystem_integrity.rootblock.root_modified_days,
                           filesystem_integrity.rootblock.root_modified_mins,
                           filesystem_integrity.rootblock.root_modified_ticks, date);
        print_field_label_len("Root Modified", label_len);
        print_field_string(date, FIELD_LEN, C_DEF, SD_NL);

        // Block Allocation Map
        if (filesystem_integrity.bam.present) {
            print_header("Block Allocation Map (BAM)", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
            if (show_verbose_messages) {
                print_bam_block_details(adf, filesystem_integrity.bam.sector, 0);
            }

            print_field_label_len("BAM Sector", label_len);
            print_field_number(filesystem_integrity.bam.sector, FIELD_LEN, C_SEC, SD_NL);

            print_field_label_len("BAM Checksum", label_len);
            print_field_string_with_icon(filesystem_integrity.bam.checksum_valid ? VALUE_VALID : VALUE_INVALID,
                                         FIELD_LEN,
                                         filesystem_integrity.bam.checksum_valid ? C_GOOD : C_BAD,
                                         SD_NL,
                                         filesystem_integrity.bam.checksum_valid ? ICON_OK : ICON_ERR);

            print_field_label_len("Rootblock Allocation", label_len);
            print_field_string_with_icon(filesystem_integrity.bam.rootblock_allocated ? VALUE_VALID : VALUE_INVALID,
                                         FIELD_LEN,
                                         filesystem_integrity.bam.rootblock_allocated ? C_GOOD : C_BAD,
                                         SD_NL,
                                         filesystem_integrity.bam.rootblock_allocated ? ICON_OK : ICON_ERR);

            print_field_label_len("BAM Allocation", label_len);
            print_field_string_with_icon(filesystem_integrity.bam.bam_allocated ? VALUE_VALID : VALUE_INVALID,
                                         FIELD_LEN,
                                         filesystem_integrity.bam.bam_allocated ? C_GOOD : C_BAD,
                                         SD_NL,
                                         filesystem_integrity.bam.bam_allocated ? ICON_OK : ICON_ERR);

            vector_t bootblock_sectors;
            vector_init(&bootblock_sectors);
            adf_get_bootblock_sectors(adf, &bootblock_sectors);
            if (bootblock_sectors.size > 0) {
                print_field_label_len("Bootblock data sectors", label_len);
                print_ranges(bootblock_sectors.data, bootblock_sectors.size);
                printf("\n");
            }

            // including Rootblock and BAM sectors
            print_field_label_len("Used Sectors", label_len);
            print_field_number(filesystem_integrity.bam.used_sectors, FIELD_LEN, C_DEF, SD_NL);

            print_field_label_len("Non-empty sectors", label_len);

            vector_t* sectors = calloc(1, sizeof(vector_t));
            vector_init(sectors);
            BlockIntegrityParams* list_blocks_params = calloc(1, sizeof(BlockIntegrityParams));
            list_blocks_params->skip_zero = true;
            list_blocks_params->block_type = -1;
            list_blocks_params->internal_only = true;

            ReturnListBlocks list_blocks = adf_list_blocks(adf, list_blocks_params, sectors);

            print_field_number(list_blocks.displayed_count - 2, FIELD_LEN, C_DEF, SD_NL);
            adf_free_list_blocks(&list_blocks);
            free(list_blocks_params);
            vector_cleanup(sectors);
            free(sectors);

            print_field_label_len("Free Sectors", label_len);
            print_field_number(filesystem_integrity.bam.free_sectors, FIELD_LEN, C_DEF, SD_NL);

            print_field_label_len("Used %", label_len);
            print_field_float((adf->num_sectors - 2 - filesystem_integrity.bam.free_sectors) * 100.0 / (adf->num_sectors - 2), FIELD_LEN, C_DEF, SD_NL);

            print_field_label_len("Free %", label_len);
            print_field_float(filesystem_integrity.bam.free_sectors * 100.0 / (adf->num_sectors - 2), FIELD_LEN, C_DEF, SD_NL);
            vector_cleanup(&bootblock_sectors);
        } else {
            print_header("Disk Info", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
            print_field_label_len("Disk Type", label_len);
            print_field_string(get_disk_type_string(adf), FIELD_LEN, C_DEF, SD_NL);
        }

        // s/startup-sequence
        print_header("s/startup-sequence", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
        uint8_t* buffer = NULL;
        uint32_t buffer_length = 0;

        if (get_file_to_buffer(adf, "s/startup-sequence", &buffer, &buffer_length) == FN_OK) {
            print_buffer_data(mem_buffer_borrow(buffer, buffer_length), 0, 0, 1);
            free(buffer);
            buffer = NULL;
        } else {
            printf("startup-sequence not found or damaged.\n");
        }

        // print_header_colored("system-configuration", C_ENTRY1);
        // print_field_string("???", FIELD_LEN, C_DEF, SD_NL);

        print_header("Directory", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
        DirFlags dir_flags = {0};
        dir_flags.show_date = 1;
        dir_flags.show_flags = 1;
        dir_flags.show_comment = 1;
        dir_flags.show_integrity = 1;

        PrintDirOptions dir_options = {0};
        dir_options.hide_empty_sections = !show_verbose_messages;

        adf_print_dir_light(adf, NULL, &dir_flags, &dir_options);

        dir_flags.show_deleted = 1;
        dir_options.show_only_deleted = 1;
        dir_options.show_deleted_parents = 1;
        adf_print_dir(adf, NULL, &dir_flags, &dir_options);

        dir_flags.show_deleted = 0;
        dir_options.show_only_deleted = 0;
        dir_flags.show_orphans = 1;
        dir_options.show_only_orphans = 1;
        adf_print_dir(adf, NULL, &dir_flags, &dir_options);
    }

    AdfSummary problem_summary = {0};
    if (!show_verbose_messages) {
        adf_collect_summary(adf, &problem_summary);
    }

    if (show_verbose_messages || problem_summary.duplicated_tracks > 0 ||
        problem_summary.bad_sectors > 0 || problem_summary.issues > 0) {
        print_header("Problems", C_HEADER, ICON_INFO, HDR_STYLE_DOUBLE);

        if (show_verbose_messages || problem_summary.duplicated_tracks > 0) {
            // ====> Repeated tracks
            print_header("Duplicated tracks", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
            size_t repeated_tracks = adf_find_duplicated_tracks(adf, true);
            if (repeated_tracks == 0) {
                printf("%sNo repeated tracks found.\n", ICON_OK);
            }
        }

        if (show_verbose_messages || problem_summary.bad_sectors > 0) {
            // ====> Blocks list
            print_header("Bad blocks", C_SUBHEADER, NULL, HDR_STYLE_SINGLE);

            vector_t* sectors = malloc(sizeof(vector_t));
            vector_init(sectors);
            BlockIntegrityParams bip = {
              .only_bad = true,
              .skip_ok = false,
              .skip_empty = false,
              .skip_checksumless = false,
              .skip_used = false,
              .skip_free = false,
              .only_unrecognized = false,
              .skip_unrecognized = false,
              .skip_zero = false,
              .block_type = -1,
              .show_tracks = false};

            // adf_list_bad_sectors_dt
            ReturnListBlocks ret = adf_list_blocks(adf, &bip, sectors);

            adf_print_list_blocks(&ret, &bip);
            if (ret.bad_sectors == 0) {
                printf("%sNo damaged sectors found.\n", ICON_OK);
            }
            adf_free_list_blocks(&ret);
            vector_cleanup(sectors);
            free(sectors);
        }

        if (show_verbose_messages || problem_summary.issues > 0) {
            // ====> Files integrity is shown as the "integrity" column of the Directory table
            print_detected_issues(adf);
        }
    }

cleanup:
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF(report, REPORT, 2, true);
