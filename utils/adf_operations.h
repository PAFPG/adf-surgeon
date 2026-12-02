// adf_operations.h

#ifndef ADF_OPERATIONS_H
#define ADF_OPERATIONS_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "entities/directory_entry.h"
#include "entities/vector.h"
#include "entities/mem_buffer.h"
#include "entities/orphan_entry.h"
#include "ipf.h"
#include "search_pattern.h"
#include "utils-file.h"

// JSR termination sequence
#define JSR_OPCODE 0x4EAE
#define JSR_PARAM 0xFE38

// Struct representing an ADF file
typedef struct ADF_File
{
    uint8_t*  original_data;            // Pointer to the data containing all sectors - original
    uint8_t*  data;                     // Pointer to the data containing all sectors - working
    size_t    num_sectors;              // Number of sectors
    size_t    original_num_sectors;     // Number of sectors before alignment
    size_t    filesize;                 // ADF file size
    char*     filename;                 // File name associated with the ADF
    char*     original_file_extension;  // Original file extension (e.g., .adf, .dms)
    uint32_t* bitmap_block;
    uint32_t  bitmap_sector;
    int       rootblock_sector;
    int       is_ffs;
    int       is_dirc;
    int       is_lnfs;
    int       is_intl;
    int       is_nodos;
    int       is_bootable;
    int       is_hd;
    int       is_extended;
    int       is_underdump;
    int       is_overdump;
    int       is_read_only;  // Indicates if the ADF file is read-only
    int       is_converted;  // Indicates if the ADF file is converted from other image(e.g. dms or adz)
} ADF_File;

typedef struct
{
    uint8_t cylinder;
    uint8_t track;
} Track_Identifier;

typedef struct
{
    int show_sectors;
    int show_header;
    int show_first_data;
    int show_parent;
    int show_chain;
    int show_crc;
    int show_id;
    int show_entropy;
    int show_date;
    int show_flags;
    int show_version;
    int show_comment;
    int show_deleted;
    int show_orphans;
    int show_path;
    int show_integrity;
    /* Keep the comment column even when every comment is empty; set when the
     * caller asked for it explicitly rather than via a catch-all like --all. */
    int keep_empty_comment;
} DirFlags;

typedef struct
{
    int show_ranges;
    int show_disk_info;
    int show_only_orphans;
    int show_only_deleted;
    int show_deleted_parents;
    int hide_empty_sections;
} PrintDirOptions;

typedef struct
{
    int size_diff;
    int crc_diff;
    int flags_diff;
    int date_diff;
    int comment_diff;
    int entries_diff;
} DirDiff;

typedef struct
{
    bool only_bad;
    bool skip_ok;
    bool skip_empty;
    bool skip_checksumless;
    bool skip_used;
    bool skip_free;
    bool only_unrecognized;
    bool skip_unrecognized;
    bool skip_zero;
    bool include_deleted_entries;
    bool show_tracks;
    int  block_type;
    bool internal_only;  // Only for internal use
} BlockIntegrityParams;

#define ADF_BLOCK_NAME_LENGTH 64

typedef struct
{
    uint32_t sector;
    int      sector_type;
    int      has_checksum;
    int      checksum_valid;
    uint32_t stored_checksum;
    uint32_t calculated_checksum;
    int      is_free;
    int      has_bam_status;
    int      has_entry;
    int      entry_is_deleted;
    size_t   pattern_length;
    char     category_name[ADF_BLOCK_NAME_LENGTH];
    char     pattern[SECTOR_SIZE + 1];
    char     entry_name[MAX_PATH_LENGTH + 1];
    char     referenced_by[MAX_PATH_LENGTH + 1];
} AdfListBlock;

typedef struct
{
    char label[MAX_NAME_LENGTH + 3];
    char old_label[MAX_NAME_LENGTH + 3];
} DiskLabels;

typedef struct
{
    size_t        displayed_count;
    size_t        bad_sectors;
    AdfListBlock* blocks;
    size_t        blocks_size;
    size_t        blocks_capacity;
    int           allocation_failed;
} ReturnListBlocks;

// Structure to store extracted block data
typedef struct
{
    uint32_t block_size;
    uint32_t disk_offset;
    uint32_t data_address;
} BootblockMemBlock;
void BootblockMemBlock_print(const void* a);

int  is_directory(const DirectoryEntry* entry);
int  compare_filenames(const void* a, const void* b);
void free_vector(void* value);
bool add_unique_track_dt(struct_vector_t* unique_tracks, uint8_t cylinder, uint8_t track);
int  is_extended_adf(uint8_t* data);

