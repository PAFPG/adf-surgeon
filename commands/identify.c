// Database entry structure:
// - CRC16 of T0.0, T0.1, SUM16 of T0
// - CRC16 of T1.0, T1.1, SUM16 of T1
// - .....
// - CRC16 of T79.0, T79.1, SUM16 of T79
// - ";" character
// - CRC32 of full adf file
// - CRC32 of ADF (DosCopy)
// - CRC32 of ADF (unused sectors in BAM cleared)
// - CRC16 without bootblock
// - CRC16 bootblock
// - CRC16 rootblock
// - CRC16 of Disk name field
// - ";" character
// - byte indicating disk size correctness (! = 901120, u - underdump, o - overdump)
// - ";" character
// - number (0-7) indicating disk DosCopy type
// - ";" character
// - file name

// Example :
// 0BC25191D12103A6B8318A76B0786907E1BE62F72D639732254DCF437D3FD612B56216EF487056CB0C74719710E590B907F7BA4F2799AC85A7C0E3CB666FA9678D5BA5E6DE2445F2D105E253FC80E84DAFBAE4FE90A8D2C0C6F430BF416EC40635780F7B1DDA708075CA1BCD2FDB07468477F5DDBC1ED50048567E10E4C916B9B494A0DCEF4BCD303057F32DAAEB10E208191ACD5B9E9D00B390AFEB664911DEC51902C0B207AB72FDE6579BE381442F77AE69623430C5135013248F6768A2E90F483C85F2467EAB7D2D71EC927407470F6A55CC1999C3077F5309F2DA55C5BD28F01FD4B41778F92C79CAA929BBC5A56324D231248F24259CC2AC993F361230E62F9BAD5FD710FBBFDF8D05999DA3E6A76A1B856C84059A15E4CC9DE115EC80074FA4C4D575AB6889CDE34C7DD72809C9169F3F8192E482BF8A91FC8ECC2649D5E959E6DCF81A8AFF3CAEADFD81497956E4765FB07311F47F41B532D08D578BB76A724D66D7938292E4A7B33843990F97AF0F56806554AE598DA85146C72BAC87840FEFA221AD29DCCA9495FCBDEF25469CF7635B94105C6A3FF963839268483EA826979C8AE6FE38312A630DFA615EA12DB66CE711D267689809B6C5391492719F8F670314692A65C521BB4175EB225F9D5E58042770844E0A5381DCA56950EFB7EFB73B52EFB7EFB73B52;A45CDD1BD06F2026D06F20264C50102976626C6F;o;0;!DeathstarUK-UtilityDisk01

// How to store entires :
// - Filenames : Hashmap <index, file name>
// - CRC16 of tracks: Hashmap <crc16, index>
// - SUM16 of cylinders

#include <stdio.h>
#include <string.h>

#include "command.h"
#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/color.h"
#include "../utils/dir_traversal.h"
#include "../utils/adfw.h"
#include "../utils/tosec.h"
#include "../utils/adf_checksums.h"
#include "../utils/print.h"
#include "../utils/utils.h"

#define CMD_IDENTIFY "identify"
#ifdef __linux__
#define CMD_IDENTIFY_PARAMS "<raw_adf_pattern> [--tosec] [--adfw] [--crc32|--md5|--sha1]"
#define CMD_IDENTIFY_PARAMS_VALUES "  Read-only lookup using databases/TOSEC/*.dat (default) or databases/ADF-W/*.db next to the executable.\n" \
                                  "  With both databases, consult ADF-W on a TOSEC miss. --rename and --rebuild-cache are unavailable on Linux."
#define CMD_IDENTIFY_DESC "Identify raw ADF images using TOSEC or ADF-W databases"
#define CMD_IDENTIFY_EXAMPLE "  identify disk.adf --tosec --sha1"
#else
#define CMD_IDENTIFY_PARAMS "<adf_pattern> [--tosec] [--adfw] [--crc32|--md5|--sha1] [--rename] [--rebuild-cache]"
#define CMD_IDENTIFY_PARAMS_VALUES                                        \
    "  " PARAM_ADF_PATTERN                                                \
    "  --rebuild-cache - rebuild cache from scratch\n"                    \
    "  --tosec - search in TOSEC database (default; first with --adfw)\n" \
    "  --crc32 - recognize by CRC32 (only with --tosec, default)\n"       \
    "  --md5 - recognize by MD5 (only with --tosec)\n"                    \
    "  --sha1 - recognize by SHA1 (only with --tosec)\n"                  \
    "  --rename - rename file if a TOSEC or ADF-W match is found\n"       \
    "  --adfw - search in ADF-W database (after TOSEC miss when combined)"
