#ifndef BLOCKS_H
#define BLOCKS_H

#include <stdint.h>

#include "adf_operations.h"
#include "constants.h"

typedef struct
{
    char     diskType[4];           // 'DOS' + flags
    uint32_t chksum;                // special block checksum
    uint32_t rootblock;             // rootblock sector, 880 for DD and HD
    char     bootblock_code[1012];  // variable size based on disk type
} BootBlock;

typedef struct
{
    uint32_t type;                      // block primary type = T_HEADER (value 2)
    uint32_t header_key;                // unused in rootblock (value 0)
    uint32_t high_seq;                  // unused (value 0)
    uint32_t ht_size;                   // Hash table size in long (= SECTOR_SIZE/4 - 56), for floppy disk value 0x48
    uint32_t first_data;                // unused (value 0)
    uint32_t chksum;                    // Rootblock checksum
    uint32_t ht[HASH_TABLE_SIZE];       // hash table (entry block number), for floppy disk: size=72 longwords
    uint32_t bm_flag;                   // bitmap flag, -1 means VALID
    uint32_t bm_pages[BAM_PAGES_SIZE];  // bitmap blocks pointers (first one at bm_pages[0])
    uint32_t bm_ext;                    // first bitmap extension block (Hard disks only)
    uint32_t r_days;                    // last root alteration date : days since 1 jan 78
    uint32_t r_mins;                    // minutes past midnight
    uint32_t r_ticks;                   // ticks (1/50 sec) past last minute
    uint8_t  name_len;                  // volume name length
    char     diskname[30];              // volume name
    uint8_t  UNUSED1;                   // set to 0
    uint32_t UNUSED2;                   // set to 0
    uint32_t UNUSED3;                   // set to 0
    uint32_t v_days;                    // last disk alteration date : days since 1 jan 78
    uint32_t v_mins;                    // minutes past midnight
    uint32_t v_ticks;                   // ticks (1/50 sec) past last minute
    uint32_t c_days;                    // filesystem creation date
    uint32_t c_mins;
    uint32_t c_ticks;
    uint32_t next_hash;   // unused (value = 0)
    uint32_t parent_dir;  // unused (value = 0)
    uint32_t extension;   // FFS: first directory cache block, 0 otherwise
    uint32_t sec_type;    // block secondary type = ST_ROOT (value 1)
} RootBlock;

typedef struct
{
    uint32_t type;                          // primary type : T_LIST (== 16)
    uint32_t header_key;                    // self pointer
    uint32_t high_seq;                      // number of data blk ptr stored
    uint32_t UNUSED1;                       // unused (== 0)
    uint32_t UNUSED2;                       // unused (== 0)
    uint32_t chksum;                        // rootblock algorithm
    uint32_t data_blocks[HASH_TABLE_SIZE];  // data blk ptr (first at SECTOR_SIZE-204)
    uint32_t info[46];                      // unused (== 0)
    uint32_t UNUSED3;                       // unused (== 0)
    uint32_t parent;                        // file header block
    uint32_t extension;                     // next file header extension block, 0 for the last
    uint32_t sec_type;                      // secondary type : ST_FILE (== -3)
} FileExtensionBlock;

typedef struct
{
    uint32_t type;                 // block primary type = T_HEADER (value 2)
    uint32_t header_key;           // self pointer
    uint32_t UNUSED1[3];           // unused (== 0)
    uint32_t chksum;               // normal checksum algorithm
    uint32_t ht[HASH_TABLE_SIZE];  // hash table (entry block number)
    uint32_t UNUSED2[2];           // unused (== 0)
    // uint16_t UID;               // User ID
    // uint32_t GID;               // Group ID
    uint32_t protect;                                 // protection flags
    uint32_t UNUSED3;                                 // unused (== 0)
    uint8_t  comm_len;                                // directory comment length
    char     comment[MAX_COMMENT_LENGTH + 1];         // comment (max. 79 chars permitted)
    char     UNUSED4[91 - (MAX_COMMENT_LENGTH + 1)];  // set to 0
    uint32_t days;                                    // last access date (days since 1 jan 78)
    uint32_t mins;                                    // last access time
    uint32_t ticks;                                   // in 1/50s of a seconds
    uint8_t  name_len;                                // directory name length
    char     dirname[MAX_NAME_LENGTH + 1];            // directory name (max. 30 chars permitted)
    uint32_t UNUSED5[2];                              // set to 0
    uint32_t next_link;                               // FFS : hardlinks chained list (first=newest)
    uint32_t UNUSED6[5];                              // set to 0
    uint32_t hash_chain;                              // next entry ptr with same hash
    uint32_t parent;                                  // parent directory
    uint32_t extension;                               // FFS : first directory cache block
    uint32_t sec_type;                                // secondary type : ST_USERDIR (== 2)
} DirectoryHeaderBlock;

