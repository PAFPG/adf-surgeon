#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/blocks.h"
#include "../utils/logs.h"
#include "../utils/print.h"
#include "../utils/color.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "../utils/utils-file.h"
#include "../utils/adf_checksums.h"
#include "command.h"
#include "commands.h"

#define CMD_FINGERPRINT "fingerprint"
#define CMD_FINGERPRINT_PARAMS "<item> <adf> [--crc32] [--md5] [--sha1]"
#define CMD_FINGERPRINT_PARAMS_VALUES    \
    "  item = disk | tracks | sectors\n" \
    "  " PARAM_ADF
#define CMD_FINGERPRINT_DESC "Calculate ADF fingerprints (checksums)"
#define CMD_FINGERPRINT_EXAMPLE                                    \
    "  " CMD_FINGERPRINT                                           \
    " disk disk.adf - show checksums for ADF (crc32, md5, sha1)\n" \
    "  " CMD_FINGERPRINT                                           \
    " tracks disk.adf - show checksums for each track\n"           \
    "  " CMD_FINGERPRINT                                           \
    " sectors disk.adf - show checksums for each sector"

static int execute(int params_count, char* params[]) {
    int errorlevel = EXIT_SUCCESS;

    ADF_File* adf = NULL;
    char*     hash = NULL;
    size_t    raw_count = 0;

    int crc32 = check_param(&params_count, params, "--crc32");
    int md5 = check_param(&params_count, params, "--md5");
    int sha1 = check_param(&params_count, params, "--sha1");
    int all = !crc32 && !md5 && !sha1;

    remove_dashed_arguments(&params_count, params);

    errorlevel = open_adf_arg(params_count, params, 4, &command_fingerprint, 3, &adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    char* subcommand = params[2];

    if (strcmp(subcommand, "disk") == 0) {
        // CRC32
        if (all || crc32) {
            hash = get_buffer_crc32(mem_buffer_borrow(adf->data, adf->filesize), 0);
            if (raw || raw2) {
                if (raw2 && raw_count > 0) printf(",");
                printf("%s", hash);
                if (raw) printf("\n");
                raw_count++;
            } else if (!quiet) {
                print_field_label_len("CRC32", 5);
                print_field_string(hash, strlen(hash), C_DEF, SD_NL);
            }
        }

        // MD5
        if (all || md5) {
            hash = get_buffer_md5(mem_buffer_borrow(adf->data, adf->filesize));
            if (raw || raw2) {
                if (raw2 && raw_count > 0) printf(",");
                printf("%s", hash);
                if (raw) printf("\n");
                raw_count++;
            } else if (!quiet) {
                print_field_label_len("MD5", 5);
                print_field_string(hash, strlen(hash), C_DEF, SD_NL);
            }
        }

        // SHA1
        if (all || sha1) {
            hash = get_buffer_sha1(mem_buffer_borrow(adf->data, adf->filesize));
            if (raw || raw2) {
                if (raw2 && raw_count > 0) printf(",");
                printf("%s", hash);
                if (raw) printf("\n");
                raw_count++;
            } else if (!quiet) {
                print_field_label_len("SHA1", 5);
                print_field_string(hash, strlen(hash), C_DEF, SD_NL);
            }
        }
    } else if (strcmp(subcommand, "tracks") == 0) {
        const size_t sectors_per_track = SECTORS_PER_TRACK * (adf->is_hd ? 2 : 1);
        const size_t track_size = sectors_per_track * SECTOR_SIZE;
        for (size_t track = 0; track < adf->num_sectors / sectors_per_track; track++) {
            printf("Track T%zu.%zu: ", track / TRACKS_PER_CYLINDER, track % TRACKS_PER_CYLINDER);

            uint8_t* buffer = adf->data + track * track_size;

            // CRC16
            hash = get_buffer_crc16(mem_buffer_borrow(buffer, track_size), 0, 0);
            print_field_label_len("CRC16", 5);
            print_field_string(hash, strlen(hash), C_DEF, SD_SEP);

            // CRC16 WRP
            hash = get_buffer_crc16(mem_buffer_borrow(buffer, track_size), 1, 0);
            print_field_label_len("CRC16_WRP", 9);
            print_field_string(hash, strlen(hash), C_DEF, SD_SEP);

            // CRC32
            hash = get_buffer_crc32(mem_buffer_borrow(buffer, track_size), 0);
            print_field_label_len("CRC32", 5);
            print_field_string(hash, strlen(hash), C_DEF, SD_SEP);

            // MD5
            hash = get_buffer_md5(mem_buffer_borrow(buffer, track_size));
            print_field_label_len("MD5", 3);
            print_field_string(hash, strlen(hash), C_DEF, SD_SEP);

            // SHA1
            hash = get_buffer_sha1(mem_buffer_borrow(buffer, track_size));
            print_field_label_len("SHA1", 4);
            print_field_string(hash, strlen(hash), C_DEF, SD_NL);

            if (track % TRACKS_PER_CYLINDER == 1) {
                printf("Track T%zu: ", track / TRACKS_PER_CYLINDER);
                // SUM16
                hash = get_buffer_sum16(mem_buffer_borrow(adf->data + (track - 1) * track_size, track_size * 2), 0);
                print_field_label_len("SUM16", 5);
                print_field_string(hash, strlen(hash), C_DEF, SD_NL);
            }
        }
    } else if (strcmp(subcommand, "sectors") == 0) {
        for (size_t sector = 0; sector < adf->num_sectors; sector++) {
            printf("Sector %zu: ", sector);

            uint8_t* buffer = adf->data + (sector * SECTOR_SIZE);

            // SUM16
            hash = get_buffer_sum16(mem_buffer_borrow(buffer, SECTOR_SIZE), 0);
            print_field_label_len("SUM16", 5);
            print_field_string(hash, strlen(hash), C_DEF, SD_SEP);

            // CRC16
            hash = get_buffer_crc16(mem_buffer_borrow(buffer, SECTOR_SIZE), 0, 0);
            print_field_label_len("CRC16", 5);
            print_field_string(hash, strlen(hash), C_DEF, SD_SEP);

            // CRC32
            hash = get_buffer_crc32(mem_buffer_borrow(buffer, SECTOR_SIZE), 0);
            print_field_label_len("CRC32", 5);
            print_field_string(hash, strlen(hash), C_DEF, SD_SEP);

            // MD5
            hash = get_buffer_md5(mem_buffer_borrow(buffer, SECTOR_SIZE));
            print_field_label_len("MD5", 3);
            print_field_string(hash, strlen(hash), C_DEF, SD_SEP);

            // SHA1
            hash = get_buffer_sha1(mem_buffer_borrow(buffer, SECTOR_SIZE));
            print_field_label_len("SHA1", 4);
            print_field_string(hash, strlen(hash), C_DEF, SD_NL);
        }
    } else {
        log_message(LOG_ERROR, "Unknown subcommand: %s", subcommand);
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

cleanup:
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF(fingerprint, FINGERPRINT, 3, true);