#define CMD_IDENTIFY_DESC "Try to identify disk (.adf, .dms, .ipf) using TOSEC or ADF-W databases"
#define CMD_IDENTIFY_EXAMPLE                                                                                                                  \
    "  " CMD_IDENTIFY                                                                                                                         \
    " disk.adf --tosec = identify disk.adf using TOSEC database and CRC32 checksum\n"                                                         \
    "  " CMD_IDENTIFY                                                                                                                         \
    " \"disks/*.adf\" --tosec --md5 --rename = identify all .adf files in disks folder using TOSEC and MD5 checksum, rename if match found\n" \
    "  " CMD_IDENTIFY " \"disks/*.adf\" --tosec --adfw = identify with TOSEC first, then ADF-W if TOSEC has no match"

#endif

static int execute(int params_count, char *params[]) {
    int errorlevel = EXIT_SUCCESS;

    ADF_File       *adf = NULL;
    string_vector_t allowed_extensions = {0};

    // parse switches first (if any)
    int use_cache = 1;  // check_param(&params_count, params, "--use-cache");
    int rebuild_cache = check_param(&params_count, params, "--rebuild-cache");
    int tosec = check_param(&params_count, params, "--tosec");
    int adfw = check_param(&params_count, params, "--adfw");
    int crc32 = check_param(&params_count, params, "--crc32");
    int md5 = check_param(&params_count, params, "--md5");
    int sha1 = check_param(&params_count, params, "--sha1");
    int should_rename = check_param(&params_count, params, "--rename");

#ifdef __linux__
    use_cache = 0;
    if (should_rename || rebuild_cache || crc32 + md5 + sha1 > 1 || (adfw && !tosec && (crc32 || md5 || sha1))) {
        fprintf(stderr, "Linux identify is read-only: no rename or cache rebuild; choose at most one TOSEC checksum.\n");
        return ERRORLEVEL_BAD_PARAMS;
    }
    if (params_count > 3) return ERRORLEVEL_BAD_PARAMS;
#endif
    RecognizeBy recognize_by = RECOGNIZE_BY_CRC32;
    if (md5) {
        recognize_by = RECOGNIZE_BY_MD5;
    } else if (sha1) {
        recognize_by = RECOGNIZE_BY_SHA1;
    }

    if (!tosec && !adfw) {
        tosec = 1;  // default to tosec if neither specified
    }

    remove_dashed_arguments(&params_count, params);

    // validate params count
    errorlevel = validate_param_count_full(params_count, 3, CMD_IDENTIFY, CMD_IDENTIFY_PARAMS, CMD_IDENTIFY_PARAMS_VALUES, CMD_IDENTIFY_DESC, CMD_IDENTIFY_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    init_hex_lookup();

#ifdef __linux__
    string_vector_init_with_values(&allowed_extensions, (char *const[]){".adf"}, 1);
#else
    string_vector_init_with_values(&allowed_extensions,
                                   (char *const[]){".adf", ".eadf", ".dms", ".ipf"}, 4);
#endif
    size_t total_items = get_files_count(params[2], &allowed_extensions);
#ifdef __linux__
    if (!total_items || total_items == (size_t)-1) {
        fprintf(stderr, "No readable raw ADF input: %s\n", params[2]);
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }
    if (tosec && !tosec_load_database_with_cache(0, 0)) {
        fprintf(stderr, "Cannot load TOSEC .dat files from databases/TOSEC next to the executable.\n");
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }
#endif

    FileIterator iter = {0};
    if (!init_iterator(&iter, params[2], recursive, &allowed_extensions)) {
        free_iterator(&iter);
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }

    char file_path[_MAX_PATH], file_name[_MAX_PATH];
    while (get_next_file(&iter, file_path, file_name)) {
        bool tosec_matched = false;

        if (total_items > 1 && show_messages && adfw) print_disk_header(file_path);
#ifdef __linux__
        adf = load_raw_image(file_path);
        if (!adf) { errorlevel = ERRORLEVEL_READ_ERROR; break; }
#else
        adf = image_read(file_path);
        errorlevel = validate_adf(adf, file_path);
        if (errorlevel != ERRORLEVEL_OK) continue;
#endif
        if (tosec) {
            tosec_matched = identify_adf_in_tosec_with_cache(
                adf, recognize_by, should_rename, use_cache, rebuild_cache, !adfw);
        }
        if (adfw && !tosec_matched) {
#ifdef __linux__
            if (!identify_adf_in_adfw(adf, false, 0, 0)) { errorlevel = ERRORLEVEL_READ_ERROR; break; }
#else
            identify_adf_in_adfw(adf, should_rename, use_cache, rebuild_cache);
#endif
        }
        adf_free(adf);
        adf = NULL;
    }
#ifdef __linux__
    if (iter.error) errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
#endif
    free_iterator(&iter);

cleanup:
    if (adf) adf_free(adf);
    string_vector_cleanup(&allowed_extensions);
    tosec_cleanup();

    return errorlevel;
}

DEFINE_COMMAND_NOADF(identify, IDENTIFY);