typedef struct
{
    uint32_t type;                 // block primary type = T_HEADER (value 2)
    uint32_t header_key;           // self pointer
    uint32_t UNUSED1[3];           // unused (== 0)
    uint32_t chksum;               // normal checksum algorithm
    uint32_t ht[HASH_TABLE_SIZE];  // hash table (entry block number)
    uint32_t UNUSED2;              // unused (== 0)
    uint16_t UID;                  // User ID
    uint16_t GID;                  // Group ID
    uint32_t protect;              // protection flags
    uint32_t UNUSED3;              // unused (== 0)
    char     NaC[112];             // merged name and comment as BCPL strings
    uint32_t comment_block;        // associated CommentBlock, or 0
    uint32_t UNUSED4[2];           // unused (== 0)
    uint32_t days;                 // last access date (days since 1 jan 78)
    uint32_t mins;                 // last access time
    uint32_t ticks;                // in 1/50s of a second
    uint32_t UNUSED5[2];           // unused (== 0)
    uint32_t next_link;            // FFS: hardlinks chained list
    uint32_t UNUSED6[5];           // unused (== 0)
    uint32_t hash_chain;           // next entry ptr with same hash
    uint32_t parent;               // parent directory
    uint32_t extension;            // first directory cache block
    uint32_t sec_type;             // secondary type: ST_USERDIR (== 2)
} LFNDirectoryHeaderBlock;

typedef struct
{
    uint32_t type;                          // block primary type T_HEADER (==2)
    uint32_t header_key;                    // self pointer (to this block)
    uint32_t high_seq;                      // number of data block ptr stored here
    uint32_t data_size;                     // unused (==0)
    uint32_t first_data;                    // first data block ptr
    uint32_t chksum;                        // same algorithm as rootblock
    uint32_t data_blocks[HASH_TABLE_SIZE];  // data blk ptr (first at SECTOR_SIZE-204 )
    uint32_t UNUSED1;                       // == 0
    uint16_t UID;                           // UserID
    uint16_t GID;                           // GroupID
    uint32_t protect;                       // protection flags
    uint32_t byte_size;                     // file size in bytes
    uint8_t  comm_len;                      // file comment length
    char     comment[79];                   // comment (max. 79 chars permitted)
    char     UNUSED2[12];                   // set to 0
    uint32_t days;                          // last change date (days since 1 jan 78)
    uint32_t mins;                          // last change time
    uint32_t ticks;                         // in 1/50s of a second
    uint8_t  name_len;                      // filename length
    char     filename[MAX_NAME_LENGTH];     // filename (max. 30 chars permitted)
    char     UNUSED3[1];                    // set to 0
    uint32_t UNUSED4;                       // set to 0
    uint32_t real_entry;                    // FFS : unused (== 0)
    uint32_t next_link;                     // FFS : hardlinks chained list (first=newest)
    uint32_t UNUSED5[5];                    // set to 0
    uint32_t hash_chain;                    // next entry ptr with same hash
    uint32_t parent;                        // parent directory
    uint32_t extension;                     // pointer to 1st file extension block
    uint32_t sec_type;                      // secondary type : ST_FILE (== -3)
} FileHeaderBlock;

typedef struct
{
    uint32_t type;                          // block primary type = T_HEADER (== 2)
    uint32_t header_key;                    // self pointer
    uint32_t high_seq;                      // number of data block ptrs stored here
    uint32_t data_size;                     // unused (== 0)
    uint32_t first_data;                    // first data block ptr
    uint32_t chksum;                        // same algorithm as rootblock
    uint32_t data_blocks[HASH_TABLE_SIZE];  // data block pointers
    uint32_t UNUSED1;                       // unused (== 0)
    uint16_t UID;                           // User ID
    uint16_t GID;                           // Group ID
    uint32_t protect;                       // protection flags
    uint32_t byte_size;                     // file size in bytes
    char     NaC[112];                      // merged name and comment as BCPL strings
    uint32_t comment_block;                 // associated CommentBlock, or 0
    uint32_t UNUSED2[2];                    // unused (== 0)
    uint32_t days;                          // last change date (days since 1 jan 78)
    uint32_t mins;                          // last change time
    uint32_t ticks;                         // in 1/50s of a second
    uint32_t UNUSED3[2];                    // unused (== 0)
    uint32_t next_link;                     // FFS: hardlinks chained list
    uint32_t UNUSED4[5];                    // unused (== 0)
    uint32_t hash_chain;                    // next entry ptr with same hash
    uint32_t parent;                        // parent directory
    uint32_t extension;                     // first file extension block
    uint32_t sec_type;                      // secondary type: ST_FILE (== -3)
} LFNFileHeaderBlock;

typedef struct
{
    int      available;
    uint32_t unused1;
    uint8_t  unused2[12];
    uint8_t  unused3;
    uint32_t unused4;
    uint8_t  unused5[5 * 4];
} FileHeaderVerboseFieldsN;

typedef struct
{
    int      available;
    uint8_t  unused1[3 * 4];
    uint8_t  unused2[2 * 4];
    uint32_t unused3;
    uint8_t  unused4[11];
    uint8_t  unused5[2 * 4];
    uint8_t  unused6[5 * 4];
} DirectoryHeaderVerboseFieldsN;