// Function prototypes
void adf_free(ADF_File* adf);
void adf_restore(const ADF_File* adf);

ADF_File* adf_read(const char* filename);
bool      is_file_extension_handled_by_image_read(const char* extension);
ADF_File* image_read(const char* path);
void      adf_align_data(ADF_File* adf);
void      adf_fill_fields(ADF_File* adf, const char* filename, size_t file_size, int is_aligned, int quiet);
int       adf_write_image(const ADF_File* adf, int force);
int       adf_write(const ADF_File* adf);
int       adf_write_extracted_image(const ADF_File* adf);
int       adf_force_write(const ADF_File* adf);
ADF_File* adf_create_from_buffer(mem_buffer_t source, char* filename);

int adf_copy_sectors(const ADF_File* source_adf, ADF_File* dest_adf, vector_t* source_sectors);

void adf_wipe_sector(const ADF_File* adf, const uint32_t sector);
void adf_wipe_sectors_dt(const ADF_File* adf, vector_t* sectors);

DiskLabels adf_get_disk_labels(const ADF_File* adf, int apply_quotes);
void       adf_set_label(const ADF_File* adf, char* label);
int        adf_set_root_metadata(ADF_File* adf, const char* label, const AmigaTime* timestamp);

void adf_write_data_to_sectors(FILE* file, ADF_File* adf, uint32_t start_sector);
int adf_read_data_from_sectors(const ADF_File* adf, char* output_file, vector_t* sectors);

size_t adf_compare(const ADF_File* adf1, const ADF_File* adf2, int show_details, int only_diff);
size_t adf_compare_sectors(const ADF_File* adf1, const ADF_File* adf2, vector_t* sectors_to_compare, vector_t* sectors_to_compare_2,
                           uint32_t num_sectors, int show_details, int only_diff, int block_type);

size_t adf_find_duplicated_tracks(const ADF_File* adf, const bool skip_empty);
size_t adf_find_duplicated_sectors(const ADF_File* adf, const bool skip_empty);

// core
bool   adf_search_sector(const uint8_t* sector_data, const uint8_t* search_data, const size_t search_size, const bool starts_with);
int    adf_search_sector_with_offset(const uint8_t* sector_data, const uint8_t* search_data, const size_t search_size);
bool   adf_search_buffer(const mem_buffer_t* buffer, const uint8_t* search_data, const size_t search_size);
int    adf_search_buffer_offset(const mem_buffer_t* buffer, const uint8_t* search_data, const size_t search_size);
size_t adf_search_and_wipe(const ADF_File* adf, uint8_t* search_data, size_t search_data_length, const bool starts_with);
int    adf_fill_sectors(const ADF_File* adf, vector_t* sectors, const char* fill_data, size_t fill_data_length);

int    adf_is_bad_sector(const uint8_t* sector_data);
size_t adf_list_bad_sectors_dt(const ADF_File* adf, const bool show_tracks);
int    adf_fix_bad_sectors(const ADF_File* adf1, const ADF_File* adf2);

ADF_File* adf_create(const char* filename, const bool create_hd);
ADF_File* adf_create_shell(const char* filename);

void adf_show_bam(const ADF_File* adf);
int  adf_find_bam_sector(const ADF_File* adf, int quiet);
void adf_set_bam_dt(const ADF_File* adf, vector_t* sectors, const bool set);
void adf_set_bam_buffer_dt(uint32_t* bam_buffer, vector_t* sectors, const bool set);
int  adf_rebuild_bam(const ADF_File* adf);

size_t adf_print_bam_sectors(const ADF_File* adf, vector_t* sectors);
bool   adf_is_block_free_in_bitmap(uint32_t* bitmap_block, uint32_t block_num);

uint32_t adf_normal_sum(const uint8_t* const buf, const int offset, const int bufLen);
uint32_t adf_bitmap_sum(const uint8_t* const buf);
uint32_t adf_bootblock_sum(const uint8_t* const buf);

void sector_to_cylinder_track(int sector, int* cylinder, int* track);
void total_track_to_cylinder_track(int total_track, int* cylinder, int* track);
void logical_sector_to_chs(int sector, int* cylinder, int* head, int* chs_sector);
void adf_display_offset(vector_t* sector_numbers, const char* format, uint32_t offset_in_sector);
void offset_to_logical_sector(int offset, int* sector, int* offset_in_sector);

