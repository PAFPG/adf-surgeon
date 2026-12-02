#ifndef ADF_ISSUES_H
#define ADF_ISSUES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "adf_operations.h"

typedef enum
{
    ADF_ISSUE_BLOCK_OUT_OF_BOUNDS = 1,
    ADF_ISSUE_WRONG_CHECKSUM = 2,
    ADF_ISSUE_BLOCK_REFERRED_TWICE = 3,
    ADF_ISSUE_UNKNOWN_SECTYPE = 4,

    ADF_ISSUE_ROOT_TYPE_NOT_T_HEADER = 10,
    ADF_ISSUE_ROOT_HASHTABLE_LOOP = 11,
    ADF_ISSUE_ROOT_NAME_TOO_LONG = 12,
    ADF_ISSUE_ROOT_WRONG_HTSIZE = 13,
    ADF_ISSUE_ROOT_UNUSED_NOT_ZERO = 14,

    ADF_ISSUE_USERDIR_TYPE_NOT_T_HEADER = 20,
    ADF_ISSUE_USERDIR_HASHTABLE_LOOP = 21,
    ADF_ISSUE_USERDIR_HASHCHAIN_LOOP = 22,
    ADF_ISSUE_USERDIR_NAME_TOO_LONG = 23,
    ADF_ISSUE_USERDIR_COMMENT_TOO_LONG = 24,
    ADF_ISSUE_USERDIR_WRONG_OWNKEY = 25,
    ADF_ISSUE_USERDIR_WRONG_PARENT = 26,
    ADF_ISSUE_USERDIR_EXTENSION_NOT_ZERO = 27,
    ADF_ISSUE_USERDIR_UNUSED_NOT_ZERO = 28,

    ADF_ISSUE_FILEHEADER_TYPE_NOT_T_HEADER = 30,
    ADF_ISSUE_FILEHEADER_HASHCHAIN_LOOP = 31,
    ADF_ISSUE_FILEHEADER_NAME_TOO_LONG = 32,
    ADF_ISSUE_FILEHEADER_COMMENT_TOO_LONG = 33,
    ADF_ISSUE_FILEHEADER_WRONG_OWNKEY = 34,
    ADF_ISSUE_FILEHEADER_WRONG_FIRSTDATA = 35,
    ADF_ISSUE_FILEHEADER_WRONG_PARENT = 36,
    ADF_ISSUE_FILEHEADER_WRONG_BYTESIZE = 37,
    ADF_ISSUE_FILEHEADER_UNUSED_NOT_ZERO = 38,
    ADF_ISSUE_FILEHEADER_WRONG_HIGHSEQ = 39,

    ADF_ISSUE_FILELIST_TYPE_NOT_T_LIST = 40,
    ADF_ISSUE_FILELIST_SECTYPE_NOT_ST_FILE = 41,
    ADF_ISSUE_FILELIST_WRONG_OWNKEY = 42,
    ADF_ISSUE_FILELIST_WRONG_PARENT = 43,
    ADF_ISSUE_FILELIST_UNUSED_NOT_ZERO = 44,

    ADF_ISSUE_FILEDATA_WRONG_NEXTDATA = 50,
    ADF_ISSUE_FILEDATA_TYPE_NOT_T_DATA = 51,
    ADF_ISSUE_FILEDATA_WRONG_HEADER = 52,
    ADF_ISSUE_FILEDATA_WRONG_SEQNUM = 53,
    ADF_ISSUE_FILEDATA_WRONG_DATASIZE = 54,
    ADF_ISSUE_FILEDATA_REMAINING_NEXTDATA = 55,
    ADF_ISSUE_HASHTABLE_WRONG_HASH_VALUE = 56,
    ADF_ISSUE_BLOCK_REFERRED_TWICE_ALL_REFS = 57,

    ADF_ISSUE_INVALID_FILE_HEADER_HASH_SECTOR = 100,
    ADF_ISSUE_INVALID_FILE_EXT_HASH_SECTOR = 101,
    ADF_ISSUE_INVALID_FILE_EXTENSION_SECTOR = 102,
    ADF_ISSUE_INVALID_OFS_FIRST_DATA_SECTOR = 103,
    ADF_ISSUE_INVALID_OFS_NEXT_DATA_SECTOR = 104,
    ADF_ISSUE_OFS_DATA_BLOCK_LOOP = 105,
    ADF_ISSUE_OFS_DATA_HEADER_MISMATCH = 106,
    ADF_ISSUE_OFS_HASH_TO_NEXTDATA_FALLBACK = 107,
    ADF_ISSUE_FILE_EXTRACT_FAILED = 108,
    ADF_ISSUE_FILE_EXTRACT_EMPTY_RESULT = 109,

    ADF_ISSUE_INVALID_DATE = 120,
    ADF_ISSUE_BAM_ALLOCATION_MISMATCH = 121,
    ADF_ISSUE_BOOTBLOCK_CHECKSUM = 122,
    ADF_ISSUE_BOOTBLOCK_ROOT_POINTER = 123,
    ADF_ISSUE_ROOTBLOCK_NOT_FOUND = 124,
    ADF_ISSUE_BAM_POINTER = 125,
    ADF_ISSUE_BAM_CHECKSUM = 126,
    ADF_ISSUE_BAM_FLAG = 127
} AdfIssueCode;

typedef struct
{
    AdfIssueCode code;
    uint32_t     sector;
    uint32_t     related_sector;
    uint32_t     value;
    bool         repairable;
} AdfIssue;

typedef struct
{
    AdfIssue *items;
    size_t    size;
    size_t    capacity;
} AdfIssueList;

void adf_issue_list_init(AdfIssueList *issues);
void adf_issue_list_cleanup(AdfIssueList *issues);
int  adf_issue_list_add(AdfIssueList *issues, AdfIssueCode code, uint32_t sector,
                        uint32_t related_sector, uint32_t value);

int adf_detect_issues(const ADF_File *adf, AdfIssueList *issues);

const char *adf_issue_code_name(AdfIssueCode code);
const char *adf_issue_code_description(AdfIssueCode code);
bool        adf_issue_code_is_repairable(AdfIssueCode code);

/* The sector the issue actually sits in, which for issues found while walking
 * a file is the offending block rather than the header that owns it. */
uint32_t adf_issue_faulty_sector(const AdfIssue *issue);

/* Writes a human-readable one-liner for issue into text, e.g. "Sector 548 -
 * file data block has the wrong primary type (found type 0x4C495354, in
 * s/startup-sequence)". The raw value is only spelled out where it means
 * something for that code. When adf is given, the owning block is resolved to
 * its Amiga path; pass NULL to fall back to the bare sector number. With
 * include_code the code name is appended in brackets. */
void adf_issue_format(const ADF_File *adf, const AdfIssue *issue, bool include_code,
                      char *text, size_t text_size);

#endif  // ADF_ISSUES_H