typedef struct
{
    uint32_t                 type;
    uint32_t                 header_key;
    uint32_t                 comment_block;
    uint32_t                 high_seq;
    uint32_t                 data_size;
    uint32_t                 first_data;
    uint32_t                 chksum;
    uint32_t                 data_blocks[HASH_TABLE_SIZE];
    uint16_t                 UID;
    uint16_t                 GID;
    uint32_t                 protect;
    uint32_t                 byte_size;
    uint8_t                  comm_len;
    char                     comment[MAX_COMMENT_LENGTH + 1];
    uint32_t                 days;
    uint32_t                 mins;
    uint32_t                 ticks;
    uint8_t                  name_len;
    char                     filename[MAX_LFN_NAME_LENGTH + 1];
    uint32_t                 next_link;
    uint32_t                 hash_chain;
    uint32_t                 parent;
    uint32_t                 extension;
    uint32_t                 sec_type;
    FileHeaderVerboseFieldsN verbose;
} FileHeaderBlockN;

typedef struct
{
    uint32_t                      type;
    uint32_t                      header_key;
    uint32_t                      chksum;
    uint32_t                      ht[HASH_TABLE_SIZE];
    uint32_t                      protect;
    uint32_t                      comment_block;
    uint8_t                       comm_len;
    char                          comment[MAX_COMMENT_LENGTH + 1];
    uint32_t                      days;
    uint32_t                      mins;
    uint32_t                      ticks;
    uint8_t                       name_len;
    char                          dirname[MAX_LFN_NAME_LENGTH + 1];
    uint32_t                      next_link;
    uint32_t                      hash_chain;
    uint32_t                      parent;
    uint32_t                      extension;
    uint32_t                      sec_type;
    DirectoryHeaderVerboseFieldsN verbose;
} DirectoryHeaderBlockN;

typedef struct
{
    uint32_t type;                             // block primary type = T_COMMENT (== 64)
    uint32_t header_key;                       // self pointer
    uint32_t entry_header_key;                 // associated directory entry block
    uint32_t UNUSED1[2];                       // unused (== 0)
    uint32_t chksum;                           // normal checksum algorithm
    char     comment[MAX_COMMENT_LENGTH + 1];  // comment as a BCPL string
    uint32_t UNUSED2[102];                     // unused (== 0)
} CommentBlock;

typedef struct
{
    uint32_t type;                    // primary type : T_DATA (== 8)
    uint32_t header_key;              // pointer to file header block
    uint32_t seq_num;                 // file data block number (first is #1)
    uint32_t data_size;               // data size <= (SECTOR_SIZE-24)
    uint32_t next_data;               // next data block ptr (0 for last)
    uint32_t chksum;                  // rootblock algorithm
    uint8_t  data[SECTOR_SIZE - 24];  // file data size <= (SECTOR_SIZE-24)
} DataBlockOFS;

typedef struct
{
    uint8_t data[SECTOR_SIZE];  // file data
} DataBlockFFS;

typedef struct
{
    uint32_t chksum;                    // checksum, normal algorithm
    uint32_t map[SECTOR_SIZE / 4 - 1];  // map, (SECTOR_SIZE/4)-1
} BitmapAllocationBlock;

typedef struct
{
    uint32_t type;                             // block primary type = T_HEADER (value 2)
    uint32_t header_key;                       // self pointer
    uint32_t UNUSED1[3];                       // unused (== 0)
    uint32_t chksum;                           // normal checksum algorithm
    uint32_t UNUSED2[(SECTOR_SIZE / 4) - 54];  // set to 0
    uint32_t protect;                          // protection flags (set to 0 by default)
    uint32_t UNUSED3;                          // unused (== 0)
    uint8_t  comm_len;                         // comment length
    char     comment[MAX_COMMENT_LENGTH];      // comment (max. 79 chars permitted)
    char     UNUSED4[12];                      // set to 0
    uint32_t days;                             // last access date (days since 1 jan 78)
    uint32_t mins;                             // last access time
    uint32_t ticks;                            // in 1/50s of a seconds
    uint8_t  name_len;                         // hard link name length
    char     name[MAX_NAME_LENGTH + 1];        // hardlink name (max. 30 chars permitted)
    uint32_t UNUSED5;                          // set to 0
    uint32_t real_entry;                       // FFS : pointer to "real" file or directory
    uint32_t next_link;                        // FFS : hardlinks chained list (first=newest)
    uint32_t UNUSED6[5];                       // set to 0
    uint32_t hash_chain;                       // next entry ptr with same hash
    uint32_t parent;                           // parent directory
    uint32_t UNUSED7;                          // set to 0
    uint32_t sec_type;                         // secondary type : ST_LINKFILE = -4, ST_LINKDIR = 4
} HardLink;