int  is_track_empty(uint8_t* track_data);
int  is_sector_empty(uint8_t* sector_data);
int  is_sector_zero(uint8_t* sector_data);
int  is_sector_dos_formatted_general(uint8_t* sector_data);
int  is_sector_xcopy_formatted(uint8_t* sector_data);
int  is_sector_filled_with(uint8_t* sector_data, uint8_t* fill, const uint8_t size, const uint8_t every);
int  does_sector_starts_with(const uint8_t* sector_data, const char* needle);
bool adf_is_sector_empty_by_type(int sector_type);
int  adf_is_wrong_mfm_decoded_sector(const uint8_t* sector_data);
int  get_bad_sector_type(const ADF_File* adf, uint32_t sector);

int is_sector_type_data(uint8_t* sector_data);
int is_sector_type_header(uint8_t* sector_data);
int is_sector_type_list(uint8_t* sector_data);
int is_sector_type_dir_cache(uint8_t* sector_data);
int is_sector_type_comment(uint8_t* sector_data);
int is_sector_secondary_type_rootblock(uint8_t* sector_data);
int is_sector_secondary_type_dir_header(uint8_t* sector_data);
int is_sector_secondary_type_dir_hardlink(uint8_t* sector_data);
int is_sector_secondary_type_file_hardlink(uint8_t* sector_data);
int is_sector_secondary_type_softlink(uint8_t* sector_data);
int is_sector_secondary_type_file_header(uint8_t* sector_data);
int is_sector_secondary_type_file_extension(uint8_t* sector_data);

void adf_install_bootblock(const ADF_File* adf, const uint8_t* bootblock_data, size_t bootblock_size);

void create_backup_copy(const ADF_File* adf);

ReturnListBlocks adf_list_blocks(
    const ADF_File*       adf,
    BlockIntegrityParams* params,
    vector_t*             sectors);
void adf_free_list_blocks(ReturnListBlocks* result);
void adf_print_list_blocks(const ReturnListBlocks*     result,
                           const BlockIntegrityParams* params);
bool adf_has_sector_checksum_by_type(int sector_type);
bool adf_is_block_checksum_valid(uint8_t* block, uint8_t checksum_position);

int is_adf_dirty(const ADF_File* adf);

int adf_import_data_from_file(ADF_File* adf, FILE* file, uint32_t sector_number);

int  adf_fix_checksum(ADF_File* adf, vector_t* sectors);
void adf_fix_bootblock_checksum(uint8_t* bootblock);
void adf_fix_bitmap_checksum(uint32_t* bitmap_block);
void adf_fix_block_checksum(uint8_t* block, uint8_t checksum_position);

void adf_write_buffer_to_sector(ADF_File* adf, uint32_t sector_number, size_t offset, const char* buffer, const size_t buffer_length);

int find_repeating_string_pattern_in_sector(uint8_t* sector, char* result);
int adf_categorize_sector(const ADF_File* adf, uint32_t sector_num);
int adf_categorize_sector_nondos(const ADF_File* adf, uint32_t sector_num);
int adf_categorize_sector_base(const ADF_File* adf, uint32_t sector_num, DirectoryEntries* entries, int recognize_nondos);
int adf_categorize_sector_nondos_entries(const ADF_File* adf, uint32_t sector_num, DirectoryEntries* entries);

int  adf_fix_file(ADF_File* adf, char* amiga_file, FILE* file);
void get_string_with_length(char* data, size_t length, uint8_t max_length, char* string);
void get_string_artifact(char* data, size_t length, uint8_t max_length, char* string);

int adf_get_rootblock_sector(const ADF_File* adf, int quiet);
int adf_get_bam_sector(const ADF_File* adf, const uint32_t rootblock_sector, int quiet);

int adf_is_sector_num_valid(const ADF_File* adf, uint32_t sector, uint32_t min_sector);
int adf_is_sector_num_valid_gen(const ADF_File* adf, uint32_t sector, uint32_t min_sector, int quiet);
int adf_is_sector_num_valid_quiet(const ADF_File* adf, uint32_t sector, uint32_t min_sector);

int adf_is_sector_offset_valid(uint32_t offset);
int adf_is_seq_num_valid(const ADF_File* adf, uint32_t seq_num);
int adf_is_ofs_data_block_size_valid(const ADF_File* adf, uint32_t data_size);
int adf_is_next_data_sector_valid(const ADF_File* adf, uint32_t next);
int adf_is_data_size_valid(const ADF_File* adf, uint32_t size);
int adf_is_byte_size_valid(const ADF_File* adf, uint32_t byte_size);

