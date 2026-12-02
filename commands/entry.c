#include <string.h>

#include "../utils/adf_file_matching.h"
#include "../utils/adf_integrity.h"
#include "../utils/adf_operations.h"
#include "../utils/adf_print_sector_details.h"
#include "../utils/color.h"
#include "../utils/globals.h"
#include "../utils/file_database.h"
#include "../utils/logs.h"
#include "../utils/print.h"
#include "../utils/utils.h"
#include "command.h"
#include "commands.h"

#define CMD_ENTRY "entry"
#define CMD_ENTRY_PARAMS "<adf_pattern> <amiga_path_pattern>"
#define CMD_ENTRY_DESC "Show complete details and integrity of an Amiga file or directory entry"
#define CMD_ENTRY_PARAMS_VALUES \
    "  " PARAM_ADF_PATTERN      \
    "  " PARAM_AMIGA_FILEDIR_PATTERN
#define CMD_ENTRY_EXAMPLE                                 \
    "  " CMD_ENTRY                                        \
    " disk.adf s/startup-sequence = show entry details\n" \
    "  " CMD_ENTRY " disks/*.adf fonts/* = show matching entries in every image"

static void print_integrity_status(const char* label, bool is_valid) {
    print_field_label(label);
    print_field_string(is_valid ? "OK" : "INVALID", FIELD_LEN, is_valid ? C_GOOD : C_BAD, SD_NL);
}

static void print_integrity(const AdfEntryIntegrity* integrity, int is_dir) {
    print_header("Integrity", C_HEADER, NULL, HDR_STYLE_DOUBLE);
    print_integrity_status("Header", integrity->file_or_dir_header);
    print_integrity_status("Date", integrity->date);
    if (!is_dir) {
        print_integrity_status("File Extension", integrity->file_extension);
        print_integrity_status("Data Blocks", integrity->blocks);
    }
    print_integrity_status("BAM", integrity->bam);
    if (integrity->problems.size == 0) {
        print_field_label("Problems");
        print_field_string("none", FIELD_LEN, C_GOOD, SD_NL);
        return;
    }

    for (size_t index = 0; index < integrity->problems.size; ++index) {
        const AdfIntegrityProblem* problem = struct_vector_get(&integrity->problems, index);
        char                       description[144];

        snprintf(description, sizeof(description), "%s %u, %s: %s",
                 problem->block_type, problem->sector, problem->field_name, problem->problem);
        print_field_label("Problem");
        print_field_string(description, FIELD_LEN, C_BAD, SD_NL);
    }
}

static void print_entry_metadata(const DirectoryEntry*    entry,
                                 const AdfEntryIntegrity* integrity);

static int show_matching_entry(const ADF_File* adf, const DirectoryEntry* entry,
                               size_t match_index, size_t match_count, void* context) {
    vector_t          sectors;
    AdfEntryIntegrity integrity;

    (void)match_index;
    (void)context;
    if (match_count > 1 && show_messages) {
        print_header(entry->path, C_HEADER, NULL, HDR_STYLE_WAVY);
    }
    vector_init(&sectors);
    vector_push(&sectors, entry->sector);
    adf_show_sector_details(adf, &sectors, -1);

    adf_validate_directory_entry_integrity(adf, entry, &integrity);
    print_entry_metadata(entry, &integrity);
    print_integrity(&integrity, entry->is_dir);
    adf_entry_integrity_cleanup(&integrity);
    vector_cleanup(&sectors);
    return FN_OK;
}

static void print_entry_metadata(const DirectoryEntry* entry, const AdfEntryIntegrity* integrity) {
    char label[32];

    print_header("Entry Metadata", C_HEADER, NULL, HDR_STYLE_DOUBLE);
    print_field_label("Deleted");
    print_field_string(entry->is_deleted ? "YES" : "NO", FIELD_LEN,
                       entry->is_deleted ? C_BAD : C_GOOD, SD_NL);
    if (entry->is_deleted) {
        print_field_label("Undelete");
        print_field_string(adf_entry_can_be_undeleted(entry, integrity) || adf_entry_can_be_relocated(entry, integrity) ? "POSSIBLE" : "NOT POSSIBLE",
                           FIELD_LEN,
                           adf_entry_can_be_undeleted(entry, integrity) || adf_entry_can_be_relocated(entry, integrity) ? C_GOOD : C_BAD,
                           SD_NL);
    }

    if (!entry->is_dir) {
        const FileIdentification* identification = file_database_lookup(entry->crc32);
        snprintf(label, sizeof(label), "Data Blocks (%u)", (unsigned int)entry->data_blocks.size);
        print_field_label(label);
        print_sector_numbers(entry->data_blocks.data, entry->data_blocks.size);
        snprintf(label, sizeof(label), "Extension Blocks (%u)", (unsigned int)entry->extension_blocks.size);
        print_field_label(label);
        print_sector_numbers(entry->extension_blocks.data, entry->extension_blocks.size);
        print_field_label("CRC32");
        print_field_long(entry->crc32, FIELD_LEN, C_DEF, SD_NL, 0);
        print_field_label("Entropy");
        print_field_float((float)entry->entropy, FIELD_LEN, C_DEF, SD_NL);
        print_field_label("Version");
        print_field_string(entry->version[0] ? entry->version : "n/a", FIELD_LEN, C_DEF, SD_NL);
        if (identification) {
            print_field_label("ID Name");
            print_field_string(identification->name, FIELD_LEN, C_DEF, SD_NL);
            print_field_label("ID Path");
            print_field_string(identification->path, FIELD_LEN, C_DEF, SD_NL);
            print_field_label("ID Source");
            print_field_string(identification->source, FIELD_LEN, C_DEF, SD_NL);
            print_field_label("ID Description");
            print_field_string(identification->description, FIELD_LEN, C_DEF, SD_NL);
        }
    }
}

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    ADF_File* adf = NULL;
    char*     amiga_path_pattern = NULL;
    DirFlags  dir_flags = {0};
    size_t    matched_entries = 0;

    errorlevel = open_adf_arg(params_count, params, 4, &command_entry, 2, &adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    amiga_path_pattern = params[3];
    errorlevel = validate_string(amiga_path_pattern, "amiga_path_pattern");
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    replace_backslash_with_slash(amiga_path_pattern);

    dir_flags.show_crc = true;
    dir_flags.show_entropy = true;
    dir_flags.show_version = true;
    dir_flags.show_sectors = true;
    dir_flags.show_deleted = true;
    errorlevel = adf_for_each_matching_entry(adf, amiga_path_pattern, &dir_flags,
                                             show_matching_entry, NULL, &matched_entries);
    if (errorlevel != FN_OK) {
        log_message(LOG_ERROR, "Unable to process a matching entry.\n");
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
    } else if (matched_entries == 0) {
        log_message(LOG_ERROR, "File/dir not found.\n");
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
    }

cleanup:
    if (adf) adf_free(adf);
    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(entry, ENTRY, 2, true, "fs", "info");