typedef struct
{
    uint32_t type;                         // block primary type = T_HEADER (value 2)
    uint32_t header_key;                   // self pointer
    uint32_t UNUSED1[3];                   // unused (== 0)
    uint32_t chksum;                       // normal checksum algorithm
    char     symbolic_name[287];           // path name to referenced object, Cstring, for floppy disk: size= 288 - 1 chars
    uint32_t UNUSED2[3];                   // unused (== 0)
    uint32_t protect;                      // protection flags (set to 0 by default)
    uint8_t  comm_len;                     // comment length
    char     comment[MAX_COMMENT_LENGTH];  // comment (max. 79 chars permitted)
    char     UNUSED3[12];                  // set to 0
    uint32_t days;                         // last access date (days since 1 jan 78)
    uint32_t mins;                         // last access time
    uint32_t ticks;                        // in 1/50s of a seconds
    uint8_t  name_len;                     // soft link name length
    char     slname[MAX_NAME_LENGTH + 1];  // softlink name (max. 30 chars permitted)
    uint32_t UNUSED4[8];                   // set to 0
    uint32_t hash_chain;                   // next entry ptr with same hash
    uint32_t parent;                       // parent directory
    uint32_t UNUSED5;                      // set to 0
    uint32_t sec_type;                     // secondary type : ST_SOFTLINK = 3
} SoftLink;

typedef struct
{
    uint32_t header;   // entry block pointer (the link block for a link)
    uint32_t size;     // file size (0 for a directory or a link)
    uint32_t protect;  // protection flags (0 for a link ?)
    uint32_t UID;
    uint16_t days;
    uint16_t mins;
    uint16_t ticks;
    uint8_t  type;      // secondary type
    uint8_t  name_len;  // 1 <= len <= 30 (nl)
    char*    name;
    uint8_t  comm_len;  // 1 <= len <= 22 (cl)
    char*    comment;
    // align to word
} DirectoryCacheBlockEntry;

typedef struct
{
    uint32_t                  type;        // DIRCACHE == 33 (0x21)
    uint32_t                  header_key;  // self pointer
    uint32_t                  parent;      // parent directory
    uint32_t                  records_nb;  // directory entry records in this block
    uint32_t                  next_dirc;   // dir cache chained list
    uint32_t                  chksum;      // normal checksum
    DirectoryCacheBlockEntry* records;     // entries list
} DirectoryCacheBlock;

void* Block(const ADF_File* adf, uint32_t sector);
void* Block_new(size_t struct_size, uint8_t* sector_data);
void* Block_new_sector(size_t struct_size, const ADF_File* adf, uint32_t sector);
void* Block_new_sector_verify(size_t struct_size, const ADF_File* adf, uint32_t sector, int assert_sector_type);

void* BootBlock_create(uint8_t dos_type, uint8_t* bootcode, size_t bootcode_size);
void* RootBlock_create(char* diskname, uint32_t bitmap_sector);
void* DataBlock_create(uint8_t* data, size_t data_size, uint32_t header_key, uint32_t seq_num, uint32_t next_data, int isFFS);
void  Block_write(void* block, size_t struct_size, uint8_t* sector_data);

void Bootblock_getDiskTypeFlags(const BootBlock* bootblock, int* ffs, int* intl, int* dirc, int* lnfs, int* no_dos);

void* FileExtensionBlock_create(uint32_t* data_blocks, uint32_t header_key, uint32_t high_seq, uint32_t parent, uint32_t extension);

void*                  FileHeaderBlock_create(uint32_t* data_blocks, uint32_t header_key, uint32_t high_seq, uint32_t parent, uint32_t extension, uint32_t byte_size, const char* filename);
void*                  LFNFileHeaderBlock_create(uint32_t* data_blocks, uint32_t header_key, uint32_t high_seq, uint32_t parent, uint32_t extension, uint32_t byte_size, const char* filename);
void*                  DirectoryHeaderBlock_create(uint32_t header_key, uint32_t parent, uint32_t extension, const char* dirname);
void*                  LFNDirectoryHeaderBlock_create(uint32_t header_key, uint32_t parent, uint32_t extension, const char* dirname);
FileHeaderBlockN*      FileHeaderBlock_new(const ADF_File* adf, uint32_t sector);
DirectoryHeaderBlockN* DirectoryHeaderBlock_new(const ADF_File* adf, uint32_t sector);
void*                  CommentBlock_create(uint32_t block_sector, uint32_t entry_sector, const char* comment);

void* DirectoryCacheBlock_new(uint8_t* sector_data);
void  DirectoryCacheBlock_free(DirectoryCacheBlock* block);
#endif  // BLOCKS_H

/*
BootBlock

| Start offset (dec) | End offset (dec) | Start offset (hex) | End offset (hex) | Length (bytes, type) | Description                                         |
| ------------------ | ---------------- | ------------------ | ---------------- | -------------------- | --------------------------------------------------- |
| 0                  | 3                | \$00               | \$03             | 4 (LONG)             | `diskType` — `'DOS'` + flags                        |
| 4                  | 7                | \$04               | \$07             | 4 (LONG)             | `chksum` — special block checksum                   |
| 8                  | 11               | \$08               | \$0b             | 4 (LONG)             | `rootblock` — rootblock sector                      |
| 12                 | 1023             | \$0c               | \$03ff           | 1012 (variable)      | `bootblock_code` — variable size based on disk type |

*/

