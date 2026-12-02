#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_COMPARE "compare"
#define CMD_COMPARE_PARAMS "<mode> <source_adf> [dest_adf] [sectors1] [sectors2] [--brief] [--only-diff] [--type=X]"
#define CMD_COMPARE_PARAMS_VALUES                                                                                          \
    "  mode = adf | adf-to-adf = adf - compare sectors within single ADF, adf-to-adf - compare sectors between two ADFs\n" \
    "  " PARAM_SOURCE_ADF                                                                                                  \
    "  " PARAM_DEST_ADF                                                                                                    \
    "  " PARAM_SECTORS1                                                                                                    \
    "  " PARAM_SECTORS2                                                                                                    \
    "  --brief          = show list of sectors which differ (without any details)\n"                                       \
    "  --only-diff      = show only fields with differences\n"                                                             \
    "  " PARAM_OVERRIDE_BLOCK_TYPE
#define CMD_COMPARE_DESC "Compare source ADF with dest ADF on sector/block level (or just given sectors)"
#define CMD_COMPARE_EXIT "Number of sectors with differences, 0 if no differences, 9000 if wrong params given, 9001 if file I/O error"
#define CMD_COMPARE_EXAMPLE                                                                                                         \
    "  " CMD_COMPARE                                                                                                                \
    " adf file1.adf 5 10 = compare sectors 5 and 10 in file1.adf\n"                                                                 \
    "  " CMD_COMPARE                                                                                                                \
    " adf file1.adf 5 10 --only-diff = compare sectors 5 and 10 in file1.adf, show detailed diff with just differences displayed\n" \
    "  " CMD_COMPARE                                                                                                                \
    " adf-to-adf file1.adf file2.adf = compare all sectors of file1.adf with same sectors in file2.adf\n"                           \
    "  " CMD_COMPARE                                                                                                                \
    " adf-to-adf file1.adf file2.adf 5 = compare sector 5 between file1.adf and file2.adf\n"                                        \
    "  " CMD_COMPARE                                                                                                                \
    " adf-to-adf file1.adf file2.adf 5 10 --color=force = compare sector 5 of file1.adf with sector 10 of file2.adf, show detailed view in color"