uint32_t read_sector_long(const ADF_File* adf, uint32_t sector, uint32_t offset);
int      adf_find_file_header_block(const ADF_File* adf, char* name);
int      adf_find_file_or_dir_header_block(const ADF_File* adf, char* name);
int      adf_find_deleted_file_or_dir_header_block(const ADF_File* adf, char* name);
int      adf_get_dir(const ADF_File* adf, char* search_filename_pattern, DirectoryEntries* entries, FileOrphans* orphans, SectorOrphans* orphan_sectors, DirFlags* dir_flags);
void     adf_print_dir(const ADF_File* adf, char* search_filename_pattern, DirFlags* dir_flags, PrintDirOptions* dir_options);
void     adf_print_dir_with_matcher(const ADF_File* adf, const SearchPattern* path_matcher, DirFlags* dir_flags, PrintDirOptions* dir_options);
// int adf_extract_file_with_buffer(const ADF_File* adf, char* output_file_path, char* amiga_file_path, int use_seq, int file_header, int start_data_block);
int  adf_get_dir_light(const ADF_File* adf, char* search_filename_pattern, DirectoryEntries* entries, DirFlags* dir_flags);
void adf_print_dir_light(const ADF_File* adf, char* search_filename_pattern, DirFlags* dir_flags, PrintDirOptions* dir_options);
void adf_print_dir_light_with_matcher(const ADF_File* adf, const SearchPattern* path_matcher, DirFlags* dir_flags, PrintDirOptions* dir_options);
// char* resolve_file_path(const ADF_File* adf, uint32_t file_sector);
void get_full_path(const ADF_File* adf, uint32_t sector, char* path);
void get_parent_dir_path(const ADF_File* adf, uint32_t sector, char* path, int just_dirs);

// int adf_is_ffs(const ADF_File* adf);
int     adf_wipe_by_header_key(const ADF_File* adf, uint32_t sector);
uint8_t adf_hash_name(char* name, int use_intl);

uint8_t adf_intl_toupper(const uint8_t c);
uint8_t adf_toupper(const uint8_t c);
void    str_to_upper(const char* const input, char* const output, size_t length, int intl);

int  adf_wipe_deleted(const ADF_File* adf);
void adf_collect_header_keys_dt(const ADF_File* adf, vector_t* headers_list);
bool adf_is_header_key_deleted(const ADF_File* adf, vector_t* all_headers, uint32_t header_key);
void collect_non_zero_hashes_dt(const ADF_File* adf, uint32_t sector, vector_t* header_keys);
void process_hash_chain_dt(const ADF_File* adf, uint32_t next_hash, vector_t* all_headers);
void process_hash_table_dt(const ADF_File* adf, uint32_t* ht, vector_t* all_headers, uint32_t ht_sector);

void adf_collect_data_blocks_keys(const ADF_File* adf, uint32_t sector, vector_t* data_blocks, vector_t* file_ext_blocks);
int  adf_save_orphan_buffer(const ADF_File* adf, FileOrphan* orphan, uint8_t* buffer, char* output_dir);
int  adf_extract_orphans(const ADF_File* adf, char* output_dir);
int  adf_wipe_orphans(const ADF_File* adf);

int  adf_clone_dates(const ADF_File* source_adf, const ADF_File* dest_adf);
int  adf_fix_saddam(const ADF_File* adf);
void decrypt_saddam_sector(const uint8_t* sector_data, uint32_t sector);
int  adf_write_file(ADF_File* adf, char* amiga_file_pattern, FILE* file, const struct LocalFileMetadata* metadata, int file_header, uint32_t parent, vector_t* exclude_sectors, vector_t* prefer_sectors, int force_sectors);

int adf_delete_file(const ADF_File* adf, char* file_path, uint32_t force_header, int wipe);
int adf_undelete_file(const ADF_File* adf, char* file_path, uint32_t preferred_dir_header, int force_header);
int adf_rename_file(const ADF_File* adf, char* file_path, char* new_file_name, uint32_t file_header);
int adf_fix_dates(const ADF_File* adf);

const char* get_sector_category_name(int sector_type);
const char* get_header_secondary_type_name(uint8_t type);

uint32_t get_max_path_length(DirectoryEntries entries[], uint32_t min);
uint32_t get_max_comment_length(DirectoryEntries entries[], uint32_t min);
char*    get_disk_type_string(const ADF_File* adf);

void adf_update_block(const ADF_File* adf, uint32_t sector_number, void* block);
bool adf_is_bootblock_checksum_correct(uint8_t* bootblock);
bool adf_is_bam_checksum_correct(const ADF_File* adf);
int  adf_get_bam_sectors_sum_by_type(const ADF_File* adf, int used);

int replace_hash_in_hashchain(const ADF_File* adf, uint32_t sector, uint32_t header_key, int hash_index_in_ht, uint32_t next_chain);