/*
Rootblock

| Start offset (dec) | End offset (dec) | Start offset (hex) | End offset (hex) | Length (bytes, type) | Description                                                |
| ------------------ | ---------------- | ------------------ | ---------------- | -------------------- | ---------------------------------------------------------- |
| 0                  | 3                | \$0000             | \$0003           | 4 (LONG)             | `type` — block primary type = T\_HEADER (2)                |
| 4                  | 7                | \$0004             | \$0007           | 4 (LONG)             | `header_key` — unused (0)                                  |
| 8                  | 11               | \$0008             | \$000b           | 4 (LONG)             | `high_seq` — unused (0)                                    |
| 12                 | 15               | \$000c             | \$000f           | 4 (LONG)             | `ht_size` — hash table size in longs (floppy: \$48)        |
| 16                 | 19               | \$0010             | \$0013           | 4 (LONG)             | `first_data` — unused (0)                                  |
| 20                 | 23               | \$0014             | \$0017           | 4 (LONG)             | `chksum` — rootblock checksum                              |
| 24                 | 311              | \$0018             | \$0137           | 288 (72 LONG)        | `ht` — hash table (entry block numbers)                    |
| 312                | 315              | \$0138             | \$013b           | 4 (LONG)             | `bm_flag` — bitmap flag (-1 = VALID)                       |
| 316                | 403              | \$013c             | \$0193           | 88 (22 LONG)         | `bm_pages` — bitmap block pointers                         |
| 404                | 407              | \$0194             | \$0197           | 4 (LONG)             | `bm_ext` — first bitmap extension block (HD only)          |
| 408                | 411              | \$0198             | \$019b           | 4 (LONG)             | `r_days` — last root alteration date (days since 1 Jan 78) |
| 412                | 415              | \$019c             | \$019f           | 4 (LONG)             | `r_mins` — minutes past midnight                           |
| 416                | 419              | \$01a0             | \$01a3           | 4 (LONG)             | `r_ticks` — ticks past last minute (1/50s)                 |
| 420                | 420              | \$01a4             | \$01a4           | 1 (BYTE)             | `name_len` — volume name length                            |
| 421                | 450              | \$01a5             | \$01c2           | 30 (BYTE)            | `diskname` — volume name                                   |
| 451                | 451              | \$01c3             | \$01c3           | 1 (BYTE)             | `UNUSED1` — set to 0                                       |
| 452                | 455              | \$01c4             | \$01c7           | 4 (LONG)             | `UNUSED2` — set to 0                                       |
| 456                | 459              | \$01c8             | \$01cb           | 4 (LONG)             | `UNUSED3` — set to 0                                       |
| 460                | 463              | \$01cc             | \$01cf           | 4 (LONG)             | `v_days` — last disk alteration date (days since 1 Jan 78) |
| 464                | 467              | \$01d0             | \$01d3           | 4 (LONG)             | `v_mins` — minutes past midnight                           |
| 468                | 471              | \$01d4             | \$01d7           | 4 (LONG)             | `v_ticks` — ticks past last minute                         |
| 472                | 475              | \$01d8             | \$01db           | 4 (LONG)             | `c_days` — filesystem creation date (days since 1 Jan 78)  |
| 476                | 479              | \$01dc             | \$01df           | 4 (LONG)             | `c_mins` — minutes past midnight                           |
| 480                | 483              | \$01e0             | \$01e3           | 4 (LONG)             | `c_ticks` — ticks past last minute                         |
| 484                | 487              | \$01e4             | \$01e7           | 4 (LONG)             | `next_hash` — unused (0)                                   |
| 488                | 491              | \$01e8             | \$01eb           | 4 (LONG)             | `parent_dir` — unused (0)                                  |
| 492                | 495              | \$01ec             | \$01ef           | 4 (LONG)             | `extension` — FFS: first dir cache block, else 0           |
| 496                | 499              | \$01f0             | \$01f3           | 4 (LONG)             | `sec_type` — block secondary type = ST\_ROOT (1)           |

*/

/*
File Extension Block

| Start offset (dec) | End offset (dec) | Start offset (hex) | End offset (hex) | Length (bytes, type) | Description                                                 |
| ------------------ | ---------------- | ------------------ | ---------------- | -------------------- | ----------------------------------------------------------- |
| 0                  | 3                | \$0000             | \$0003           | 4 (LONG)             | `type` — primary type: T\_LIST (= 16)                       |
| 4                  | 7                | \$0004             | \$0007           | 4 (LONG)             | `header_key` — self pointer                                 |
| 8                  | 11               | \$0008             | \$000b           | 4 (LONG)             | `high_seq` — number of data block ptrs stored               |
| 12                 | 15               | \$000c             | \$000f           | 4 (LONG)             | `UNUSED1` — unused (= 0)                                    |
| 16                 | 19               | \$0010             | \$0013           | 4 (LONG)             | `UNUSED2` — unused (= 0)                                    |
| 20                 | 23               | \$0014             | \$0017           | 4 (LONG)             | `chksum` — rootblock checksum algorithm                     |
| 24                 | 311              | \$0018             | \$0137           | 288 (72 LONG)        | `data_blocks` — data block pointers                         |
| 312                | 495              | \$0138             | \$01ef           | 184 (46 LONG)        | `info` — unused (= 0)                                       |
| 496                | 499              | \$01f0             | \$01f3           | 4 (LONG)             | `UNUSED3` — unused (= 0)                                    |
| 500                | 503              | \$01f4             | \$01f7           | 4 (LONG)             | `parent` — file header block                                |
| 504                | 507              | \$01f8             | \$01fb           | 4 (LONG)             | `extension` — next file header extension block (0 for last) |
| 508                | 511              | \$01fc             | \$01ff           | 4 (LONG)             | `sec_type` — secondary type: ST\_FILE (= -3)                |

*/

