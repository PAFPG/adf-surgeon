#ifndef CONSTANTS_H
#define CONSTANTS_H

#include <stdint.h>
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x4

#define SECTOR_SIZE 512
#define SECTORS_PER_TRACK 11
#define HEADS_PER_CYLINDER 2
#define TRACKS_PER_CYLINDER HEADS_PER_CYLINDER
#define CYLINDERS 80
#define TRACK_SIZE (SECTOR_SIZE * SECTORS_PER_TRACK)
#define CYLINDER_SIZE (TRACK_SIZE * 2)
#define NUM_SECTORS 1760
#define NUM_SECTORS_HD (NUM_SECTORS * 2)
#define ROOT_BLOCK_SECTOR 880
#define ROOT_BLOCK_SECTOR_HD (ROOT_BLOCK_SECTOR * 2)
#define MAX_PATH_LENGTH 1024
#define DATE_LENGTH 24
#define PROTECTION_FLAGS_STRING_LENGTH 8
#define OFS_DATA_SIZE 488
#define MAX_COMMENT_LENGTH 79
#define MAX_NAME_LENGTH 30
#define MAX_LFN_NAME_LENGTH 107
#define MAX_DIRC_COMMENT_LENGTH 22
#define HASH_TABLE_SIZE 72
#define BAM_PAGES_SIZE 25
#define AMIGA_EPOCH_YEAR 1978

#define BAD_SECTOR_PATTERN "-=[BAD SECTOR]=-"
#define SADDAM_SECTOR_PATTERN_1 "IRAK"
#define SADDAM_SECTOR_PATTERN_2 "HARD"
#define SADDAM_SECTOR_PATTERN_3 "LAME"
#define SADDAM_SECTOR_PATTERN_4 "LOOM"
#define SADDAM_SECTOR_PATTERN_5 "RISC"
#define DMSERR_SECTOR_PATTERN "DMS!!ERRDMS!!ERR"
#define WRONG_MFM_DECODED_PATTERN "UUU]"

#define CHECKSUM_POSITION_IN_COMMON_BLOCK 20
#define CHECKSUM_POSITION_IN_BAM_BLOCK 0
#define CHECKSUM_POSITION_IN_BOOTBLOCK 4

#define ERRORLEVEL_BAD_PARAMS 9000
#define ERRORLEVEL_FILE_ACCESS_ERROR 9001
#define ERRORLEVEL_INTERRUPTED 9002

#define PRINT_MODE_SECTOR 0
#define PRINT_MODE_TRACKS 1
#define PRINT_MODE_TRACKS_WITH_SECTOR 2
#define PRINT_MODE_SECTOR_VALUE 3

#define FN_OK 0
#define FN_FAIL -1

/* block primary and secondary types */

#define T_HEADER 2
#define T_DATA 8
#define T_LIST 16
#define T_DIRC 33
#define T_COMMENT 64
#define ST_ROOT 1
#define ST_DIR 2
#define ST_LSOFT 3
#define ST_LDIR 4
#define ST_FILE -3
#define ST_LFILE -4

#define SECTOR_UNRECOGNIZED 0
#define SECTOR_IS_ZERO 1
#define SECTOR_IS_DOS_FORMATTED 2
#define SECTOR_IS_DOS_FORMATTED_ALT 3
#define SECTOR_IS_XCOPY_FORMATTED 4
#define SECTOR_IS_GW_BAD_SECTOR 5
#define SECTOR_IS_DMS_ERR 6
#define SECTOR_IS_REPEATING_PATTERN 7
#define SECTOR_IS_OFS_DATA 30
#define SECTOR_IS_DIR_HEADER 31
#define SECTOR_IS_FILE_EXTENSION_BLOCK 32
#define SECTOR_IS_DIRECTORY_CACHE 33
#define SECTOR_IS_FILE_HEADER 34
#define SECTOR_IS_ROOTBLOCK 35
#define SECTOR_IS_DIR_HARDLINK 36
#define SECTOR_IS_FILE_HARDLINK 37
#define SECTOR_IS_SOFTLINK 38
#define SECTOR_IS_BOOTBLOCK 39
#define SECTOR_IS_BAM 40
#define SECTOR_IS_FFS_DATA 41
#define SECTOR_IS_BAM_EXTENSION 42
#define SECTOR_IS_WRONG_MFM_DECODED 43
#define SECTOR_IS_CRC_ERROR 44
#define SECTOR_IS_OLD_BAM 45
#define SECTOR_IS_COMMENT_BLOCK 46

#define SD_SEPARATOR " : "
#define DIR_SEPARATOR " | "
#define ROW_SEPARATOR "-+-"
#define DIR_NEST "  "
#define INVALID_DATE "-----Invalid date-----"
#define SD_NL 0
#define SD_SEP 1
#define SD_NOTHING 2

