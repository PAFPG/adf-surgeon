// command_dir.c
#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/print.h"
#include "../utils/color.h"
#include "../utils/globals.h"
#include "../utils/pl_enc.h"
#include "../utils/utils.h"
#include "../utils/utils-file.h"
#include "command.h"

#define CMD_DIR_COMPARE "compare-dir"
#define CMD_DIR_COMPARE_PARAMS "<adf1> <adf2> [--crc32] [--date] [--protection] [--comment] [--only-diff]"
#define CMD_DIR_COMPARE_PARAMS_VALUES               \
    "  " PARAM_ADF1                                 \
    "  " PARAM_ADF2                                 \
    "  --crc32 = compare crc32 checksum of files\n" \
    "  --date = compare dates\n"                    \
    "  --protection = compare protection bits\n"    \
    "  --comment = compare comments\n"              \
    "  --only-diff = show only differences"
#define CMD_DIR_COMPARE_DESC "Compare directories of adf1 and adf2"
#define CMD_DIR_COMPARE_EXAMPLE \
    "  " CMD_DIR_COMPARE        \
    " disk1.adf disk2.adf --date --crc32 = compare filenames and sizes + dates + crc32 of directory entires between disk1.adf and disk2.adf"

void adf_compare_dirs(const ADF_File* adf1, const ADF_File* adf2, DirFlags* dir_flags, int only_diff);

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    char*     adf_file_1 = NULL;
    char*     adf_file_2 = NULL;
    ADF_File* adf1 = NULL;
    ADF_File* adf2 = NULL;

    DirFlags dir_flags = {
      .show_comment = check_param(&params_count, params, "--comment"),
      .show_crc = check_param(&params_count, params, "--crc32"),
      .show_date = check_param(&params_count, params, "--date"),
      .show_flags = check_param(&params_count, params, "--protection"),
      .show_path = 1};

    int only_diff = check_param(&params_count, params, "--only-diff");

    remove_dashed_arguments(&params_count, params);

    errorlevel = validate_param_count_full(params_count, 4, CMD_DIR_COMPARE, CMD_DIR_COMPARE_PARAMS, CMD_DIR_COMPARE_PARAMS_VALUES, CMD_DIR_COMPARE_DESC, CMD_DIR_COMPARE_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    adf_file_1 = params[2];
    adf1 = image_read(adf_file_1);
    errorlevel = validate_adf(adf1, adf_file_1);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    adf_file_2 = params[3];
    adf2 = image_read(adf_file_2);
    errorlevel = validate_adf(adf2, adf_file_2);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    adf_compare_dirs(adf1, adf2, &dir_flags, only_diff);

cleanup:
    if (adf1) adf_free(adf1);
    if (adf2) adf_free(adf2);

    return errorlevel;
}

DEFINE_COMMAND_GROUP_OPERATION(dir_compare, DIR_COMPARE, "fs", "compare");

void entries_diff(DirectoryEntry* entry1, DirectoryEntry* entry2, DirDiff* diff) {
    if (entry1 && entry2) {
        int size_diff = entry1->byte_size != entry2->byte_size;
        int crc_diff = entry1->crc32 != entry2->crc32;
        int flags_diff = strcmp(entry1->protection, entry2->protection) != 0;
        int date_diff = strcmp(entry1->date, entry2->date) != 0;
        int comment_diff = strcmp(entry1->comment, entry2->comment) != 0;
        int link_diff = entry1->link_type != entry2->link_type ||
                        strcmp(entry1->link_target, entry2->link_target) != 0;
        diff->size_diff = size_diff;
        diff->crc_diff = crc_diff;
        diff->flags_diff = flags_diff;
        diff->date_diff = date_diff;
        diff->comment_diff = comment_diff;
        diff->entries_diff = size_diff || crc_diff || flags_diff || date_diff || comment_diff || link_diff;
    } else {
        diff->size_diff = 1;
        diff->crc_diff = 1;
        diff->flags_diff = 1;
        diff->date_diff = 1;
        diff->comment_diff = 1;
        diff->entries_diff = 1;
    }
}

void print_entry(DirectoryEntry* entry1, DirectoryEntry* entry2, DirFlags* dir_flags, DirDiff* diff, int entry_width) {
    int used_width = 6;  // size is always displayed
    if (entry1 != NULL) {
        if (!entry1->is_dir) {
            printf("%s%6d%s", diff->size_diff ? C_DIFF : C_UN, entry1->byte_size, C_RST);
        } else {
            printf("%s%6s%s", C_UN, " " MARK_DIR, C_RST);
        }
        if (dir_flags->show_crc) {
            if (!entry1->is_dir) {
                printf(" %s%08x%s", diff->crc_diff ? C_DIFF : C_UN, entry1->crc32, C_RST);
            } else {
                printf(" %s%.*s%s", C_UN, 8, MARK_NOT_EXIST, C_RST);
            }
            used_width += 9;
        }
        if (dir_flags->show_flags) {
            printf(" %s%-8s%s", diff->flags_diff ? C_DIFF : C_UN, entry1->protection, C_RST);
            used_width += 9;
        }
        if (dir_flags->show_date) {
            printf(" %s%-22s%s", diff->date_diff ? C_DIFF : C_UN, entry1->date, C_RST);
            used_width += 23;
        }
        if (dir_flags->show_comment) {
            if (strlen(entry1->comment) > 0) {
                printf(" %s%s%s", diff->comment_diff ? C_DIFF : C_UN, entry1->comment, C_RST);
                used_width += strlen(entry1->comment) + 1;
            }
        }
        if (used_width < entry_width) {
            size_t i = entry_width - used_width;
            while (i--) printf(" ");
        }
    } else {
        printf("%s%.*s%s", C_DIFF, entry_width, MARK_NOT_EXIST, C_RST);
    }
}