/*
DirectoryHeaderBlock

| Start offset (dec) | End offset (dec) | Start offset (hex) | End offset (hex) | Length (bytes, type)               | Description                                       |
| ------------------ | ---------------- | ------------------ | ---------------- | ---------------------------------- | ------------------------------------------------- |
| 0                  | 3                | \$0000             | \$0003           | 4 (LONG)                           | `type` — block primary type = T\_HEADER (2)       |
| 4                  | 7                | \$0004             | \$0007           | 4 (LONG)                           | `header_key` — self pointer                       |
| 8                  | 19               | \$0008             | \$0013           | 12 (3 LONG)                        | `UNUSED1` — unused (= 0)                          |
| 20                 | 23               | \$0014             | \$0017           | 4 (LONG)                           | `chksum` — normal checksum algorithm              |
| 24                 | 311              | \$0018             | \$0137           | 288 (72 LONG)                      | `ht` — hash table (entry block number)            |
| 312                | 319              | \$0138             | \$013f           | 8 (2 LONG)                         | `UNUSED2` — unused (= 0)                          |
| 320                | 323              | \$0140             | \$0143           | 4 (LONG)                           | `protect` — protection flags                      |
| 324                | 327              | \$0144             | \$0147           | 4 (LONG)                           | `UNUSED3` — unused (= 0)                          |
| 328                | 328              | \$0148             | \$0148           | 1 (BYTE)                           | `comm_len` — directory comment length             |
| 329                | 408              | \$0149             | \$0198           | 80 (BYTE)                          | `comment` — comment text (max. 79 chars + null)   |
| 409                | 408+?            | \$0199             | \$01f3           | 91-(MAX\_COMMENT\_LENGTH+1) (BYTE) | `UNUSED4` — padding to align                      |
| 420                | 423              | \$01a4             | \$01a7           | 4 (LONG)                           | `days` — last access date (days since 1 Jan 78)   |
| 424                | 427              | \$01a8             | \$01ab           | 4 (LONG)                           | `mins` — last access time (minutes past midnight) |
| 428                | 431              | \$01ac             | \$01af           | 4 (LONG)                           | `ticks` — in 1/50s of a second                    |
| 432                | 432              | \$01b0             | \$01b0           | 1 (BYTE)                           | `name_len` — directory name length                |
| 433                | 463              | \$01b1             | \$01cf           | 31 (BYTE)                          | `dirname` — directory name (max. 30 chars + null) |
| 464                | 471              | \$01d0             | \$01d7           | 8 (2 LONG)                         | `UNUSED5` — set to 0                              |
| 472                | 475              | \$01d8             | \$01db           | 4 (LONG)                           | `next_link` — FFS hardlinks list                  |
| 476                | 495              | \$01dc             | \$01ef           | 20 (5 LONG)                        | `UNUSED6` — set to 0                              |
| 496                | 499              | \$01f0             | \$01f3           | 4 (LONG)                           | `hash_chain` — next entry with same hash          |
| 500                | 503              | \$01f4             | \$01f7           | 4 (LONG)                           | `parent` — parent directory                       |
| 504                | 507              | \$01f8             | \$01fb           | 4 (LONG)                           | `extension` — FFS: first directory cache block    |
| 508                | 511              | \$01fc             | \$01ff           | 4 (LONG)                           | `sec_type` — secondary type = ST\_USERDIR (2)     |
*/