void adf_get_date(const ADF_File* adf, char* amiga_file_path);
int  adf_set_date(const ADF_File* adf, char* amiga_file_path, char* new_date);
int  adf_set_comment(const ADF_File* adf, char* amiga_file_path, const char* comment);
int  adf_set_protection(const ADF_File* adf, char* amiga_file_path, const char* attributes);
int  adf_set_disk_time(ADF_File* adf, const char* field, const AmigaTime* timestamp);

int adf_get_free_sectors_prefer_distinct(const ADF_File* adf, vector_t* sectors, vector_t* sectors_not_allowed, vector_t* sectors_preferred, uint32_t sectors_needed, int force_sectors);
int adf_get_free_sectors(const ADF_File* adf, vector_t* sectors, uint32_t sectors_needed);

BootblockMemBlock* extract_blocks(uint8_t* buffer, size_t size, size_t* block_count);

void  adf_find_sector_references(const ADF_File* adf, vector_t* sectors);
char* adf_get_entry_name_at_sector_with_entries(DirectoryEntries* entries, uint32_t sector);
char* adf_get_entry_name_at_sector(const ADF_File* adf, uint32_t sector);

int adf_get_data_blocks_from_header_dt(const ADF_File* adf, uint32_t header_sector, vector_t* data_blocks, uint32_t* data_size);
int adf_get_data_blocks_from_ofs_data_blocks_sequence_dt(const ADF_File* adf, uint32_t first_data_block, vector_t* data_blocks);
int adf_extract_file_from_fileheader_to_buffer_dt(const ADF_File* adf, uint32_t file_header_sector, uint8_t** buffer, uint32_t* buffer_length, int fail_on_error, int null_terminate);
int adf_extract_data_sectors_to_buffer_dt(const ADF_File* adf, uint8_t* buffer, vector_t* sectors, uint32_t data_size, uint32_t file_header_sector, int fail_on_error, size_t* bytes_extracted);
int adf_extract_file_with_buffer_dt(const ADF_File* adf, char* output_file_path, char* amiga_file_path, int use_seq, int file_header, int start_data_block);
int adf_extract_file_orphan_to_buffer_dt(const ADF_File* adf, FileOrphan* orphan, uint8_t** buffer);
int adf_extract_data_sectors_using_seq_num_to_buffer_dt(const ADF_File* adf, uint8_t* buffer, uint32_t buffer_size, vector_t* sectors);

int  adf_extract_data_sectors_using_next_data_to_buffer_dt(const ADF_File* adf, uint8_t* buffer, vector_t* sectors, uint32_t* data_size);
void extract_data_blocks_hashes(const ADF_File* adf, uint32_t sector, uint32_t* ht, vector_t* data_blocks, uint32_t high_seq);

void collect_entries_from_hash_table(const ADF_File* adf, uint32_t sector, uint32_t* ht, const SearchPattern* path_matcher, DirectoryEntries* entries, DirFlags* dir_flags);
void collect_entries_from_sector(const ADF_File* adf, uint32_t sector, const SearchPattern* path_matcher, DirectoryEntries* entries, DirFlags* dir_flags);
void collect_entries_from_hash_chain(const ADF_File* adf, uint32_t sector, uint32_t next_hash, const SearchPattern* path_matcher, DirectoryEntries* entries, DirFlags* dir_flags);

int  adf_format(ADF_File* adf, uint8_t fs, bool bootable);
void adf_wipe_disk(const ADF_File* adf);
int  adf_mkdir(ADF_File* adf, char* dirname, uint32_t preferred_sector);
int  adf_mkdir_parents(ADF_File* adf, char* dirname, uint32_t preferred_sector);
int  adf_recreate_wiped_directory(ADF_File* adf, uint32_t directory_sector, uint32_t parent_sector, const char* dirname);

void         extract_blocks_2(uint8_t* buffer, size_t size, struct_vector_t* memblocks);
void         adf_get_bootblock_sectors(const ADF_File* adf, vector_t* sectors);
char*        adf_get_header_name_at_sector(const ADF_File* adf, uint32_t sector);
int          get_file_to_buffer(const ADF_File* adf, char* file_path, uint8_t** buffer, uint32_t* buffer_length);
int          get_file_to_mem_buffer(const ADF_File* adf, char* amiga_file_path, mem_buffer_t* file_buffer);
mem_buffer_t adf_read_file_to_mem_buffer(const ADF_File* adf, char* amiga_file_path);
void         print_buffer_data(mem_buffer_t buffer, int force_as_text, int force_as_hex, int should_trim_whitespace);
bool         has_deleted_entries(DirectoryEntries* entries);

bool has_correct_ofs_data_blocks(ADF_File* adf);

#endif  // ADF_OPERATIONS_H