static int execute(int params_count, char* params[]) {
    int       errorlevel = 0;
    char*     source_file = NULL;
    char*     dest_file = NULL;
    char*     force_type = NULL;
    ADF_File* source_adf = NULL;
    ADF_File* dest_adf = NULL;
    int       block_type = -1;

    vector_t* sectors = malloc(sizeof(vector_t));
    vector_init(sectors);
    vector_t* sectors_2 = malloc(sizeof(vector_t));
    vector_init(sectors_2);
    uint32_t min_num_sectors = 0;

    int brief = check_param(&params_count, params, "--brief");
    int only_diff = check_param(&params_count, params, "--only-diff");
    if (parse_string_argument(params, &params_count, "--type", &force_type)) {
        block_type = get_block_type_by_slug(force_type);
    }

    int show_details = !brief && show_messages;

    errorlevel = validate_param_count_full(params_count, 4, CMD_COMPARE, CMD_COMPARE_PARAMS, CMD_COMPARE_PARAMS_VALUES, CMD_COMPARE_DESC, CMD_COMPARE_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    char* subcommand = params[2];

    if (strcmp(subcommand, "adf") == 0) {
        if (params_count < 6) {
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        source_file = params[3];

        errorlevel = parse_and_validate_sectors(params[4], sectors, NULL);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;

        errorlevel = parse_and_validate_sectors(params[5], sectors_2, NULL);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;

        min_num_sectors = __min(sectors->size, sectors_2->size);
    } else if (strcmp(subcommand, "adf-to-adf") == 0) {
        if (params_count < 5) {
            log_message(LOG_ERROR, "Missing destination ADF file.\n");
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        source_file = params[3];
        dest_file = params[4];

        if (params_count >= 6) {
            errorlevel = parse_and_validate_sectors(params[5], sectors, NULL);
            min_num_sectors = sectors->size;
            if (errorlevel != ERRORLEVEL_OK) goto cleanup;
        }

        if (params_count >= 7) {
            errorlevel = parse_and_validate_sectors(params[6], sectors_2, NULL);
            if (errorlevel != ERRORLEVEL_OK) goto cleanup;

            min_num_sectors = __min(sectors->size, sectors_2->size);
        }

    } else {
        log_message(LOG_ERROR, "Unknown comparison mode '%s': expected adf or adf-to-adf.\n", subcommand);
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    source_adf = image_read(source_file);
    errorlevel = validate_adf(source_adf, source_file);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (dest_file) {
        dest_adf = image_read(dest_file);
        errorlevel = validate_adf(dest_adf, dest_file);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    } else if (strcmp(subcommand, "adf") != 0) {
        fprintf(stderr, "Failed to read dest ADF file\n");
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }

    if (strcmp(subcommand, "adf") == 0) {
        errorlevel = validate_sectors_adf(source_adf, sectors);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
        errorlevel = validate_sectors_adf(source_adf, sectors_2);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    } else {
        if (sectors->size > 0) {
            errorlevel = validate_sectors_adf(source_adf, sectors);
            if (errorlevel != ERRORLEVEL_OK) goto cleanup;
        }
        if (sectors->size > 0) {
            errorlevel = validate_sectors_adf(dest_adf, sectors_2->size ? sectors_2 : sectors);
            if (errorlevel != ERRORLEVEL_OK) goto cleanup;
        }
    }

    if (strcmp(subcommand, "adf") == 0) {
        size_t different_sectors = adf_compare_sectors(
            source_adf,
            source_adf,
            sectors,
            sectors_2,
            min_num_sectors,
            show_details,
            only_diff,
            block_type);
        if (show_messages) {
            if (different_sectors == 0) {
                fprintf(stderr, "\nAll given sectors are identical\n");
            } else {
                fprintf(stderr, "\nGiven sectors are not identical\n");
            }
        }
        errorlevel = exit_code_from_count(different_sectors);

    } else if (strcmp(subcommand, "adf-to-adf") == 0) {
        size_t different_sectors;

        if (sectors->size > 0 && sectors_2->size > 0) {
            different_sectors = adf_compare_sectors(
                source_adf,
                dest_adf,
                sectors,
                sectors_2,
                min_num_sectors,
                show_details,
                only_diff,
                block_type);
            if (show_messages) {
                if (different_sectors == 0) {
                    fprintf(stderr, "\nAll given sectors are identical\n");
                } else {
                    fprintf(stderr, "\nGiven sectors are not identical\n");
                }
            }
            errorlevel = exit_code_from_count(different_sectors);
        } else if (sectors->size > 0) {
            different_sectors = adf_compare_sectors(
                source_adf,
                dest_adf,
                sectors,
                sectors,
                min_num_sectors,
                show_details,
                only_diff,
                block_type);
            if (show_messages) {
                if (different_sectors == 0) {
                    fprintf(stderr, "\nAll given sectors are identical\n");
                } else {
                    fprintf(stderr, "\nGiven sectors are not identical\n");
                }
            }
            errorlevel = exit_code_from_count(different_sectors);
        } else {
            different_sectors = adf_compare(source_adf, dest_adf, show_details, only_diff);
            if (different_sectors == SIZE_MAX) {
                errorlevel = ERRORLEVEL_PARAM_ERROR;
                goto cleanup;
            }
            if (show_messages) {
                if (different_sectors == 0) {
                    fprintf(stderr, "All sectors are identical\n");
                } else {
                    fprintf(stderr, "ADFs are not identical (%zu different sectors)\n", different_sectors);
                }
            }
            errorlevel = exit_code_from_count(different_sectors);
        }
    } else {
        log_message(LOG_ERROR, "Unknown subcommand: %s\n", subcommand);
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

cleanup:
    vector_cleanup(sectors);
    free(sectors);
    vector_cleanup(sectors_2);
    free(sectors_2);
    if (source_adf) adf_free(source_adf);
    if (dest_adf) adf_free(dest_adf);
    if (force_type != NULL) {
        free(force_type);
    }

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(compare, COMPARE, 3, true, "sector");
