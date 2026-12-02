#include <stdio.h>

#include "../utils/adf_issues.h"
#include "../utils/adf_repair.h"
#include "../utils/globals.h"
#include "../utils/color.h"
#include "../utils/print.h"
#include "command.h"
#include "commands.h"

#define CMD_REPAIR "repair"
#define CMD_REPAIR_PARAMS "<adf> [--verbose]"
#define CMD_REPAIR_PARAMS_VALUES \
    "  " PARAM_ADF \
    "  --verbose = include issue codes and additional diagnostics\n"
#define CMD_REPAIR_DESC "Repair damaged ADF filesystem metadata while preserving recoverable sectors"
#define CMD_REPAIR_EXAMPLE \
    "  " CMD_REPAIR " disk.adf - repair disk metadata and filesystem allocation"

static void print_issues(const ADF_File* adf, const AdfIssueList* issues, const char* label, int include_code) {
    string_vector_t descriptions = {0};
    int previous_verbose = show_verbose_messages;
    int previous_messages = show_messages;
    show_verbose_messages = 0;
    show_messages = 0;
    int described = adf_repair_describe_issues(adf, issues, include_code, &descriptions) == FN_OK;
    show_verbose_messages = previous_verbose;
    show_messages = previous_messages;
    for (size_t index = 0; index < issues->size; ++index) {
        char description[MAX_PATH_LENGTH + 256];
        if (!described) adf_issue_format(adf, &issues->items[index], include_code, description, sizeof(description));
        print_field_label_len(label, 12);
        print_field_string(described ? descriptions.data[index] : description, 0, C_BAD, SD_NL);
    }
    string_vector_cleanup(&descriptions);
}

static int execute(int params_count, char* params[]) {
    int             errorlevel = EXIT_SUCCESS;
    ADF_File*       adf = NULL;
    AdfRepairReport report = {0};
    AdfIssueList detected = {0};
    string_vector_t changes = {0};

    if (params_count > 3) return ERRORLEVEL_BAD_PARAMS;
    errorlevel = open_adf_arg(params_count, params, 3, &command_repair, 2, &adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    int previous_show_messages = show_messages;
    int previous_verbose = show_verbose_messages;
    show_messages = 0;
    show_verbose_messages = 0;
    if (previous_show_messages) {
        errorlevel = adf_detect_issues(adf, &detected);
        if (errorlevel == FN_OK) print_issues(adf, &detected, "Issue", previous_verbose);
    }
    errorlevel = adf_repair(adf, &report);
    if (errorlevel == FN_OK && adf_write(adf) != FN_OK) {
        show_messages = previous_show_messages;
        show_verbose_messages = previous_verbose;
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }
    if (previous_show_messages) {
        if (adf_repair_describe_changes(adf, &changes) == FN_OK) {
            const char* label = errorlevel != FN_OK ? "Changed" : test_run ? "Would repair" : "Repaired";
            for (size_t index = 0; index < changes.size; ++index) {
                print_field_label_len(label, 12);
                print_field_string(changes.data[index], 0, C_GOOD, SD_NL);
            }
        }
    }
    show_messages = previous_show_messages;
    show_verbose_messages = previous_verbose;
    if (errorlevel != FN_OK) {
        if (show_messages) {
            printf("Repair incomplete: validation=%s, issues=%u.\n",
                   report.validation_ok ? "passed" : "failed", report.todo_count);
            print_issues(adf, &report.issues, "Unresolved", previous_verbose);
        }
        goto cleanup;
    }

    if (report.already_valid) {
        if (show_messages) {
            print_field_label_len("Repair", 12);
            print_field_string("Filesystem is already valid; no repairs needed.", 0, C_GOOD, SD_NL);
        }
        goto cleanup;
    }

    if (show_messages) {
        printf("Repair complete: bootblock=%s, rootblock=%s, BAM=%s, entries=%u, allocated=%u\n",
               report.bootblock_repaired ? "repaired" : "preserved",
               report.rootblock_repaired ? "repaired" : "preserved",
               report.bam_repaired ? "repaired" : "preserved",
               report.recovered_entries,
               report.allocated_sectors);
        if (report.todo_count > 0) {
            printf("TODO: %u unresolved recovery condition(s).\n", report.todo_count);
            print_issues(adf, &report.issues, "Unresolved", previous_verbose);
        }
    }

cleanup:
    adf_issue_list_cleanup(&detected);
    string_vector_cleanup(&changes);
    adf_repair_report_cleanup(&report);
    if (adf) adf_free(adf);
    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(repair, REPAIR, 2, false, "fs");