/*
FileHeaderBlock
| Start offset (dec) | End offset (dec) | Start offset (hex) | End offset (hex) | Length (bytes, type) | Description                                   |
| ------------------ | ---------------- | ------------------ | ---------------- | -------------------- | --------------------------------------------- |
| 0                  | 3                | \$0000             | \$0003           | 4 (LONG)             | `type` — block primary type = T\_HEADER (2)   |
| 4                  | 7                | \$0004             | \$0007           | 4 (LONG)             | `header_key` — self pointer                   |
| 8                  | 11               | \$0008             | \$000b           | 4 (LONG)             | `high_seq` — number of data block ptrs stored |
| 12                 | 15               | \$000c             | \$000f           | 4 (LONG)             | `data_size` — unused (= 0)                    |
| 16                 | 19               | \$0010             | \$0013           | 4 (LONG)             | `first_data` — first data block pointer       |
| 20                 | 23               | \$0014             | \$0017           | 4 (LONG)             | `chksum` — same algorithm as rootblock        |
| 24                 | 311              | \$0018             | \$0137           | 288 (72 LONG)        | `data_blocks` — file data block pointers      |
| 312                | 315              | \$0138             | \$013b           | 4 (LONG)             | `UNUSED1` — set to 0                          |
| 316                | 317              | \$013c             | \$013d           | 2 (WORD)             | `UID` — user ID                               |
| 318                | 319              | \$013e             | \$013f           | 2 (WORD)             | `GID` — group ID                              |
| 320                | 323              | \$0140             | \$0143           | 4 (LONG)             | `protect` — protection flags                  |
| 324                | 327              | \$0144             | \$0147           | 4 (LONG)             | `byte_size` — file size in bytes              |
| 328                | 328              | \$0148             | \$0148           | 1 (BYTE)             | `comm_len` — file comment length              |
| 329                | 407              | \$0149             | \$0197           | 79 (BYTE)            | `comment` — comment text                      |
| 408                | 419              | \$0198             | \$01a3           | 12 (BYTE)            | `UNUSED2` — set to 0                          |
| 420                | 423              | \$01a4             | \$01a7           | 4 (LONG)             | `days` — last change date                     |
| 424                | 427              | \$01a8             | \$01ab           | 4 (LONG)             | `mins` — last change time                     |
| 428                | 431              | \$01ac             | \$01af           | 4 (LONG)             | `ticks` — last change ticks                   |
| 432                | 432              | \$01b0             | \$01b0           | 1 (BYTE)             | `name_len` — filename length                  |
| 433                | 462              | \$01b1             | \$01ce           | 30 (BYTE)            | `filename` — filename text                    |
| 463                | 463              | \$01cf             | \$01cf           | 1 (BYTE)             | `UNUSED3` — set to 0                          |
| 464                | 467              | \$01d0             | \$01d3           | 4 (LONG)             | `UNUSED4` — set to 0                          |
| 468                | 471              | \$01d4             | \$01d7           | 4 (LONG)             | `real_entry` — unused (= 0)                   |
| 472                | 475              | \$01d8             | \$01db           | 4 (LONG)             | `next_link` — FFS hardlinks list              |
| 476                | 495              | \$01dc             | \$01ef           | 20 (5 LONG)          | `UNUSED5` — set to 0                          |
| 496                | 499              | \$01f0             | \$01f3           | 4 (LONG)             | `hash_chain` — next entry with same hash      |
| 500                | 503              | \$01f4             | \$01f7           | 4 (LONG)             | `parent` — parent directory                   |
| 504                | 507              | \$01f8             | \$01fb           | 4 (LONG)             | `extension` — first file extension block      |
| 508                | 511              | \$01fc             | \$01ff           | 4 (LONG)             | `sec_type` — secondary type = ST\_FILE (-3)   |
*/

/*
DataBlockOFS
| Start offset (dec) | End offset (dec) | Start offset (hex) | End offset (hex) | Length (bytes, type)              | Description                          |
| ------------------ | ---------------- | ------------------ | ---------------- | --------------------------------- | ------------------------------------ |
| 0                  | 3                | \$0                | \$3              | 4 (long)                          | Primary type: T\_DATA (value 8)      |
| 4                  | 7                | \$4                | \$7              | 4 (long)                          | Pointer to file header block         |
| 8                  | 11               | \$8                | \$b              | 4 (long)                          | File data block number (first is #1) |
| 12                 | 15               | \$c                | \$f              | 4 (long)                          | Data size ≤ (SECTOR\_SIZE − 24)      |
| 16                 | 19               | \$10               | \$13             | 4 (long)                          | Next data block pointer (0 for last) |
| 20                 | 23               | \$14               | \$17             | 4 (long)                          | Rootblock checksum algorithm         |
| 24                 | 511              | \$18               | \$1ff            | (SECTOR\_SIZE − 24) (uint8\_t\[]) | File data payload                    |
*/

/*
BitmapAllocationBlock
| Start offset (dec) | End offset (dec) | Start offset (hex) | End offset (hex) | Length (bytes, type)         | Description                                   |
| ------------------ | ---------------- | ------------------ | ---------------- | ---------------------------- | --------------------------------------------- |
| 0                  | 3                | \$0                | \$3              | 4 (long)                     | Checksum (normal algorithm)                   |
| 4                  | 511              | \$4                | \$1ff            | (SECTOR\_SIZE − 4) (long\[]) | Bitmap map array, length = (SECTOR\_SIZE/4)−1 |
*/