#define BAM_SYMBOL_FREE '.'
#define BAM_SYMBOL_USED 'O'
#define BAM_SYMBOL_BOOTBLOCK 'b'
#define BAM_SYMBOL_ROOTBLOCK 'R'
#define BAM_SYMBOL_BAM 'B'
#define BAM_SYMBOL_BAM_EXTENSION 'G'
#define BAM_SYMBOL_DATA 'd'
#define BAM_SYMBOL_FILE_HEADER 'F'
#define BAM_SYMBOL_FILE_EXTENSION_BLOCK 'E'
#define BAM_SYMBOL_DIR_HEADER 'D'
#define BAM_SYMBOL_DIRECTORY_CACHE 'C'
#define BAM_SYMBOL_DIR_HARDLINK 'H'
#define BAM_SYMBOL_FILE_HARDLINK 'h'
#define BAM_SYMBOL_SOFTLINK 'S'
#define BAM_SYMBOL_BAD 'X'
#define BAM_SYMBOL_EMPTY '0'

#define BAM_BLOCKS_IN_LINE 50
#define MARK_DIR "<DIR>"
#define MARK_NA_WORD "----"
#define MARK_NA_LONG "--------"
#define MARK_DELETED "[del]"
#define MARK_DELETED_DIR "lost-dir"
#define MARK_NOT_EXIST "-------------------------------------------------------------------------------------"
#define MARK_TABLE_LINE "-------------------------------------------------------------------------------------"

/* Directory listings show dates without the seconds/ticks tail that
 * DATE_LENGTH allows for, e.g. "25.12.1999 14:03". */
#define DIR_DATE_LENGTH 16
#define DIR_INVALID_DATE "--Invalid date--"

#define VALUE_VALID "Valid"
#define VALUE_INVALID "Invalid"
#define VALUE_OK "OK"
#define VALUE_NOT_OK "NOT OK"

#define IS_PATH_FILE 1
#define IS_PATH_DIR 2
#define IS_PATH_UNKNOWN -1

#define PARAM_ADF "adf = path to the ADF file\n"
#define PARAM_ADF_PATTERN "adf_pattern = path to ADF file or directory (*? wildcard allowed), e.g. game-disk*.adf or c:\\amiga\\games or work\\utils-10?.adf\n"
#define PARAM_ADF1 "adf1 = path to the ADF file\n"
#define PARAM_ADF2 "adf2 = path to the ADF file\n"
#define PARAM_AMIGA_DIR_PATH "amiga_dir_path = full path to directory in ADF, e.g. devs or fonts/topaz\n"
#define PARAM_AMIGA_FILE_PATH "amiga_file_path = full path to file in ADF, e.g. s/startup-sequence\n"
#define PARAM_AMIGA_FILE_PATTERN "amiga_file_pattern = full path to file (*? wildcard allowed) in ADF, e.g. s/startup* or file0??.iff\n"
#define PARAM_AMIGA_FILEDIR_NAME "amiga_name = name (without path) of file/directory in ADF, e.g. devs or Assign\n"
#define PARAM_AMIGA_FILEDIR_PATH "amiga_path = full path to file/directory in ADF\n"
#define PARAM_AMIGA_FILEDIR_PATTERN "amiga_path_pattern = full path to file/directory (*? wildcard allowed) in ADF, e.g. file*, or file0??.iff\n"
#define PARAM_STRING_WILDCARD "string_wildcard = string with wildcards (*?) to search for, e.g. icon* or icon.library\n"

#define PARAM_DATE "date = date in format \"DD.MM.YYYY HH:MM:SS.XX\" or \"29.02.2024 12:34:56\" or \"29.02.2024\""
#define PARAM_DEST_ADF "dest_adf = path to the destination (modified) ADF file\n"
#define PARAM_FILEHEADER "--file-header = number of sector where FileHeader is located\n"
#define PARAM_HEADER "--header = number of sector where FileHeader or DirectoryHeader is located\n"
#define PARAM_HEADER_A "header = sector referenced as header by file/dir blocks [0..1759]\n"
#define PARAM_INPUT_FILE "input_file = local file path\n"
#define PARAM_OUTPUT_DIR "output_dir = directory where to save file(s) (directory tree will be created if needed)\n"
#define PARAM_OUTPUT_FILE_PATH "output_file_path = local file path (directory tree will be created if needed)\n"
#define PARAM_SECTOR "sector = sector number in ADF [0..1759]\n"
#define PARAM_SECTORS "sectors = sector(s) number in ADF [0..1759], e.g. 5,10-20\n"
#define PARAM_SECTORS1 "sectors1 = sector(s) number in source ADF [0..1759], e.g. 5,10-20\n"
#define PARAM_SECTORS2 "sectors2 = sector(s) number in dest ADF [0..1759], e.g. 5,10-20\n"
#define PARAM_SOURCE_ADF "source_adf = path to the source ADF file\n"
#define PARAM_STRING_HEX "hex|string = input as string or hex values, e.g. \"test string\" or \"DE AD\"\n"
#define PARAM_STRING_HEX_TYPE "hex|string = type of input parameter\n"
#define PARAM_OVERRIDE_BLOCK_TYPE "--type=X = override block type :\n" PARAM_BLOCK_TYPES
#define PARAM_BLOCK_TYPE "--type=X = block type :\n" PARAM_BLOCK_TYPES
#define PARAM_TRACKS "--tracks = display tracks instead of sector numbers\n"