void adf_compare_dirs(const ADF_File* adf1, const ADF_File* adf2, DirFlags* dir_flags, int only_diff) {
    char disk_type1[256];
    char label1[256];

    DirDiff diff;

    DirectoryEntries entries1;
    DirectoryEntries_init(&entries1);

    DirectoryEntries entries2;
    DirectoryEntries_init(&entries2);

    int entries_count1 = adf_get_dir(adf1, NULL, &entries1, NULL, NULL, dir_flags);
    int entries_count2 = adf_get_dir(adf2, NULL, &entries2, NULL, NULL, dir_flags);

    if (show_verbose_messages) {
        printf("Results for dir 1: entries %zu\n", entries1.size);
        printf("Results for dir 2: entries %zu\n", entries2.size);
    }

    qsort(entries1.array, entries1.size, sizeof(DirectoryEntry), compare_filenames);
    qsort(entries2.array, entries2.size, sizeof(DirectoryEntry), compare_filenames);

    DiskLabels disk_labels_1 = adf_get_disk_labels(adf1, 1);
    DiskLabels disk_labels_2 = adf_get_disk_labels(adf2, 1);

    // Disk Header
    snprintf(label1, sizeof(label1), "%s", get_pl_string(disk_labels_1.label));
    print_field_diff_string("Disk Label", label1, get_pl_string(disk_labels_2.label), only_diff);
    snprintf(disk_type1, sizeof(disk_type1), "%s", get_disk_type_string(adf1));
    print_field_diff_string("Disk Type", disk_type1, get_disk_type_string(adf2), only_diff);
    print_field_diff_number("BAM at", adf1->bitmap_sector, adf2->bitmap_sector, only_diff);

    puts("");

    uint32_t adf1_filename_len = strlen(get_last_path_component(adf1->filename));
    uint32_t adf2_filename_len = strlen(get_last_path_component(adf2->filename));
    uint32_t max_adf_filename_len = __max(adf1_filename_len, adf2_filename_len);

    uint32_t max_path_length = __max(get_max_path_length(&entries1, 4), get_max_path_length(&entries2, 4));
    uint32_t max_comment_length = __max(get_max_comment_length(&entries1, 0), get_max_comment_length(&entries2, 0));

    int section_width = 6 + (dir_flags->show_date ? 22 + 1 : 0) + (dir_flags->show_flags ? 8 + 1 : 0) + (dir_flags->show_crc ? 8 + 1 : 0) + (dir_flags->show_comment ? (max_comment_length > 0 ? max_comment_length + 1 : 0) : 0);

    section_width = __max(section_width, max_adf_filename_len);

    // Directory Header
    printf("%s%-*s%s%-*s%s%-*s%s\n",
           C_DEF, max_path_length, "path", DIR_SEPARATOR,
           section_width, get_last_path_component(adf1->filename), DIR_SEPARATOR,
           section_width, get_last_path_component(adf2->filename), C_RST);
    printf("%s%.*s%s%.*s%s%.*s%s\n",
           C_DEF, max_path_length, MARK_TABLE_LINE, ROW_SEPARATOR,
           section_width, MARK_TABLE_LINE, ROW_SEPARATOR,
           section_width, MARK_TABLE_LINE, C_RST);

    for (int i = 0; i < entries_count1; i++) {
        DirectoryEntry* entry1 = &entries1.array[i];
        DirectoryEntry* entry2 = DirectoryEntries_find_by_path(&entries2, entry1->path);

        entry1->processed++;
        if (entry2 != NULL) {
            entry2->processed++;
        }

        entries_diff(entry1, entry2, &diff);

        if (!diff.entries_diff && only_diff) {
            continue;
        }

        printf("%s%-*s%s", diff.entries_diff ? C_DIFF : C_UN, max_path_length, get_pl_string(entry1->path), C_RST);
        printf("%s", DIR_SEPARATOR);
        print_entry(entry1, entry2, dir_flags, &diff, section_width);
        printf("%s", DIR_SEPARATOR);
        print_entry(entry2, entry1, dir_flags, &diff, section_width);
        puts("");
    }

    for (int i = 0; i < entries_count2; i++) {
        DirectoryEntry* entry1 = NULL;
        DirectoryEntry* entry2 = &entries2.array[i];

        if (entry2 != NULL) {
            if (!entry2->processed) {
                entry2->processed++;
            } else {
                continue;
            }
        }

        entries_diff(entry1, entry2, &diff);

        printf("%s%-*s%s", C_DIFF, max_path_length, get_pl_string(entry2->path), C_RST);
        printf("%s", DIR_SEPARATOR);
        print_entry(entry1, entry2, dir_flags, &diff, section_width);
        printf("%s", DIR_SEPARATOR);
        print_entry(entry2, entry1, dir_flags, &diff, section_width);
        puts("");
    }

    DirectoryEntries_free(&entries1);
    DirectoryEntries_free(&entries2);
}