/*
HardLink
| Start offset (dec) | End offset (dec) | Start offset (hex) | End offset (hex) | Length (bytes, type) | Description                                    |
| ------------------ | ---------------- | ------------------ | ---------------- | -------------------- | ---------------------------------------------- |
| 0                  | 3                | \$0                | \$3              | 4 (long)             | type = T\_HEADER (2)                           |
| 4                  | 7                | \$4                | \$7              | 4 (long)             | header\_key (self pointer)                     |
| 8                  | 19               | \$8                | \$13             | 12 (long\[3])        | UNUSED1 (== 0)                                 |
| 20                 | 23               | \$14               | \$17             | 4 (long)             | chksum                                         |
| 24                 | 319              | \$18               | \$13F            | 296 (long\[74])      | UNUSED2 (== 0)                                 |
| 320                | 323              | \$140              | \$143            | 4 (long)             | protect                                        |
| 324                | 327              | \$144              | \$147            | 4 (long)             | UNUSED3                                        |
| 328                | 328              | \$148              | \$148            | 1 (byte)             | comm\_len                                      |
| 329                | 407              | \$149              | \$197            | 79 (char\[79])       | comment                                        |
| 408                | 419              | \$198              | \$1A3            | 12 (char\[12])       | UNUSED4                                        |
| 420                | 423              | \$1A4              | \$1A7            | 4 (long)             | days                                           |
| 424                | 427              | \$1A8              | \$1AB            | 4 (long)             | mins                                           |
| 428                | 431              | \$1AC              | \$1AF            | 4 (long)             | ticks                                          |
| 432                | 432              | \$1B0              | \$1B0            | 1 (byte)             | name\_len                                      |
| 433                | 463              | \$1B1              | \$1CF            | 31 + 1 (char\[30+1]) | name                                           |
| 464                | 467              | \$1D0              | \$1D3            | 4 (long)             | UNUSED5                                        |
| 468                | 471              | \$1D4              | \$1D7            | 4 (long)             | real\_entry                                    |
| 472                | 475              | \$1D8              | \$1DB            | 4 (long)             | next\_link                                     |
| 476                | 495              | \$1DC              | \$1F7            | 20 (long\[5])        | UNUSED6                                        |
| 496                | 499              | \$1F8              | \$1FB            | 4 (long)             | hash\_chain                                    |
| 500                | 503              | \$1FC              | \$1FF            | 4 (long)             | parent                                         |
| 504                | 507              | \$200              | \$203            | 4 (long)             | UNUSED7                                        |
| 508                | 511              | \$204              | \$207            | 4 (long)             | sec\_type (ST\_LINKFILE = -4, ST\_LINKDIR = 4) |

*/

/*
SoftLink
| Start offset (dec) | End offset (dec) | Start offset (hex) | End offset (hex) | Length (bytes, type) | Description                                   |
| ------------------ | ---------------- | ------------------ | ---------------- | -------------------- | --------------------------------------------- |
| 0                  | 3                | \$0                | \$3              | 4 (long)             | block primary type = T\_HEADER (value 2)      |
| 4                  | 7                | \$4                | \$7              | 4 (long)             | header\_key (self pointer)                    |
| 8                  | 19               | \$8                | \$13             | 12 (long\[3])        | UNUSED1 (== 0)                                |
| 20                 | 23               | \$14               | \$17             | 4 (long)             | chksum (normal checksum algorithm)            |
| 24                 | 310              | \$18               | \$136            | 287 (char\[287])     | symbolic\_name (path to referenced object)    |
| 311                | 322              | \$137              | \$142            | 12 (long\[3])        | UNUSED2 (== 0)                                |
| 323                | 326              | \$143              | \$146            | 4 (long)             | protect (protection flags)                    |
| 327                | 327              | \$147              | \$147            | 1 (byte)             | comm\_len (comment length)                    |
| 328                | 406              | \$148              | \$18E            | 79 (char\[79])       | comment (max. 79 chars)                       |
| 407                | 418              | \$18F              | \$19A            | 12 (char\[12])       | UNUSED3 (set to 0)                            |
| 419                | 422              | \$19B              | \$19E            | 4 (long)             | days (last access date)                       |
| 423                | 426              | \$19F              | \$1A2            | 4 (long)             | mins (last access time)                       |
| 427                | 430              | \$1A3              | \$1A6            | 4 (long)             | ticks (1/50s of a second)                     |
| 431                | 431              | \$1A7              | \$1A7            | 1 (byte)             | name\_len (soft link name length)             |
| 432                | 463              | \$1A8              | \$1C0            | 32 (char\[31+1])     | slname (soft link name, max. 30 chars + null) |
| 464                | 495              | \$1C1              | \$1DF            | 32 (long\[8])        | UNUSED4 (set to 0)                            |
| 496                | 499              | \$1E0              | \$1E3            | 4 (long)             | hash\_chain (next entry ptr with same hash)   |
| 500                | 503              | \$1E4              | \$1E7            | 4 (long)             | parent (parent directory)                     |
| 504                | 507              | \$1E8              | \$1EB            | 4 (long)             | UNUSED5 (set to 0)                            |
| 508                | 511              | \$1EC              | \$1EF            | 4 (long)             | sec\_type (ST\_SOFTLINK = 3)                  |
*/

/*
Directory Cache Block
| Start offset (dec) | End offset (dec) | Start offset (hex) | End offset (hex) | Length (bytes, type) | Description                                  |
| ------------------ | ---------------- | ------------------ | ---------------- | -------------------- | -------------------------------------------- |
| 0                  | 3                | \$0                | \$3              | 4 (long)             | type = DIRCACHE (0x21)                       |
| 4                  | 7                | \$4                | \$7              | 4 (long)             | header\_key (self pointer)                   |
| 8                  | 11               | \$8                | \$B              | 4 (long)             | parent directory                             |
| 12                 | 15               | \$C                | \$F              | 4 (long)             | records\_nb (number of entries)              |
| 16                 | 19               | \$10               | \$13             | 4 (long)             | next\_dirc (next directory cache)            |
| 20                 | 23               | \$14               | \$17             | 4 (long)             | chksum (normal checksum)                     |
| 24                 | 27               | \$18               | \$1B             | 4 (long)             | records pointer (DirectoryCacheBlockEntry\*) |
*/