#define PARAM_BLOCK_TYPES                      \
    "    (b) Boot Block\n"                     \
    "    (R) Root Block\n"                     \
    "    (B) Block Allocation Map\n"           \
    "    (G) Block Allocation Map Extension\n" \
    "    (d) Data Block\n"                     \
    "    (F) File Header\n"                    \
    "    (E) File Extension\n"                 \
    "    (D) Directory Header\n"               \
    "    (C) Directory Cache\n"                \
    "    (H) Hard Link (dir)\n"                \
    "    (h) Hard Link (file)\n"               \
    "    (S) Soft Link\n"
#define FIELD_LEN 22

// disk types
// 0x444F5300	DOS0	Original (OFS)                              0000 0000
// 0x444F5301	DOS1	FastFileSystem (FFS)                        0000 0001
// 0x444F5302	DOS2	International Mode OFS                      0000 0010
// 0x444F5303	DOS3	International Mode FFS                      0000 0011
// 0x444F5304	DOS4	Directory caching International Mode OFS    0000 0100
// 0x444F5305	DOS5	Directory caching International Mode FFS    0000 0101
// 0x444F5306	DOS6	Long Name International Mode OFS            0000 0110
// 0x444F5307	DOS7	Long Name International Mode FFS            0000 0111

// 0    FFS         OFS
// 1    INTL ONLY   NO_INTL ONLY
// 2    DIRC&INTL   NO_DIRC&INTL

// DOS\0: The original Amiga filesystem (OFS). This was left in for compatibility purposes, and the majority floppy disks shipped by software companies or as magazine coverdisks used this dostype so that they would boot on pre-2.x machines like the Amiga 500. It also meant that users with existing OFS-formatted drives could read them once they had installed FFS to the RDB.
// DOS\1: The new filesystem, FFS. The first, disk-based releases of FFS did not have any additional modes.
// DOS\2: "International" (OFS-INTL) mode allows OFS to handle filenames with "international characters" - i.e. those not found in English (Latin character set), such as ä and ê.
// DOS\3: International mode, for FFS (FFS-INTL). This was the most commonly used FFS mode. (All higher dostypes have international mode always enabled.)
// DOS\4: "Directory Cache" (OFS-DC) mode enabled to primitive cache by creating dedicated directory lists instead of having to pick up the linked directory/file entries that lie scattered over the disk. A certain (small) amount of disk space to store the directory data is allocated.[5] The DirCache option improved directory reading speed drastically but creating, deleting and renaming files became slower. It did not increase the speed of reading individual files.
// DOS\5: Directory caching with FFS (FFS-DC). Both dircache modes were not backwards compatible with earlier versions of FFS.
// DOS\6: "Long Filename" (OFS-LNFS). This allowed files to have a longer filename (up to 107 characters) than the usual Amiga limit, which was 31 characters.[6]
// DOS\7: Long filenames for FFS (FFS-LNFS).

// errors
#define ERROR_MEMORY_ALLOCATION_FAILED "Memory allocation failed\n"
#define ERROR_INVALID_ADF_FILE "Invalid ADF file\n"

// "empty" sectors
extern uint8_t sector_zeroes[SECTOR_SIZE];  // 0x00..0x00
extern uint8_t sector_xcopy[8];             // (W)XCOPY
extern uint8_t sector_formatted_dos[2];     // DO..DO..
extern uint8_t sector_formatted_dos2[2];    // Do..Do..

#if defined(_M_X64) || defined(__x86_64__) || defined(_M_AMD64)
#define ARCH_X64 1
#else
#define ARCH_X64 0
#endif

#if ARCH_X64
#define ARCH_NAME "x64"
#else
#define ARCH_NAME "x86"
#endif

#if defined(__clang__)
#define COMPILER_NAME "Clang"
#elif defined(__TINYC__)
#define COMPILER_NAME "TCC"
#else
#define COMPILER_NAME "C compiler"
#endif

#endif  // CONSTANTS_H
