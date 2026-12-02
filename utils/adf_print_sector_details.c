#include "common.h"
#include "blocks.h"
#include "color.h"
#include "globals.h"
#include "print.h"
#include "adf_print_sector_details.h"
#include "logs.h"

void adf_display_sector_hex(const ADF_File* adf, vector_t* sectors) {
    for (uint32_t sector_index = 0; sector_index < sectors->size; ++sector_index) {
        uint32_t sector = sectors->data[sector_index];
        size_t   offset = sector * SECTOR_SIZE;

        if (!adf_is_sector_num_valid(adf, sector, 0)) {
            return;
        }

        // Print sector header
        if (show_messages) {
            printf("\nSector %s%u%s/%s%04zu%s, offset: byte %zu, hex $%zx\n\n", C_SEC, sector, C_DEF, C_SEC, adf->num_sectors - 1, C_RST, offset, offset);
        }

        print_buffer_as_hex(&adf->data[offset], SECTOR_SIZE, offset);
    }
}

void print_and_compare_hex_line(uint8_t* buffer, uint8_t* buffer2, size_t buffer_size, uint32_t offset_in_file, uint32_t buffer_offset, int print_offset) {
    int line_diff = 0;
    if (memcmp(&buffer[buffer_offset], &buffer2[buffer_offset], buffer_offset + 16 < buffer_size ? 16 : buffer_size - buffer_offset) != 0) {
        line_diff = 1;
    }

    if (print_offset) {
        printf("%s%05zx:%s ", line_diff ? C_DIFF : C_UN, buffer_offset + offset_in_file, C_RST);  // Print address
    }

    // Print hexadecimal bytes
    for (size_t j = 0; j < 16; ++j) {
        if (buffer_offset + j < buffer_size) {
            uint8_t byte1 = buffer[buffer_offset + j];
            uint8_t byte2 = buffer2[buffer_offset + j];
            printf("%s%02x%s ", byte1 != byte2 ? C_DIFF : C_UN, byte1, C_RST);
        } else {
            printf("   ");  // Print spaces for padding
        }
    }

    printf("%s|%s ", C_LBL, C_RST);

    // Print ASCII representation
    for (size_t j = 0; j < 16; ++j) {
        if (buffer_offset + j < buffer_size) {
            uint8_t byte1 = buffer[buffer_offset + j];
            uint8_t byte2 = buffer2[buffer_offset + j];
            if (byte1 >= 32 && byte1 <= 126) {
                printf("%s%c%s", byte1 != byte2 ? C_DIFF : C_UN, byte1, C_RST);
            } else {
                printf("%s.%s", byte1 != byte2 ? C_DIFF : C_UN, C_RST);  // Print dot for non-printable characters
            }
        } else {
            printf(" ");  // Print space for padding
        }
    }
}

void print_hex_line(uint8_t* buffer, size_t buffer_size, uint32_t buffer_offset_in_adf, uint32_t line_offset, int print_offset) {
    if (print_offset) {
        printf("%s%05x:%s ", C_LBL, buffer_offset_in_adf + line_offset, C_RST);  // Print address
    }

    // Print hexadecimal bytes
    for (size_t j = 0; j < 16; ++j) {
        if (line_offset + j < buffer_size) {
            uint8_t byte = buffer[line_offset + j];
            printf("%02x ", byte);
        } else {
            printf("   ");  // Print spaces for padding
        }
    }

    printf("%s|%s ", C_LBL, C_RST);

    // Print ASCII representation
    for (size_t j = 0; j < 16; ++j) {
        if (line_offset + j < buffer_size) {
            uint8_t byte = buffer[line_offset + j];
            if (byte >= 32 && byte <= 126) {
                printf("%c", byte);
            } else {
                printf(".");  // Print dot for non-printable characters
            }
        } else {
            printf(" ");  // Print space for padding
        }
    }
}

void print_buffer_as_hex(uint8_t* buffer, size_t buffer_size, uint32_t buffer_offset_in_adf) {
    // Print hexadecimal dump
    for (size_t i = 0; i < buffer_size; i += 16) {
        print_hex_line(buffer, buffer_size, buffer_offset_in_adf, i, 1);
        printf("\n");
    }
}

void print_buffers_hex_diff(uint8_t* buffer1, uint8_t* buffer2, size_t buffer_size, uint32_t offset1, uint32_t offset2) {
    // Print hexadecimal dump
    for (size_t i = 0; i < buffer_size; i += 16) {
        print_and_compare_hex_line(buffer1, buffer2, buffer_size, offset1, i, 1);
        printf("%s%s%s", C_LBL, SD_SEPARATOR, C_RST);
        print_and_compare_hex_line(buffer2, buffer1, buffer_size, offset2, i, offset1 != offset2 ? 1 : 0);
        printf("\n");
    }
}

void print_block_hash_table(uint32_t* table, size_t table_size) {
    if (verbose) {
        printf("%s[", C_LBL);
        for (size_t i = 0; i < table_size; i++) {
            if (i > 0) {
                printf("%s,%s ", C_LBL, C_RST);
            }
            printf("%s%zu:%s%s%u%s", C_UN, i, C_RST, table[i] == 0 ? C_UN : C_SEC, swap_uint32_endian(table[i]), C_RST);
        }
        printf("%s]%s\n", C_LBL, C_RST);
    } else {
        printf("%s[", C_LBL);
        for (size_t i = 0; i < table_size; i++) {
            if (i > 0) {
                printf("%s,%s", C_LBL, C_RST);
            }
            printf("%s%d%s", table[i] == 0 ? C_UN : C_SEC, swap_uint32_endian(table[i]), C_RST);
        }
        printf("%s]%s\n", C_LBL, C_RST);
    }
}

void print_bam_diff_line(const ADF_File* adf, const ADF_File* adf2, uint32_t sector1, uint32_t sector2, uint32_t start_sector, uint32_t sectors_count, DirectoryEntries* entries, int first, int show_block_types) {
    uint32_t* bitmap_block1 = (uint32_t*)&adf->data[sector1 * SECTOR_SIZE];
    uint32_t* bitmap_block2 = (uint32_t*)&adf2->data[sector2 * SECTOR_SIZE];

    int same_adf = bitmap_block1 == bitmap_block2;
    for (int item = start_sector; item < start_sector + BAM_BLOCKS_IN_LINE; item++) {
        // Boot blocks (blocks 0 and 1)
        if (item < 2) {
            printf("%s%c%s", C_BAM_b, BAM_SYMBOL_BOOTBLOCK, C_DEF);
            continue;
        }
        if (item % BAM_BLOCKS_IN_LINE != 0 && item % 10 == 0) {
            printf(" ");
        }
        if (item >= sectors_count) {
            printf(" ");
            continue;
        }
        const char* symbol_color = NULL;
        int         symbol;

        if (same_adf) {
            bool is_free = adf_is_block_free_in_bitmap(bitmap_block1, item);
            int  block_type = adf_categorize_sector_nondos_entries(adf, item, entries);
            if (show_block_types) {
                char        block_slug = get_slug_by_block_type(block_type);
                const char* block_color = get_slug_color_by_block_type(block_type);
                symbol = block_type != SECTOR_UNRECOGNIZED ? block_slug : BAM_SYMBOL_FREE;
                symbol_color = is_free ? C_UN : block_color;
            } else {
                if (block_type == SECTOR_IS_ROOTBLOCK) {
                    symbol = BAM_SYMBOL_ROOTBLOCK;
                    symbol_color = C_BAM_R;
                } else if (block_type == SECTOR_IS_BAM) {
                    symbol = BAM_SYMBOL_BAM;
                    symbol_color = C_BAM_B;
                } else {
                    symbol = is_free ? BAM_SYMBOL_FREE : BAM_SYMBOL_USED;
                    symbol_color = is_free ? C_UN : C_GOOD;
                }
            }

        } else {
            bool is_free1 = adf_is_block_free_in_bitmap(bitmap_block1, item);
            bool is_free2 = adf_is_block_free_in_bitmap(bitmap_block2, item);
            int  diff = is_free1 != is_free2;
            int  block_type = adf_categorize_sector_nondos_entries(first == 1 ? adf : adf2, item, entries);

            if (show_block_types) {
                char block_slug = get_slug_by_block_type(block_type);
                symbol = block_type != SECTOR_UNRECOGNIZED ? block_slug : BAM_SYMBOL_FREE;
            } else {
                if (block_type == SECTOR_IS_ROOTBLOCK) {
                    symbol = BAM_SYMBOL_ROOTBLOCK;
                    symbol_color = C_BAM_R;
                } else if (block_type == SECTOR_IS_BAM) {
                    symbol = BAM_SYMBOL_BAM;
                    symbol_color = C_BAM_B;
                } else {
                    bool is_free = first == 1 ? is_free1 : is_free2;
                    symbol = is_free ? BAM_SYMBOL_FREE : BAM_SYMBOL_USED;
                }
            }
            symbol_color = diff ? C_DIFF : C_UN;
        }
        printf("%s%c%s", symbol_color, symbol, C_RST);
    }
}

void print_bam_ruler(int block_num, int diff) {
    if (verbose && block_num % 250 == 0) {
        int max_j = diff == 1 ? 2 : 1;
        printf("%*s%s", 7, " ", C_UN);
        for (int j = 0; j < max_j; j++) {
            if (j > 0) {
                printf("%s", SD_SEPARATOR);
            }

            for (int i = 0; i < BAM_BLOCKS_IN_LINE; i++) {
                if (i > 0 && i % 10 == 0) {
                    printf(" ");
                }
                printf("%d", i % 10);
            }
        }
        printf("%s\n", C_DEF);
    }
}

void print_block_bam_diff(const ADF_File* adf, const ADF_File* adf2, uint32_t sector_1, uint32_t sector_2) {
    DirectoryEntries entries;
    DirectoryEntries_init(&entries);
    DirFlags dir_flags = {
      .show_sectors = 1};

    adf_get_dir_light(adf, NULL, &entries, &dir_flags);

    uint32_t num_sectors = __min(adf->num_sectors, adf2->num_sectors);

    for (int block_num = 0; block_num < num_sectors; block_num += BAM_BLOCKS_IN_LINE) {
        print_bam_ruler(block_num, 1);
        printf("%s%*d:%s ", C_UN, 5, block_num, C_DEF);
        print_bam_diff_line(adf, adf2, sector_1, sector_2, block_num, num_sectors, &entries, 1, 0);
        printf(SD_SEPARATOR);
        print_bam_diff_line(adf, adf2, sector_1, sector_2, block_num, num_sectors, &entries, 0, 0);
        printf("\n");
    }
    DirectoryEntries_free(&entries);
}

void print_bam_rebuild_changes(const ADF_File* before, const ADF_File* after) {
    uint32_t allocation_changes = 0;
    uint32_t unused_changes = 0;
    uint32_t* old_bitmap = (uint32_t*)(before->data + before->bitmap_sector * SECTOR_SIZE);
    uint32_t* new_bitmap = (uint32_t*)(after->data + after->bitmap_sector * SECTOR_SIZE);
    const RootBlock* old_root = (const RootBlock*)(before->data + before->rootblock_sector * SECTOR_SIZE);
    const RootBlock* new_root = (const RootBlock*)(after->data + after->rootblock_sector * SECTOR_SIZE);
    uint32_t capacity = 2 + (SECTOR_SIZE / sizeof(uint32_t) - 1) * 32;

    for (uint32_t sector = 2; sector < capacity; ++sector) {
        if (adf_is_block_free_in_bitmap(old_bitmap, sector) != adf_is_block_free_in_bitmap(new_bitmap, sector)) {
            if (sector < after->num_sectors) allocation_changes++;
            else unused_changes++;
        }
    }
    print_field_label("Allocation changes");
    print_field_number(allocation_changes, 22, C_DEF, SD_NL);
    if (unused_changes) {
        print_field_label("Unused bitmap bits");
        print_field_number(unused_changes, 22, C_DEF, SD_NL);
        log_message(LOG_INFO, "Unused bitmap bits refer to sectors beyond the image; they are not shown in the map.\n");
    }
    print_field_diff_long_hex("BAM checksum", old_bitmap[0], new_bitmap[0], 1);
    print_field_diff_long_hex("Root BAM valid flag", old_root->bm_flag, new_root->bm_flag, 1);
    print_field_diff_long_hex("Root checksum", old_root->chksum, new_root->chksum, 1);
}

void print_block_bam(const ADF_File* adf, uint32_t sector) {
    DirectoryEntries entries;
    DirectoryEntries_init(&entries);
    DirFlags dir_flags = {
      .show_sectors = 1};

    adf_get_dir_light(adf, NULL, &entries, &dir_flags);

    for (int block_num = 0; block_num < adf->num_sectors; block_num += BAM_BLOCKS_IN_LINE) {
        print_bam_ruler(block_num, 0);
        printf("%s%*d:%s ", C_UN, 5, block_num, C_DEF);
        print_bam_diff_line(adf, adf, sector, sector, block_num, adf->num_sectors, &entries, 1, verbose);
        printf("\n");
    }

    vector_t bootblock_sectors;
    vector_init(&bootblock_sectors);
    adf_get_bootblock_sectors(adf, &bootblock_sectors);
    if (bootblock_sectors.size > 0) {
        printf("Bootblock data sectors: ");
        print_ranges(bootblock_sectors.data, bootblock_sectors.size);
        printf("\n");
    }
    vector_cleanup(&bootblock_sectors);

    DirectoryEntries_free(&entries);
}

// DETAILS HEADERS

void print_block_header(uint32_t sector, size_t label_len, size_t field_len, int block_type) {
    print_field_label("Sector");
    print_field_number(sector, field_len, C_SEC, SD_NL);

    print_field_label("Block Type");
    print_field_string(get_sector_category_name(block_type), field_len, C_BLK, SD_NL);
}

void print_block_header_diff(const ADF_File* adf, const ADF_File* adf2, uint32_t sector, uint32_t sector2, size_t label_len, size_t field_len) {
    int sector_type = adf_categorize_sector(adf, sector);
    int sector_type_2 = adf_categorize_sector(adf2, sector2);

    if (adf != adf2) {
        print_field_label("File");
        print_field_string(get_last_path_component(adf->filename), field_len, C_FIL, SD_SEP);
        print_field_string(get_last_path_component(adf2->filename), field_len, C_FIL, SD_NL);
    }

    print_field_label("Sector");
    print_field_number(sector, field_len, C_DEF, SD_SEP);
    print_field_number(sector2, field_len, C_DEF, SD_NL);

    print_field_label("Block Type");
    print_field_string(get_sector_category_name(sector_type), field_len, C_BLK, SD_SEP);
    print_field_string(get_sector_category_name(sector_type_2), field_len, C_BLK, SD_NL);
}

// DETAILS BLOCKS

void print_data_block_details(const ADF_File* adf, uint32_t sector) {
    int           label_len = 22;
    int           field_len = 22;
    DataBlockOFS* b = Block_new_sector_verify(sizeof(DataBlockOFS), adf, sector, SECTOR_IS_OFS_DATA);
    if (b != NULL) {
        print_block_header(sector, label_len, field_len, SECTOR_IS_OFS_DATA);

        // uint32_t type;        // primary type : T_DATA (== 8)
        // uint32_t header_key;  // pointer to file header block
        // uint32_t seq_num;     // file data block number (first is #1)
        // uint32_t data_size;   // data size <= (SECTOR_SIZE-24)
        // uint32_t next_data;   // next data block ptr (0 for last)
        // uint32_t chksum;      // rootblock algorithm
        // uint8_t data[SECTOR_SIZE - 24]; // file data size <= (SECTOR_SIZE-24)

        if (show_verbose_messages) {
            print_field_label("Type");
            print_field_long(b->type, field_len, C_DEF, SD_NL, 1);
        }

        print_field_label("Header Key");
        print_field_long(b->header_key, field_len, C_SEC, SD_NL, 1);

        char* entry_name = adf_get_header_name_at_sector(adf, swap_uint32_endian(b->header_key));
        print_field_label_c("Related Entry Path");
        print_field_string(strlen(entry_name) > 0 ? entry_name : "n/a", field_len, C_FIL, SD_NL);

        print_field_label("Sequence");
        print_field_long(b->seq_num, field_len, C_DEF, SD_NL, 1);

        print_field_label("Data Size");
        print_field_long(b->data_size, field_len, C_DEF, SD_NL, 1);

        print_field_label("Next Data");
        print_field_long(b->next_data, field_len, C_SEC, SD_NL, 1);

        print_field_label("Checksum");
        print_field_long(b->chksum, field_len, C_DEF, SD_NL, 0);

        print_field_label_c("Checksum (calc)");
        uint32_t calculated_checksum = adf_normal_sum((uint8_t*)(&adf->data[sector * SECTOR_SIZE]), CHECKSUM_POSITION_IN_COMMON_BLOCK, SECTOR_SIZE);
        uint32_t calculated_checksum_be = swap_uint32_endian(calculated_checksum);
        print_field_long(calculated_checksum_be, field_len, C_DEF, SD_NL, 0);

        print_field_label_len_nl("Data", label_len);
        print_buffer_as_hex(&adf->data[(sector * SECTOR_SIZE) + 24], OFS_DATA_SIZE, (sector * SECTOR_SIZE) + 24);

        free(b);
    } else {
        log_message(LOG_DEBUG, "Block is not a OFS data block.\n");
    }
}

void print_data_block_ffs_details(const ADF_File* adf, uint32_t sector) {
    int           label_len = 22;
    int           field_len = 22;
    DataBlockFFS* b = Block_new_sector_verify(sizeof(DataBlockFFS), adf, sector, SECTOR_IS_FFS_DATA);
    if (b != NULL) {
        print_block_header(sector, label_len, field_len, SECTOR_IS_FFS_DATA);

        char* entry_name = adf_get_entry_name_at_sector(adf, sector);
        print_field_label_c("Related Entry Path");
        print_field_string(strlen(entry_name) > 0 ? entry_name : "n/a", field_len, C_FIL, SD_NL);

        print_field_label_len_nl("Data", label_len);
        print_buffer_as_hex(&adf->data[sector * SECTOR_SIZE], SECTOR_SIZE, sector * SECTOR_SIZE);

        free(b);
    } else {
        log_message(LOG_DEBUG, "Block is not a FFS data block.\n");
    }
}

void print_raw_sector_details(const ADF_File* adf, uint32_t sector) {
    int   label_len = 22;
    int   field_len = 22;
    void* b = Block_new_sector(SECTOR_SIZE, adf, sector);
    if (b != NULL) {
        print_block_header(sector, label_len, field_len, SECTOR_UNRECOGNIZED);

        print_field_label_len_nl("Data", label_len);
        print_buffer_as_hex(&adf->data[sector * SECTOR_SIZE], SECTOR_SIZE, sector * SECTOR_SIZE);

        free(b);
    }
}

void print_comment_block_details(const ADF_File* adf, uint32_t sector) {
    char comment[MAX_COMMENT_LENGTH + 1] = {0};
    int  label_len = 22;
    int  field_len = 22;

    CommentBlock* b = Block_new_sector_verify(sizeof(CommentBlock), adf, sector, SECTOR_IS_COMMENT_BLOCK);
    if (b != NULL) {
        print_block_header(sector, label_len, field_len, SECTOR_IS_COMMENT_BLOCK);

        if (show_verbose_messages) {
            print_field_label("Primary Type");
            print_field_long(b->type, field_len, C_DEF, SD_NL, 1);
        }

        print_field_label("Header Key");
        print_field_long(b->header_key, field_len, C_SEC, SD_NL, 1);

        print_field_label("Entry Header Key");
        print_field_long(b->entry_header_key, field_len, C_SEC, SD_NL, 1);

        print_field_label("Checksum");
        print_field_long(b->chksum, field_len, C_DEF, SD_NL, 0);

        print_field_label_c("Checksum (calc)");
        uint32_t calculated_checksum = adf_normal_sum((uint8_t*)(&adf->data[sector * SECTOR_SIZE]), CHECKSUM_POSITION_IN_COMMON_BLOCK, SECTOR_SIZE);
        uint32_t calculated_checksum_be = swap_uint32_endian(calculated_checksum);
        print_field_long(calculated_checksum_be, field_len, C_DEF, SD_NL, 0);

        uint8_t comment_length = (uint8_t)b->comment[0];
        if (show_verbose_messages) {
            print_field_label("Comment Length");
            print_field_byte(comment_length, field_len, C_DEF, SD_NL, 1);
        }
        get_string_with_length(b->comment + 1, comment_length, MAX_COMMENT_LENGTH, comment);
        quote_if_space(comment);
        print_field_label("Comment");
        print_field_string(comment, field_len, C_DEF, SD_NL);

        free(b);
    } else {
        log_message(LOG_DEBUG, "Block is not a Comment block.\n");
    }
}

void print_file_header_block_details(const ADF_File* adf, uint32_t sector) {
    char protection[PROTECTION_FLAGS_STRING_LENGTH + 1];
    char filename[MAX_LFN_NAME_LENGTH + 1 + 2] = {0};
    char comment[MAX_COMMENT_LENGTH + 1 + 2] = {0};
    char date[DATE_LENGTH + 1] = {0};
    char hex_bytes[MAX_LFN_NAME_LENGTH * 3 + 1] = {0};
    int  label_len = 22;
    int  field_len = 22;

    FileHeaderBlockN* b = FileHeaderBlock_new(adf, sector);
    if (b != NULL) {
        print_block_header(sector, label_len, field_len, SECTOR_IS_FILE_HEADER);

        // uint32_t type;          // block primary type T_HEADER (==2)
        // uint32_t header_key;    // self pointer (to this block)
        // uint32_t high_seq;      // number of data block ptr stored here
        // uint32_t data_size;     // unused (==0)
        // uint32_t first_data;    // first data block ptr
        // uint32_t chksum;        // same algorithm as rootblock
        // uint32_t data_blocks[HASH_TABLE_SIZE]; // data blk ptr (first at SECTOR_SIZE-204 )
        // uint32_t UNUSED1;       // == 0
        // uint16_t UID;           // UserID
        // uint16_t GID;           // GroupID
        // uint32_t protect;       // protection flags
        // uint32_t byte_size;     // file size in bytes
        // uint8_t comm_len;          // file comment length
        // char comment[79];       // comment (max. 79 chars permitted)
        // char UNUSED2[12];       // set to 0
        // uint32_t days;          // last change date (days since 1 jan 78)
        // uint32_t mins;          // last change time
        // uint32_t ticks;         // in 1/50s of a second
        // uint8_t name_len;       // filename length
        // char filename[MAX_NAME_LENGTH]; // filename (max. 30 chars permitted)
        // char UNUSED3[1];        // set to 0
        // uint32_t UNUSED4;       // set to 0
        // uint32_t real_entry;    // FFS : unused (== 0)
        // uint32_t next_link;     // FFS : hardlinks chained list (first=newest)
        // uint32_t UNUSED5[5];    // set to 0
        // uint32_t hash_chain;    // next entry ptr with same hash
        // uint32_t parent;        // parent directory
        // uint32_t extension;     // pointer to 1st file extension block
        // uint32_t sec_type;      // secondary type : ST_FILE (== -3)

        if (show_verbose_messages) {
            print_field_label("Primary Type");
            print_field_long(b->type, field_len, C_DEF, SD_NL, 1);

            print_field_label("Secondary Type");
            print_field_long(b->sec_type, field_len, C_DEF, SD_NL, 1);
        }

        char* entry_name = adf_get_header_name_at_sector(adf, sector);
        make_name_safe_to_display(entry_name);
        print_field_label_c("Full Path");
        print_field_string(strlen(entry_name) > 0 ? entry_name : "n/a", field_len, C_FIL, SD_NL);

        print_field_label("Header Key");
        print_field_long(b->header_key, field_len, C_SEC, SD_NL, 1);

        print_field_label("High Sequence");
        print_field_long(b->high_seq, field_len, C_DEF, SD_NL, 1);

        if (show_verbose_messages) {
            print_field_label("*Data Size");
            print_field_long(b->data_size, field_len, C_UN, SD_NL, 1);
        }

        print_field_label("First Data");
        print_field_long(b->first_data, field_len, C_SEC, SD_NL, 1);

        print_field_label("Checksum");
        print_field_long(b->chksum, field_len, C_DEF, SD_NL, 0);

        print_field_label_c("Checksum (calc)");
        uint32_t calculated_checksum = adf_normal_sum((uint8_t*)(&adf->data[sector * SECTOR_SIZE]), CHECKSUM_POSITION_IN_COMMON_BLOCK, SECTOR_SIZE);
        uint32_t calculated_checksum_be = swap_uint32_endian(calculated_checksum);
        print_field_long(calculated_checksum_be, field_len, C_DEF, SD_NL, 0);

        print_field_label("Data Blocks");
        print_block_hash_table(b->data_blocks, HASH_TABLE_SIZE);

        protection_flags_to_string(b->protect, protection);
        print_field_label("Protection");
        print_field_string(protection, field_len, C_DEF, SD_NL);

        print_field_label("File Size");
        print_field_long(b->byte_size, field_len, C_SEC, SD_NL, 1);

        if (show_verbose_messages) {
            print_field_label("Comment Length");
            print_field_byte(b->comm_len, field_len, C_DEF, SD_NL, 1);
        }

        get_string_with_length(b->comment, b->comm_len, MAX_COMMENT_LENGTH, comment);
        make_name_safe_to_display(comment);
        print_field_label("Comment");
        print_field_string(comment, field_len, C_DEF, SD_NL);

        if (show_verbose_messages) {
            print_field_label("Comment (hex)");
            get_buffer_hex_bytes((uint8_t*)&b->comment, b->comm_len, hex_bytes, sizeof(hex_bytes), 1, 0);
            print_field_string(hex_bytes, field_len, C_UN, SD_NL);
        }

        datetime_to_string(b->days, b->mins, b->ticks, date);
        print_field_label("Date");
        print_field_string(date, field_len, C_DEF, SD_NL);

        if (show_verbose_messages) {
            print_field_label("File Name Length");
            print_field_byte(b->name_len, field_len, C_DEF, SD_NL, 1);
        }

        get_string_with_length(b->filename, b->name_len, MAX_LFN_NAME_LENGTH, filename);
        make_name_safe_to_display(filename);
        print_field_label("File Name");
        print_field_string(filename, field_len, C_FIL, SD_NL);

        if (show_verbose_messages) {
            print_field_label("Filename (hex)");
            get_buffer_hex_bytes((uint8_t*)&b->filename, b->name_len, hex_bytes, sizeof(hex_bytes), 1, 0);
            print_field_string(hex_bytes, field_len, C_UN, SD_NL);
        }

        print_field_label("Next Hard Link");
        print_field_long(b->next_link, field_len, C_SEC, SD_NL, 1);
        print_field_label("Hash Chain");
        print_field_long(b->hash_chain, field_len, C_SEC, SD_NL, 1);
        print_field_label("Parent");
        print_field_long(b->parent, field_len, C_SEC, SD_NL, 1);
        print_field_label("First Extension");
        print_field_long(b->extension, field_len, C_SEC, SD_NL, 1);

        if (show_verbose_messages) {
            print_field_label("*GID");
            print_field_word(b->GID, field_len, C_UN, SD_NL, 0);
            print_field_label("*UID");
            print_field_word(b->UID, field_len, C_UN, SD_NL, 0);

            if (b->verbose.available) {
                print_field_label("*Unused1");
                print_field_long(b->verbose.unused1, field_len, C_UN, SD_NL, 0);
                print_field_label("*Unused2");
                get_buffer_hex_bytes(b->verbose.unused2, sizeof(b->verbose.unused2), hex_bytes, sizeof(hex_bytes), 1, 0);
                print_field_string(hex_bytes, field_len, C_UN, SD_NL);
                print_field_label("*Unused3");
                get_buffer_hex_bytes(&b->verbose.unused3, sizeof(b->verbose.unused3), hex_bytes, sizeof(hex_bytes), 1, 0);
                print_field_string(hex_bytes, field_len, C_UN, SD_NL);
                print_field_label("*Unused4");
                print_field_long(b->verbose.unused4, field_len, C_UN, SD_NL, 0);
                print_field_label("*Unused5");
                get_buffer_hex_bytes(b->verbose.unused5, sizeof(b->verbose.unused5), hex_bytes, sizeof(hex_bytes), 1, 0);
                print_field_string(hex_bytes, field_len, C_UN, SD_NL);
            }
        }

        free(b);
    } else {
        log_message(LOG_DEBUG, "Block is not a File Header block.\n");
    }
}

void print_file_extension_block_details(const ADF_File* adf, uint32_t sector) {
    int  label_len = 22;
    int  field_len = 22;
    char hex_bytes[46 * 3 + 1] = {0};

    FileExtensionBlock* b = Block_new_sector_verify(sizeof(FileExtensionBlock), adf, sector, SECTOR_IS_FILE_EXTENSION_BLOCK);
    if (b != NULL) {
        print_block_header(sector, label_len, field_len, SECTOR_IS_FILE_EXTENSION_BLOCK);

        // uint32_t type;               // primary type : T_LIST (== 16)
        // uint32_t header_key;         // self pointer
        // uint32_t high_seq;           // number of data blk ptr stored
        // uint32_t UNUSED1;            // unused (== 0)
        // uint32_t UNUSED2;            // unused (== 0)
        // uint32_t chksum;             // rootblock algorithm
        // uint32_t data_blocks[HASH_TABLE_SIZE]; // data blk ptr (first at SECTOR_SIZE-204)
        // uint32_t info[46];           // unused (== 0)
        // uint32_t UNUSED3;            // unused (== 0)
        // uint32_t parent;             // file header block
        // uint32_t extension;          // next file header extension block, 0 for the last
        // uint32_t sec_type;           // secondary type : ST_FILE (== -3)

        if (show_verbose_messages) {
            print_field_label("Primary Type");
            print_field_long(b->type, field_len, C_DEF, SD_NL, 1);

            print_field_label("Secondary Type");
            print_field_long(b->sec_type, field_len, C_DEF, SD_NL, 1);
        }

        char* entry_name = adf_get_header_name_at_sector(adf, swap_uint32_endian(b->parent));
        print_field_label_c("Related Entry");
        print_field_string(strlen(entry_name) > 0 ? entry_name : "n/a", field_len, C_FIL, SD_NL);

        print_field_label("Header Key");
        print_field_long(b->header_key, field_len, C_SEC, SD_NL, 1);

        print_field_label("High Sequence");
        print_field_long(b->high_seq, field_len, C_DEF, SD_NL, 1);

        print_field_label("Checksum");
        print_field_long(b->chksum, field_len, C_DEF, SD_NL, 0);

        print_field_label_c("Checksum (calc)");
        uint32_t calculated_checksum = adf_normal_sum((uint8_t*)(&adf->data[sector * SECTOR_SIZE]), CHECKSUM_POSITION_IN_COMMON_BLOCK, SECTOR_SIZE);
        uint32_t calculated_checksum_be = swap_uint32_endian(calculated_checksum);
        print_field_long(calculated_checksum_be, field_len, C_DEF, SD_NL, 0);

        print_field_label("Data Blocks");
        print_block_hash_table(b->data_blocks, HASH_TABLE_SIZE);

        print_field_label("Parent");
        print_field_long(b->parent, field_len, C_SEC, SD_NL, 1);

        print_field_label("Next Extension");
        print_field_long(b->extension, field_len, C_SEC, SD_NL, 1);

        if (show_verbose_messages) {
            print_field_label("*Info");
            get_buffer_hex_bytes((uint8_t*)&b->info, 46, hex_bytes, sizeof(hex_bytes), 1, 0);
            print_field_string(hex_bytes, field_len, C_UN, SD_NL);

            print_field_label("*Unused1");
            print_field_long(b->UNUSED1, field_len, C_UN, SD_NL, 0);

            print_field_label("*Unused2");
            print_field_long(b->UNUSED2, field_len, C_UN, SD_NL, 0);

            print_field_label("*Unused3");
            print_field_long(b->UNUSED3, field_len, C_UN, SD_NL, 0);
        }

        free(b);
    } else {
        log_message(LOG_DEBUG, "Block is not a File Header block.\n");
    }
}

void print_dir_header_block_details(const ADF_File* adf, uint32_t sector) {
    char protection[PROTECTION_FLAGS_STRING_LENGTH + 1];
    char dirname[MAX_LFN_NAME_LENGTH + 1 + 2] = {0};
    char comment[MAX_COMMENT_LENGTH + 1 + 2] = {0};
    char date[DATE_LENGTH + 1] = {0};
    char hex_bytes[MAX_LFN_NAME_LENGTH * 3 + 1] = {0};
    int  label_len = 22;
    int  field_len = 22;

    DirectoryHeaderBlockN* b = DirectoryHeaderBlock_new(adf, sector);
    if (b != NULL) {
        print_block_header(sector, label_len, field_len, SECTOR_IS_DIR_HEADER);

        // uint32_t type;              // block primary type = T_HEADER (value 2)
        // uint32_t header_key;        // self pointer
        // uint32_t UNUSED1[3];        // unused (== 0)
        // uint32_t chksum;            // normal checksum algorithm
        // uint32_t ht[HASH_TABLE_SIZE]; // hash table (entry block number)
        // uint32_t UNUSED2[2];        // unused (== 0)
        // uint32_t protect;           // protection flags
        // uint32_t UNUSED3;           // unused (== 0)
        // uint8_t comm_len;           // directory comment length
        // char comment[MAX_COMMENT_LENGTH+1];           // comment (max. 79 chars permitted)
        // char UNUSED4[91-(MAX_COMMENT_LENGTH+1)];            // set to 0
        // uint32_t days;              // last access date (days since 1 jan 78)
        // uint32_t mins;              // last access time
        // uint32_t ticks;             // in 1/50s of a seconds
        // uint8_t name_len;           // directory name length
        // char dirname[MAX_NAME_LENGTH+1];           // directory name (max. 30 chars permitted)
        // uint32_t UNUSED5[2];        // set to 0
        // uint32_t next_link;         // FFS : hardlinks chained list (first=newest)
        // uint32_t UNUSED6[5];        // set to 0
        // uint32_t hash_chain;        // next entry ptr with same hash
        // uint32_t parent;            // parent directory
        // uint32_t extension;         // FFS : first directory cache block
        // uint32_t sec_type;          // secondary type : ST_USERDIR (== 2)

        if (show_verbose_messages) {
            print_field_label("Primary Type");
            print_field_long(b->type, field_len, C_DEF, SD_NL, 1);
        }

        print_field_label("Checksum");
        print_field_long(b->chksum, field_len, C_DEF, SD_NL, 0);

        print_field_label_c("Checksum (calc)");
        uint32_t calculated_checksum = adf_normal_sum((uint8_t*)(&adf->data[sector * SECTOR_SIZE]), CHECKSUM_POSITION_IN_COMMON_BLOCK, SECTOR_SIZE);
        uint32_t calculated_checksum_be = swap_uint32_endian(calculated_checksum);
        print_field_long(calculated_checksum_be, field_len, C_DEF, SD_NL, 0);

        print_field_label("Hash Table");
        print_block_hash_table(b->ht, HASH_TABLE_SIZE);

        protection_flags_to_string(b->protect, protection);
        print_field_label("Protection");
        print_field_string(protection, field_len, C_DEF, SD_NL);

        if (show_verbose_messages) {
            print_field_label("Comment Length");
            print_field_byte(b->comm_len, field_len, C_DEF, SD_NL, 1);
        }

        get_string_with_length(b->comment, b->comm_len, MAX_COMMENT_LENGTH, comment);
        make_name_safe_to_display(comment);
        print_field_label("Comment");
        print_field_string(comment, field_len, C_DEF, SD_NL);

        datetime_to_string(b->days, b->mins, b->ticks, date);
        print_field_label("Last Access Time");
        print_field_string(date, field_len, C_DEF, SD_NL);

        if (show_verbose_messages) {
            print_field_label("Dir Name Length");
            print_field_byte(b->name_len, field_len, C_DEF, SD_NL, 1);
        }

        get_string_with_length(b->dirname, b->name_len, MAX_LFN_NAME_LENGTH, dirname);
        make_name_safe_to_display(dirname);
        print_field_label("Dir Name");
        print_field_string(dirname, field_len, C_FIL, SD_NL);

        if (show_verbose_messages) {
            print_field_label("Dir Name (hex)");
            get_buffer_hex_bytes((uint8_t*)&b->dirname, b->name_len, hex_bytes, sizeof(hex_bytes), 1, 0);
            print_field_string(hex_bytes, field_len, C_UN, SD_NL);
        }

        char* entry_name = adf_get_header_name_at_sector(adf, sector);
        make_name_safe_to_display(entry_name);
        print_field_label_c("Full Path");
        print_field_string(strlen(entry_name) > 0 ? entry_name : "n/a", field_len, C_FIL, SD_NL);

        print_field_label("Next Hard Link");
        print_field_long(b->next_link, field_len, C_SEC, SD_NL, 1);
        print_field_label("Hash Chain");
        print_field_long(b->hash_chain, field_len, C_SEC, SD_NL, 1);
        print_field_label("Parent");
        print_field_long(b->parent, field_len, C_SEC, SD_NL, 1);
        print_field_label("Extension (DirC)");
        print_field_long(b->extension, field_len, C_SEC, SD_NL, 1);

        if (show_verbose_messages) {
            if (b->verbose.available) {
                print_field_label("*Unused1");
                get_buffer_hex_bytes(b->verbose.unused1, sizeof(b->verbose.unused1), hex_bytes, sizeof(hex_bytes), 1, 0);
                print_field_string(hex_bytes, field_len, C_UN, SD_NL);
                print_field_label("*Unused2");
                get_buffer_hex_bytes(b->verbose.unused2, sizeof(b->verbose.unused2), hex_bytes, sizeof(hex_bytes), 1, 0);
                print_field_string(hex_bytes, field_len, C_UN, SD_NL);
                print_field_label("*Unused3");
                print_field_long(b->verbose.unused3, field_len, C_UN, SD_NL, 0);
                print_field_label("*Unused4");
                get_buffer_hex_bytes(b->verbose.unused4, sizeof(b->verbose.unused4), hex_bytes, sizeof(hex_bytes), 1, 0);
                print_field_string(hex_bytes, field_len, C_UN, SD_NL);
                print_field_label("*Unused5");
                get_buffer_hex_bytes(b->verbose.unused5, sizeof(b->verbose.unused5), hex_bytes, sizeof(hex_bytes), 1, 0);
                print_field_string(hex_bytes, field_len, C_UN, SD_NL);
                print_field_label("*Unused6");
                get_buffer_hex_bytes(b->verbose.unused6, sizeof(b->verbose.unused6), hex_bytes, sizeof(hex_bytes), 1, 0);
                print_field_string(hex_bytes, field_len, C_UN, SD_NL);
            }
        }

        free(b);
    } else {
        log_message(LOG_DEBUG, "Block is not a Dir Header block.\n");
    }
}

void print_softlink_block_details(const ADF_File* adf, uint32_t sector) {
    char protection[PROTECTION_FLAGS_STRING_LENGTH + 1];
    char linkname[MAX_NAME_LENGTH + 1 + 2] = {0};
    char comment[MAX_COMMENT_LENGTH + 1 + 2] = {0};
    char date[DATE_LENGTH + 1] = {0};
    char hex_bytes[74 * 3 + 1] = {0};
    int  label_len = 22;
    int  field_len = 22;

    SoftLink* b = Block_new_sector_verify(sizeof(SoftLink), adf, sector, SECTOR_IS_SOFTLINK);
    if (b != NULL) {
        print_block_header(sector, label_len, field_len, SECTOR_IS_SOFTLINK);

        if (show_verbose_messages) {
            print_field_label("Primary Type");
            print_field_long(b->type, field_len, C_DEF, SD_NL, 1);

            print_field_label("Secondary Type");
            print_field_long(b->sec_type, field_len, C_DEF, SD_NL, 1);
        }
        print_field_label("Header Key");
        print_field_long(b->header_key, field_len, C_SEC, SD_NL, 1);

        print_field_label("Checksum");
        print_field_long(b->chksum, field_len, C_DEF, SD_NL, 0);

        print_field_label_c("Checksum (calc)");
        uint32_t calculated_checksum = adf_normal_sum((uint8_t*)(&adf->data[sector * SECTOR_SIZE]), CHECKSUM_POSITION_IN_COMMON_BLOCK, SECTOR_SIZE);
        uint32_t calculated_checksum_be = swap_uint32_endian(calculated_checksum);
        print_field_long(calculated_checksum_be, field_len, C_DEF, SD_NL, 0);

        print_field_label("Symbolic Name");
        print_field_string(b->symbolic_name, field_len, C_DEF, SD_NL);

        protection_flags_to_string(b->protect, protection);
        print_field_label("Protection");
        print_field_string(protection, field_len, C_DEF, SD_NL);

        if (show_verbose_messages) {
            print_field_label("Comment Length");
            print_field_byte(b->comm_len, field_len, C_DEF, SD_NL, 1);
        }
        get_string_with_length(b->comment, b->comm_len, MAX_COMMENT_LENGTH, comment);
        quote_if_space(comment);
        print_field_label("Comment");
        print_field_string(comment, field_len, C_DEF, SD_NL);

        datetime_to_string(b->days, b->mins, b->ticks, date);
        print_field_label("Last Access Time");
        print_field_string(date, field_len, C_DEF, SD_NL);

        get_string_with_length(b->slname, b->name_len, MAX_NAME_LENGTH, linkname);
        quote_if_space(linkname);
        print_field_label("Link Name");
        print_field_string(linkname, field_len, C_FIL, SD_NL);

        print_field_label("Hash Chain");
        print_field_long(b->hash_chain, field_len, C_SEC, SD_NL, 1);
        print_field_label("Parent");
        print_field_long(b->parent, field_len, C_SEC, SD_NL, 1);

        if (show_verbose_messages) {
            print_field_label("*Unused1");
            get_buffer_hex_bytes((uint8_t*)&b->UNUSED1, 3 * 4, hex_bytes, sizeof(hex_bytes), 1, 0);
            print_field_string(hex_bytes, field_len, C_UN, SD_NL);
            print_field_label("*Unused2");
            get_buffer_hex_bytes((uint8_t*)&b->UNUSED2, 3 * 4, hex_bytes, sizeof(hex_bytes), 1, 0);
            print_field_string(hex_bytes, field_len, C_UN, SD_NL);
            print_field_label("*Unused3");
            get_buffer_hex_bytes((uint8_t*)&b->UNUSED3, 12, hex_bytes, sizeof(hex_bytes), 1, 0);
            print_field_string(hex_bytes, field_len, C_UN, SD_NL);
            print_field_label("*Unused4");
            get_buffer_hex_bytes((uint8_t*)&b->UNUSED4, 8 * 4, hex_bytes, sizeof(hex_bytes), 1, 0);
            print_field_string(hex_bytes, field_len, C_UN, SD_NL);
            print_field_label("*Unused5");
            print_field_long(b->UNUSED5, field_len, C_UN, SD_NL, 0);
        }
        free(b);
    } else {
        log_message(LOG_DEBUG, "Block is not a Soft Link block.\n");
    }
}

void print_hardlink_block_details(const ADF_File* adf, uint32_t sector, int block_type) {
    char protection[PROTECTION_FLAGS_STRING_LENGTH + 1];
    char linkname[MAX_NAME_LENGTH + 1 + 2] = {0};
    char comment[MAX_COMMENT_LENGTH + 1 + 2] = {0};
    char date[DATE_LENGTH + 1] = {0};
    char hex_bytes[74 * 3 + 1] = {0};
    int  label_len = 22;
    int  field_len = 22;

    HardLink* b = Block_new_sector_verify(sizeof(HardLink), adf, sector, block_type);
    if (b != NULL) {
        print_block_header(sector, label_len, field_len, block_type);

        if (show_verbose_messages) {
            print_field_label("Primary Type");
            print_field_long(b->type, field_len, C_DEF, SD_NL, 1);

            print_field_label("Secondary Type");
            print_field_long(b->sec_type, field_len, C_DEF, SD_NL, 1);
        }
        print_field_label("Header Key");
        print_field_long(b->header_key, field_len, C_SEC, SD_NL, 1);

        print_field_label("Checksum");
        print_field_long(b->chksum, field_len, C_DEF, SD_NL, 0);

        print_field_label_c("Checksum (calc)");
        uint32_t calculated_checksum = adf_normal_sum((uint8_t*)(&adf->data[sector * SECTOR_SIZE]), CHECKSUM_POSITION_IN_COMMON_BLOCK, SECTOR_SIZE);
        uint32_t calculated_checksum_be = swap_uint32_endian(calculated_checksum);
        print_field_long(calculated_checksum_be, field_len, C_DEF, SD_NL, 0);

        protection_flags_to_string(b->protect, protection);
        print_field_label("Protection");
        print_field_string(protection, field_len, C_DEF, SD_NL);

        if (show_verbose_messages) {
            print_field_label("Comment Length");
            print_field_byte(b->comm_len, field_len, C_DEF, SD_NL, 1);
        }
        get_string_with_length(b->comment, b->comm_len, MAX_COMMENT_LENGTH, comment);
        quote_if_space(comment);
        print_field_label("Comment");
        print_field_string(comment, field_len, C_DEF, SD_NL);

        datetime_to_string(b->days, b->mins, b->ticks, date);
        print_field_label("Last Access Time");
        print_field_string(date, field_len, C_DEF, SD_NL);

        get_string_with_length(b->name, b->name_len, MAX_NAME_LENGTH, linkname);
        quote_if_space(linkname);
        print_field_label("Link Name");
        print_field_string(linkname, field_len, C_FIL, SD_NL);

        print_field_label("Real Entry");
        print_field_long(b->real_entry, field_len, C_SEC, SD_NL, 1);

        print_field_label("Next Hard Link");
        print_field_long(b->next_link, field_len, C_SEC, SD_NL, 1);
        print_field_label("Hash Chain");
        print_field_long(b->hash_chain, field_len, C_SEC, SD_NL, 1);
        print_field_label("Parent");
        print_field_long(b->parent, field_len, C_SEC, SD_NL, 1);

        if (show_verbose_messages) {
            print_field_label("*Unused1");
            get_buffer_hex_bytes((uint8_t*)&b->UNUSED1, 3 * 4, hex_bytes, sizeof(hex_bytes), 1, 0);
            print_field_string(hex_bytes, field_len, C_UN, SD_NL);
            print_field_label("*Unused2");
            get_buffer_hex_bytes((uint8_t*)&b->UNUSED2, 74, hex_bytes, sizeof(hex_bytes), 1, 0);
            print_field_string(hex_bytes, field_len, C_UN, SD_NL);
            print_field_label("*Unused3");
            print_field_long(b->UNUSED3, field_len, C_UN, SD_NL, 0);
            print_field_label("*Unused4");
            get_buffer_hex_bytes((uint8_t*)&b->UNUSED4, 12, hex_bytes, sizeof(hex_bytes), 1, 0);
            print_field_string(hex_bytes, field_len, C_UN, SD_NL);
            print_field_label("*Unused5");
            print_field_long(b->UNUSED5, field_len, C_UN, SD_NL, 0);
            print_field_label("*Unused6");
            get_buffer_hex_bytes((uint8_t*)&b->UNUSED6, 5 * 4, hex_bytes, sizeof(hex_bytes), 1, 0);
            print_field_string(hex_bytes, field_len, C_UN, SD_NL);
            print_field_label("*Unused7");
            print_field_long(b->UNUSED7, field_len, C_UN, SD_NL, 0);
        }

        free(b);
    } else {
        log_message(LOG_DEBUG, "Block is not a Directory Hard Link block.\n");
    }
}

void print_rootblock_block_details(const ADF_File* adf, uint32_t sector) {
    char protection[PROTECTION_FLAGS_STRING_LENGTH + 1];
    char date[DATE_LENGTH + 1] = {0};
    char label[MAX_NAME_LENGTH + 1 + 2] = {0};
    int  label_len = 22;
    int  field_len = 22;

    RootBlock* b = Block_new_sector_verify(sizeof(RootBlock), adf, sector, SECTOR_IS_ROOTBLOCK);
    if (b != NULL) {
        print_block_header(sector, label_len, field_len, SECTOR_IS_ROOTBLOCK);

        // uint32_t type;               // block primary type = T_HEADER (value 2)
        // uint32_t header_key;         // unused in rootblock (value 0)
        // uint32_t high_seq;           // unused (value 0)
        // uint32_t ht_size;            // Hash table size in long (= SECTOR_SIZE/4 - 56), for floppy disk value 0x48
        // uint32_t first_data;         // unused (value 0)
        // uint32_t chksum;             // Rootblock checksum
        // uint32_t ht[HASH_TABLE_SIZE]; // hash table (entry block number), for floppy disk: size=72 longwords
        // uint32_t bm_flag;            // bitmap flag, -1 means VALID
        // uint32_t bm_pages[BAM_PAGES_SIZE];       // bitmap blocks pointers (first one at bm_pages[0])
        // uint32_t bm_ext;             // first bitmap extension block (Hard disks only)
        // uint32_t r_days;             // last root alteration date : days since 1 jan 78
        // uint32_t r_mins;             // minutes past midnight
        // uint32_t r_ticks;            // ticks (1/50 sec) past last minute
        // uint8_t name_len;            // volume name length
        // char diskname[30];           // volume name
        // uint8_t UNUSED1;             // set to 0
        // uint32_t UNUSED2[2];         // set to 0
        // uint32_t v_days;             // last disk alteration date : days since 1 jan 78
        // uint32_t v_mins;             // minutes past midnight
        // uint32_t v_ticks;            // ticks (1/50 sec) past last minute
        // uint32_t c_days;             // filesystem creation date
        // uint32_t c_mins;
        // uint32_t c_ticks;
        // uint32_t next_hash;          // unused (value = 0)
        // uint32_t parent_dir;         // unused (value = 0)
        // uint32_t extension;          // FFS: first directory cache block, 0 otherwise
        // uint32_t sec_type;           // block secondary type = ST_ROOT (value 1)

        if (show_verbose_messages) {
            print_field_label("Primary Type");
            print_field_long(b->type, field_len, C_DEF, SD_NL, 1);

            print_field_label("Secondary Type");
            print_field_long(b->sec_type, field_len, C_DEF, SD_NL, 1);

            print_field_label("*Header Key");
            print_field_long(b->header_key, field_len, C_UN, SD_NL, 1);

            print_field_label("*High Sequence");
            print_field_long(b->high_seq, field_len, C_UN, SD_NL, 1);

            print_field_label("*First Data");
            print_field_long(b->first_data, field_len, C_UN, SD_NL, 1);
        }

        print_field_label("Checksum");
        print_field_long(b->chksum, field_len, C_DEF, SD_NL, 0);

        print_field_label_c("Checksum (calc)");
        uint32_t calculated_checksum = adf_normal_sum((uint8_t*)(&adf->data[sector * SECTOR_SIZE]), CHECKSUM_POSITION_IN_COMMON_BLOCK, SECTOR_SIZE);
        uint32_t calculated_checksum_be = swap_uint32_endian(calculated_checksum);
        print_field_long(calculated_checksum_be, field_len, C_DEF, SD_NL, 0);

        print_field_label("Hash Table Size");
        print_field_long(b->ht_size, field_len, C_DEF, SD_NL, 1);

        print_field_label("Hash Table");
        print_block_hash_table(b->ht, HASH_TABLE_SIZE);

        print_field_label("Bitmap Flag");
        print_field_long(b->bm_flag, field_len, C_DEF, SD_NL, 0);

        print_field_label("Bitmap Blocks Table");
        print_block_hash_table(b->bm_pages, BAM_PAGES_SIZE);

        print_field_label("Bitmap Ext");
        print_field_long(b->bm_ext, field_len, C_SEC, SD_NL, 1);

        get_string_with_length(b->diskname, b->name_len, MAX_NAME_LENGTH, label);
        quote_if_space(label);
        print_field_label("Disk Name");
        print_field_string(get_pl_string(label), field_len, C_FIL, SD_NL);

        get_string_artifact(b->diskname, b->name_len, MAX_NAME_LENGTH, label);
        if (strlen(label) > 0) {
            print_field_label_c("Prev Disk Name");
            quote_if_space(label);
            print_field_string(label, field_len, C_FIL, SD_NL);
        }

        datetime_to_string(b->c_days, b->c_mins, b->c_ticks, date);
        print_field_label("Filesystem Creation");
        print_field_string(date, field_len, C_DEF, SD_NL);

        datetime_to_string(b->v_days, b->v_mins, b->v_ticks, date);
        print_field_label("Last Disk Alteration");
        print_field_string(date, field_len, C_DEF, SD_NL);

        datetime_to_string(b->r_days, b->r_mins, b->r_ticks, date);
        print_field_label("Last Root Alteration");
        print_field_string(date, field_len, C_DEF, SD_NL);

        if (show_verbose_messages) {
            print_field_label("*Next Chain");
            print_field_long(b->next_hash, field_len, C_UN, SD_NL, 1);
            print_field_label("*Parent Dir");
            print_field_long(b->parent_dir, field_len, C_UN, SD_NL, 1);
        }

        print_field_label("Extension (DirC)");
        print_field_long(b->extension, field_len, C_SEC, SD_NL, 1);

        if (show_verbose_messages) {
            print_field_label("*Unused1");
            print_field_byte(b->UNUSED1, field_len, C_UN, SD_NL, 0);
            print_field_label("*Unused2");
            print_field_long(b->UNUSED2, field_len, C_UN, SD_NL, 0);
            print_field_label("*Unused3");
            print_field_long(b->UNUSED3, field_len, C_UN, SD_NL, 0);
        }

        free(b);
    } else {
        log_message(LOG_DEBUG, "Block is not a Rootblock.\n");
    }
}

void print_bootblock_block_details(const ADF_File* adf, uint32_t sector, int print_header) {
    int label_len = 22;
    int field_len = 22;

    BootBlock* b = Block_new_sector_verify(sizeof(BootBlock), adf, 0, SECTOR_IS_BOOTBLOCK);
    if (b != NULL) {
        if (!print_header) {
            print_block_header(sector, label_len, field_len, SECTOR_IS_BOOTBLOCK);
        }
        // char diskType[4];            // 'DOS' + flags
        // uint32_t chksum;             // special block checksum
        // uint32_t rootblock;          // 880 for DD and HD
        // char bootblock_code[1012];   // variable size based on disk type

        print_field_label("Disk Type");
        print_field_string(get_disk_type_string(adf), field_len, C_DEF, SD_NL);

        print_field_label("Rootblock");
        print_field_long(b->rootblock, field_len, C_SEC, SD_NL, 1);

        print_field_label("Checksum");
        print_field_long(b->chksum, field_len, C_DEF, SD_NL, 0);

        print_field_label_c("Checksum correct");
        print_field_string(adf_is_bootblock_checksum_correct(adf->data) ? "Yes" : "No", field_len, C_DEF, SD_NL);

        print_field_label_nl("Hex dump");
        print_buffer_as_hex(adf->data, SECTOR_SIZE * 2, 0);

        free(b);
    } else {
        log_message(LOG_DEBUG, "Block is not a Bootblock.\n");
    }
}

void print_dir_cache_entry_line(
    char* prefix, const char* name, uint32_t header, int is_dir, uint32_t size, const char* protection, uint32_t uid, const char* date, const char* type_name, const char* comment,
    const char* prefix_color, const char* name_color, const char* header_color, const char* dir_size_color, const char* protection_color, const char* uid_color, const char* date_color, const char* type_color, const char* comment_color) {
    if (prefix != NULL) {
        printf("%s%2s%s%s", prefix_color, prefix, C_RST, DIR_SEPARATOR);
    }
    printf("%s%-30s%s", name_color, name, C_RST);
    printf("%s", DIR_SEPARATOR);
    printf("%s%6d%s", header_color, header, C_RST);
    printf("%s", DIR_SEPARATOR);
    if (is_dir) {
        printf("%s%6s%s", dir_size_color, MARK_DIR, C_RST);
    } else {
        printf("%s%6d%s", dir_size_color, size, C_RST);
    }
    printf("%s", DIR_SEPARATOR);
    printf("%s%8s%s", protection_color, protection, C_RST);
    printf("%s", DIR_SEPARATOR);
    printf("%s%-22s%s", date_color, date, C_RST);
    printf("%s", DIR_SEPARATOR);
    printf("%s%-19s%s", type_color, type_name, C_RST);
    printf("%s", DIR_SEPARATOR);
    printf("%s%-22s%s", comment_color, comment, C_RST);
    puts("");
}

void print_dir_cache_entry(DirectoryCacheBlockEntry* entry1) {
    char date1[DATE_LENGTH + 1] = {0};
    char protection1[9] = {0};

    int is_dir1 = entry1->type == (uint8_t)ST_DIR || entry1->type == (uint8_t)ST_LDIR;

    uint32_t header1 = swap_uint32_endian(entry1->header);
    uint32_t size1 = swap_uint32_endian(entry1->size);
    protection_flags_to_string(entry1->protect, protection1);
    uint32_t uid1 = swap_uint32_endian(entry1->UID);
    datetime_word_to_string(entry1->days, entry1->mins, entry1->ticks, date1);
    const char* type_name1 = get_header_secondary_type_name(entry1->type);

    print_dir_cache_entry_line(NULL,
                               entry1->name, header1, is_dir1, size1, protection1, uid1, date1, type_name1, entry1->comment,
                               C_ENTRY1, C_DEF, C_DEF, C_DEF, C_DEF, C_DEF, C_DEF, C_DEF, C_DEF);
}

void print_dir_cache_entry_diff(DirectoryCacheBlockEntry* entry1, DirectoryCacheBlockEntry* entry2, int only_diff) {
    char date1[DATE_LENGTH + 1] = {0};
    char protection1[9] = {0};
    char date2[DATE_LENGTH + 1] = {0};
    char protection2[9] = {0};

    int is_dir1 = entry1->type == (uint8_t)ST_DIR || entry1->type == (uint8_t)ST_LDIR;
    int is_dir2 = entry2->type == (uint8_t)ST_DIR || entry2->type == (uint8_t)ST_LDIR;
    int dir_diff = is_dir1 != is_dir2;

    int name_diff = strcmp(entry1->name, entry2->name) != 0;

    uint32_t header1 = swap_uint32_endian(entry1->header);
    uint32_t header2 = swap_uint32_endian(entry2->header);
    int      header_diff = header1 != header2;

    uint32_t size1 = swap_uint32_endian(entry1->size);
    uint32_t size2 = swap_uint32_endian(entry2->size);
    int      size_diff = size1 != size2;

    protection_flags_to_string(entry1->protect, protection1);
    protection_flags_to_string(entry2->protect, protection2);
    int protection_diff = strcmp(protection1, protection2) != 0;

    uint32_t uid1 = swap_uint32_endian(entry1->UID);
    uint32_t uid2 = swap_uint32_endian(entry2->UID);
    int      uid_diff = uid1 != uid2;

    datetime_word_to_string(entry1->days, entry1->mins, entry1->ticks, date1);
    datetime_word_to_string(entry2->days, entry2->mins, entry2->ticks, date2);
    int date_diff = strcmp(date1, date2) != 0;

    const char* type_name1 = get_header_secondary_type_name(entry1->type);
    const char* type_name2 = get_header_secondary_type_name(entry2->type);
    int         type_diff = strcmp(type_name1, type_name2) != 0;

    int comment_diff = strcmp(entry1->comment, entry2->comment) != 0;

    int is_diff = name_diff || header_diff || entry1->type != entry2->type || size_diff || protection_diff || uid_diff || date_diff || type_diff || comment_diff;

    const char* name_color = name_diff ? C_DIFF : C_DEF;
    const char* header_color = header_diff ? C_DIFF : C_DEF;
    const char* dir_size_color = size_diff ? C_DIFF : C_DEF;
    const char* protection_color = protection_diff ? C_DIFF : C_DEF;
    const char* uid_color = uid_diff ? C_DIFF : C_DEF;
    const char* date_color = date_diff ? C_DIFF : C_DEF;
    const char* type_color = type_diff ? C_DIFF : C_DEF;
    const char* comment_color = comment_diff ? C_DIFF : C_DEF;

    if (only_diff && !is_diff) {
        return;
    }

    print_dir_cache_entry_line("#1",
                               entry1->name, header1, is_dir1, size1, protection1, uid1, date1, type_name1, entry1->comment,
                               C_ENTRY1, name_color, header_color, dir_size_color, protection_color, uid_color, date_color, type_color, comment_color);
    print_dir_cache_entry_line("#2",
                               entry2->name, header2, is_dir2, size2, protection2, uid2, date2, type_name2, entry2->comment,
                               C_ENTRY2, name_color, header_color, dir_size_color, protection_color, uid_color, date_color, type_color, comment_color);
}

void print_dir_cache_entries_table_header(int is_diff) {
    printf("%s", C_TBL_HDR);
    if (is_diff) {
        printf("%2s%s", "#", DIR_SEPARATOR);
    }
    printf("%-30s%s%6s%s%6s%s%8s%s%-22s%s%-19s%s%-22s%s\n",
           "name", DIR_SEPARATOR, "header", DIR_SEPARATOR, "size", DIR_SEPARATOR, "flags", DIR_SEPARATOR, "date", DIR_SEPARATOR, "type", DIR_SEPARATOR, "comment",
           C_RST);
}

void print_dir_cache_block_details(const ADF_File* adf, uint32_t sector) {
    int label_len = 22;
    int field_len = 22;

    DirectoryCacheBlock* b = DirectoryCacheBlock_new(&adf->data[sector * SECTOR_SIZE]);
    if (b != NULL) {
        print_block_header(sector, label_len, field_len, SECTOR_IS_DIRECTORY_CACHE);

        if (show_verbose_messages) {
            print_field_label("Type");
            print_field_long(b->type, field_len, C_DEF, SD_NL, 1);
        }
        print_field_label("Header Key");
        print_field_long(b->header_key, field_len, C_SEC, SD_NL, 1);

        print_field_label("Parent");
        print_field_long(b->parent, field_len, C_SEC, SD_NL, 1);

        print_field_label("Records number");
        print_field_long(b->records_nb, field_len, C_DEF, SD_NL, 1);

        print_field_label("Next DirCache");
        print_field_long(b->next_dirc, field_len, C_SEC, SD_NL, 1);

        print_field_label("Checksum");
        print_field_long(b->chksum, field_len, C_DEF, SD_NL, 0);

        print_field_label_len_nl("Records", label_len);

        size_t records = swap_uint32_endian(b->records_nb);
        if (records > 0) {
            print_dir_cache_entries_table_header(0);
            for (size_t record = 0; record < records; record++) {
                print_dir_cache_entry(&b->records[record]);
            }
        }

        DirectoryCacheBlock_free(b);
    } else {
        log_message(LOG_DEBUG, "Block is not a Directory Cache block.\n");
    }
}

void print_bam_block_details(const ADF_File* adf, uint32_t sector, int force_type) {
    int label_len = 22;
    int field_len = 22;

    BitmapAllocationBlock* b = force_type
                                   ? Block_new_sector(sizeof(BitmapAllocationBlock), adf, sector)
                                   : Block_new_sector_verify(sizeof(BitmapAllocationBlock), adf, sector, SECTOR_IS_BAM);
    if (b != NULL) {
        print_block_header(sector, label_len, field_len, SECTOR_IS_BAM);

        print_field_label("Checksum");
        print_field_long(b->chksum, field_len, C_DEF, SD_NL, 0);

        print_field_label_c("Checksum (calc)");
        uint32_t calculated_checksum = adf_bitmap_sum((uint8_t*)(&adf->data[sector * SECTOR_SIZE]));
        uint32_t checksum_be = swap_uint32_endian(calculated_checksum);
        print_field_long(checksum_be, field_len, C_DEF, SD_NL, 0);

        print_field_label_c("Used");
        int used_s = adf_get_bam_sectors_sum_by_type(adf, 1);
        print_field_number(used_s, field_len, C_SEC, SD_NL);

        print_field_label_c("Free");
        int free_s = adf_get_bam_sectors_sum_by_type(adf, 0);
        print_field_number(free_s, field_len, C_SEC, SD_NL);

        print_field_label_len_nl("Used sectors", label_len);
        print_block_bam(adf, sector);
    } else {
        log_message(LOG_DEBUG, "Block is not a Block Allocation Map.\n");
    }
    if (b) {
        free(b);
    }
}

void print_bootblock_details_diff(const ADF_File* adf, uint32_t sector, const ADF_File* adf2, uint32_t sector2, int only_diff) {
    int         label_len = 22;
    int         field_len = 22;
    const char* c;

    BootBlock* b1 = Block_new_sector_verify(sizeof(BootBlock), adf, 0, SECTOR_IS_BOOTBLOCK);
    BootBlock* b2 = Block_new_sector_verify(sizeof(BootBlock), adf2, 0, SECTOR_IS_BOOTBLOCK);
    if (b1 != NULL && b2 != NULL) {
        print_block_header_diff(adf, adf2, sector, sector2, label_len, field_len);

        print_field_diff_string("Disk Type", get_disk_type_string(adf), get_disk_type_string(adf2), only_diff);

        print_field_diff_long("Rootblock", b1->rootblock, b2->rootblock, only_diff);
        print_field_diff_long_hex("Checksum", b1->chksum, b2->chksum, only_diff);

        print_field_label_len_nl("Hex dump", label_len);
        print_buffers_hex_diff(adf->data, adf2->data, SECTOR_SIZE * 2, 0, 0);
    } else {
        log_message(LOG_DEBUG, "Block is not a OFS data block.\n");
    }
    if (b1) {
        free(b1);
    }
    if (b2) {
        free(b2);
    }
}

void print_data_block_details_diff(const ADF_File* adf, uint32_t sector, const ADF_File* adf2, uint32_t sector2, int only_diff) {
    int         label_len = 22;
    int         field_len = 22;
    const char* c;

    DataBlockOFS* b1 = Block_new_sector_verify(sizeof(DataBlockOFS), adf, sector, SECTOR_IS_OFS_DATA);
    DataBlockOFS* b2 = Block_new_sector_verify(sizeof(DataBlockOFS), adf2, sector2, SECTOR_IS_OFS_DATA);
    if (b1 != NULL && b2 != NULL) {
        print_block_header_diff(adf, adf2, sector, sector2, label_len, field_len);

        print_field_diff_long("Type", b1->type, b2->type, only_diff);
        print_field_diff_long("Header Key", b1->header_key, b2->header_key, only_diff);
        print_field_diff_long("Sequence", b1->seq_num, b2->seq_num, only_diff);
        print_field_diff_long("Data Size", b1->data_size, b2->data_size, only_diff);
        print_field_diff_long("Next Data", b1->next_data, b2->next_data, only_diff);
        print_field_diff_long_hex("Checksum", b1->chksum, b2->chksum, only_diff);

        uint32_t calculated_checksum_1 = adf_normal_sum((uint8_t*)(&adf->data[sector * SECTOR_SIZE]), CHECKSUM_POSITION_IN_COMMON_BLOCK, SECTOR_SIZE);
        uint32_t calculated_checksum_be_1 = swap_uint32_endian(calculated_checksum_1);
        uint32_t calculated_checksum_2 = adf_normal_sum((uint8_t*)(&adf2->data[sector * SECTOR_SIZE]), CHECKSUM_POSITION_IN_COMMON_BLOCK, SECTOR_SIZE);
        uint32_t calculated_checksum_be_2 = swap_uint32_endian(calculated_checksum_2);
        print_field_diff_long_hex_c("Checksum (calc)", calculated_checksum_be_1, calculated_checksum_be_2, only_diff);

        char* entry_name1 = adf_get_header_name_at_sector(adf, swap_uint32_endian(b1->header_key));
        char* entry_name2 = adf_get_header_name_at_sector(adf2, swap_uint32_endian(b2->header_key));

        print_field_diff_string_c("Related Entry Path", strlen(entry_name1) > 0 ? entry_name1 : "n/a", strlen(entry_name2) > 0 ? entry_name2 : "n/a", only_diff);

        print_field_label_len_nl("Data", label_len);
        print_buffers_hex_diff(b1->data, b2->data, OFS_DATA_SIZE, (sector * SECTOR_SIZE) + 24, (sector2 * SECTOR_SIZE) + 24);
    } else {
        log_message(LOG_DEBUG, "Block is not a OFS data block.\n");
    }
    if (b1) {
        free(b1);
    }
    if (b2) {
        free(b2);
    }
}

void print_data_block_ffs_details_diff(const ADF_File* adf, uint32_t sector, const ADF_File* adf2, uint32_t sector2, int only_diff) {
    int         label_len = 22;
    int         field_len = 22;
    const char* c;

    DataBlockFFS* b1 = Block_new_sector_verify(sizeof(DataBlockFFS), adf, sector, SECTOR_IS_FFS_DATA);
    DataBlockFFS* b2 = Block_new_sector_verify(sizeof(DataBlockFFS), adf2, sector2, SECTOR_IS_FFS_DATA);
    if (b1 != NULL && b2 != NULL) {
        print_block_header_diff(adf, adf2, sector, sector2, label_len, field_len);

        print_field_label_len_nl("Data", label_len);
        print_buffers_hex_diff(b1->data, b2->data, SECTOR_SIZE, sector * SECTOR_SIZE, sector2 * SECTOR_SIZE);
    } else {
        log_message(LOG_DEBUG, "Block is not a FFS data block.\n");
    }
    if (b1) {
        free(b1);
    }
    if (b2) {
        free(b2);
    }
}

void print_file_header_block_details_diff(const ADF_File* adf, uint32_t sector, const ADF_File* adf2, uint32_t sector2, int only_diff) {
    char protection1[PROTECTION_FLAGS_STRING_LENGTH + 1];
    char protection2[PROTECTION_FLAGS_STRING_LENGTH + 1];
    char date1[DATE_LENGTH + 1] = {0};
    char date2[DATE_LENGTH + 1] = {0};
    char comment1[MAX_COMMENT_LENGTH + 1 + 2] = {0};
    char comment2[MAX_COMMENT_LENGTH + 1 + 2] = {0};
    char filename1[MAX_LFN_NAME_LENGTH + 1 + 2] = {0};
    char filename2[MAX_LFN_NAME_LENGTH + 1 + 2] = {0};
    int  label_len = 22;
    int  field_len = 22;

    FileHeaderBlockN* b1 = FileHeaderBlock_new(adf, sector);
    FileHeaderBlockN* b2 = FileHeaderBlock_new(adf2, sector2);
    if (b1 != NULL && b2 != NULL) {
        print_block_header_diff(adf, adf2, sector, sector2, label_len, field_len);

        print_field_diff_long("Primary Type", b1->type, b2->type, only_diff);
        print_field_diff_long("Secondary Type", b1->sec_type, b2->sec_type, only_diff);
        print_field_diff_long("Header Key", b1->header_key, b2->header_key, only_diff);
        print_field_diff_long("High Sequence", b1->high_seq, b2->high_seq, only_diff);
        print_field_diff_long("Data Size", b1->data_size, b2->data_size, only_diff);
        print_field_diff_long("First Data", b1->first_data, b2->first_data, only_diff);
        print_field_diff_long_hex("Checksum", b1->chksum, b2->chksum, only_diff);

        print_hash_table_diff("Data Blocks", b1->data_blocks, b2->data_blocks, HASH_TABLE_SIZE, only_diff);

        protection_flags_to_string(b1->protect, protection1);
        protection_flags_to_string(b2->protect, protection2);

        print_field_diff_string("Protection", protection1, protection2, only_diff);

        print_field_diff_long("File Size", b1->byte_size, b2->byte_size, only_diff);
        print_field_diff_byte("Comment Length", b1->comm_len, b2->comm_len, 1, only_diff);

        get_string_with_length(b1->comment, b1->comm_len, MAX_COMMENT_LENGTH, comment1);
        quote_if_space(comment1);
        get_string_with_length(b2->comment, b2->comm_len, MAX_COMMENT_LENGTH, comment2);
        quote_if_space(comment2);
        print_field_diff_string("Comment", get_pl_string(comment1), get_pl_string(comment2), only_diff);

        datetime_to_string(b1->days, b1->mins, b1->ticks, date1);
        datetime_to_string(b2->days, b2->mins, b2->ticks, date2);

        print_field_diff_string("Date", date1, date2, only_diff);

        get_string_with_length(b1->filename, b1->name_len, MAX_LFN_NAME_LENGTH, filename1);
        quote_if_space(filename1);
        get_string_with_length(b2->filename, b2->name_len, MAX_LFN_NAME_LENGTH, filename2);
        quote_if_space(filename2);
        print_field_diff_string("Filename", get_pl_string(filename1), get_pl_string(filename2), only_diff);

        print_field_diff_long("Next Hard Link", b1->next_link, b2->next_link, only_diff);
        print_field_diff_long("Hash Chain", b1->hash_chain, b2->hash_chain, only_diff);
        print_field_diff_long("Parent", b1->parent, b2->parent, only_diff);
        print_field_diff_long("Extension (DirC)", b1->extension, b2->extension, only_diff);
    } else {
        log_message(LOG_DEBUG, "Block is not a File Header block.\n");
    }
    if (b1) {
        free(b1);
    }
    if (b2) {
        free(b2);
    }
}

void print_file_extension_block_details_diff(const ADF_File* adf, uint32_t sector, const ADF_File* adf2, uint32_t sector2, int only_diff) {
    int label_len = 22;
    int field_len = 22;

    FileExtensionBlock* b1 = Block_new_sector_verify(sizeof(FileExtensionBlock), adf, sector, SECTOR_IS_FILE_EXTENSION_BLOCK);
    FileExtensionBlock* b2 = Block_new_sector_verify(sizeof(FileExtensionBlock), adf2, sector2, SECTOR_IS_FILE_EXTENSION_BLOCK);
    if (b1 != NULL && b2 != NULL) {
        print_block_header_diff(adf, adf2, sector, sector2, label_len, field_len);

        print_field_diff_long("Primary Type", b1->type, b2->type, only_diff);
        print_field_diff_long("Secondary Type", b1->sec_type, b2->sec_type, only_diff);
        print_field_diff_long("Header Key", b1->header_key, b2->header_key, only_diff);
        print_field_diff_long("High Sequence", b1->high_seq, b2->high_seq, only_diff);
        print_field_diff_long_hex("Checksum", b1->chksum, b2->chksum, only_diff);
        print_hash_table_diff("Data Blocks", b1->data_blocks, b2->data_blocks, HASH_TABLE_SIZE, only_diff);
        print_field_diff_long("Parent", b1->parent, b2->parent, only_diff);
        print_field_diff_long("Extension (DirC)", b1->extension, b2->extension, only_diff);
    } else {
        log_message(LOG_DEBUG, "Block is not a File Extension block.\n");
    }
    if (b1) {
        free(b1);
    }
    if (b2) {
        free(b2);
    }
}

void print_dir_header_block_details_diff(const ADF_File* adf, uint32_t sector, const ADF_File* adf2, uint32_t sector2, int only_diff) {
    char protection1[PROTECTION_FLAGS_STRING_LENGTH + 1];
    char protection2[PROTECTION_FLAGS_STRING_LENGTH + 1];
    char date1[DATE_LENGTH + 1] = {0};
    char date2[DATE_LENGTH + 1] = {0};
    char comment1[MAX_COMMENT_LENGTH + 1 + 2] = {0};
    char comment2[MAX_COMMENT_LENGTH + 1 + 2] = {0};
    char filename1[MAX_LFN_NAME_LENGTH + 1 + 2] = {0};
    char filename2[MAX_LFN_NAME_LENGTH + 1 + 2] = {0};
    int  label_len = 22;
    int  field_len = 22;

    DirectoryHeaderBlockN* b1 = DirectoryHeaderBlock_new(adf, sector);
    DirectoryHeaderBlockN* b2 = DirectoryHeaderBlock_new(adf2, sector2);
    if (b1 != NULL && b2 != NULL) {
        print_block_header_diff(adf, adf2, sector, sector2, label_len, field_len);

        print_field_diff_long("Primary Type", b1->type, b2->type, only_diff);
        print_field_diff_long_hex("Checksum", b1->chksum, b2->chksum, only_diff);
        print_hash_table_diff("Hash Table", b1->ht, b2->ht, HASH_TABLE_SIZE, only_diff);

        protection_flags_to_string(b1->protect, protection1);
        protection_flags_to_string(b2->protect, protection2);
        print_field_diff_string("Protection", protection1, protection2, only_diff);

        print_field_diff_byte("Comment Length", b1->comm_len, b2->comm_len, 1, only_diff);

        get_string_with_length(b1->comment, b1->comm_len, MAX_COMMENT_LENGTH, comment1);
        quote_if_space(comment1);
        get_string_with_length(b2->comment, b2->comm_len, MAX_COMMENT_LENGTH, comment2);
        quote_if_space(comment2);
        print_field_diff_string("Comment", comment1, comment2, only_diff);

        datetime_to_string(b1->days, b1->mins, b1->ticks, date1);
        datetime_to_string(b2->days, b2->mins, b2->ticks, date2);
        print_field_diff_string("Last Access Time", date1, date2, only_diff);

        get_string_with_length(b1->dirname, b1->name_len, MAX_LFN_NAME_LENGTH, filename1);
        quote_if_space(filename1);
        get_string_with_length(b2->dirname, b2->name_len, MAX_LFN_NAME_LENGTH, filename2);
        quote_if_space(filename2);
        print_field_diff_string("Dir Name", get_pl_string(filename1), get_pl_string(filename2), only_diff);

        print_field_diff_long("Next Hard Link", b1->next_link, b2->next_link, only_diff);
        print_field_diff_long("Hash Chain", b1->hash_chain, b2->hash_chain, only_diff);
        print_field_diff_long("Parent", b1->parent, b2->parent, only_diff);
        print_field_diff_long("Extension (DirC)", b1->extension, b2->extension, only_diff);
    } else {
        log_message(LOG_DEBUG, "Block is not a Directory Header block.\n");
    }
    if (b1) {
        free(b1);
    }
    if (b2) {
        free(b2);
    }
}

void print_rootblock_block_details_diff(const ADF_File* adf, uint32_t sector, const ADF_File* adf2, uint32_t sector2, int only_diff) {
    char protection1[PROTECTION_FLAGS_STRING_LENGTH + 1];
    char protection2[PROTECTION_FLAGS_STRING_LENGTH + 1];
    char date1[DATE_LENGTH + 1] = {0};
    char date2[DATE_LENGTH + 1] = {0};
    char label1[MAX_NAME_LENGTH + 1 + 2] = {0};
    char label2[MAX_NAME_LENGTH + 1 + 2] = {0};
    int  label_len = 22;
    int  field_len = 22;

    RootBlock* b1 = Block_new_sector_verify(sizeof(RootBlock), adf, sector, SECTOR_IS_ROOTBLOCK);
    RootBlock* b2 = Block_new_sector_verify(sizeof(RootBlock), adf2, sector2, SECTOR_IS_ROOTBLOCK);
    if (b1 != NULL && b2 != NULL) {
        print_block_header_diff(adf, adf2, sector, sector2, label_len, field_len);

        print_field_diff_long("Primary Type", b1->type, b2->type, only_diff);
        print_field_diff_long("Secondary Type", b1->sec_type, b2->sec_type, only_diff);
        print_field_diff_long("Header Key", b1->header_key, b2->header_key, only_diff);

        print_field_diff_long("High Sequence", b1->high_seq, b2->high_seq, only_diff);
        print_field_diff_long("First Data", b1->first_data, b2->first_data, only_diff);
        print_field_diff_long_hex("Checksum", b1->chksum, b2->chksum, only_diff);

        print_field_diff_long("Hash Table Size", b1->ht_size, b2->ht_size, only_diff);
        print_hash_table_diff("Hash Table", b1->ht, b2->ht, HASH_TABLE_SIZE, only_diff);

        print_field_diff_long("Bitmap Flag", b1->bm_flag, b2->bm_flag, only_diff);
        print_hash_table_diff("Bitmap Blocks Table", b1->bm_pages, b2->bm_pages, BAM_PAGES_SIZE, only_diff);

        print_field_diff_long("Bitmap Ext", b1->bm_ext, b2->bm_ext, only_diff);

        get_string_with_length(b1->diskname, b1->name_len, MAX_NAME_LENGTH, label1);
        quote_if_space(label1);
        get_string_with_length(b2->diskname, b2->name_len, MAX_NAME_LENGTH, label2);
        quote_if_space(label2);
        print_field_diff_string("Disk Name", get_pl_string(label1), get_pl_string(label2), only_diff);

        datetime_to_string(b1->c_days, b1->c_mins, b1->c_ticks, date1);
        datetime_to_string(b2->c_days, b2->c_mins, b2->c_ticks, date2);
        print_field_diff_string("Filesystem Creation", date1, date2, only_diff);

        datetime_to_string(b1->v_days, b1->v_mins, b1->v_ticks, date1);
        datetime_to_string(b2->v_days, b2->v_mins, b2->v_ticks, date2);
        print_field_diff_string("Last Disk Alteration", date1, date2, only_diff);

        datetime_to_string(b1->r_days, b1->r_mins, b1->r_ticks, date1);
        datetime_to_string(b2->r_days, b2->r_mins, b2->r_ticks, date2);
        print_field_diff_string("Last Root Alteration", date1, date2, only_diff);

        print_field_diff_long("Next Chain", b1->next_hash, b2->next_hash, only_diff);
        print_field_diff_long("Parent Dir", b1->parent_dir, b2->parent_dir, only_diff);
        print_field_diff_long("Extension (DirC)", b1->extension, b2->extension, only_diff);
    } else {
        log_message(LOG_DEBUG, "Block is not a Rootblock.\n");
    }
    if (b1) {
        free(b1);
    }
    if (b2) {
        free(b2);
    }
}

void print_bam_block_details_diff(const ADF_File* adf, uint32_t sector, const ADF_File* adf2, uint32_t sector2, int only_diff, int force_type) {
    int label_len = 22;
    int field_len = 22;

    BitmapAllocationBlock* b1 = force_type
                                    ? Block_new_sector(sizeof(BitmapAllocationBlock), adf, sector)
                                    : Block_new_sector_verify(sizeof(BitmapAllocationBlock), adf, sector, SECTOR_IS_BAM);
    BitmapAllocationBlock* b2 = force_type
                                    ? Block_new_sector(sizeof(BitmapAllocationBlock), adf2, sector2)
                                    : Block_new_sector_verify(sizeof(BitmapAllocationBlock), adf2, sector2, SECTOR_IS_BAM);
    if (b1 != NULL && b2 != NULL) {
        print_block_header_diff(adf, adf2, sector, sector2, label_len, field_len);

        print_field_diff_long_hex("Checksum", b1->chksum, b2->chksum, only_diff);

        uint32_t calculated_checksum1 = adf_bitmap_sum((uint8_t*)(&adf->data[sector * SECTOR_SIZE]));
        uint32_t calculated_checksum2 = adf_bitmap_sum((uint8_t*)(&adf2->data[sector2 * SECTOR_SIZE]));
        uint32_t checksum_be1 = swap_uint32_endian(calculated_checksum1);
        uint32_t checksum_be2 = swap_uint32_endian(calculated_checksum2);
        print_field_diff_long_hex("Checksum (calc)", checksum_be1, checksum_be2, only_diff);

        print_field_label_len_nl("Used sectors", label_len);
        print_block_bam_diff(adf, adf2, sector, sector2);
    } else {
        log_message(LOG_DEBUG, "Block is not a Block Allocation Map.\n");
    }
    if (b1) {
        free(b1);
    }
    if (b2) {
        free(b2);
    }
}

void print_hardlink_details_diff(const ADF_File* adf, uint32_t sector, const ADF_File* adf2, uint32_t sector2, int block_type, int only_diff) {
    int label_len = 22;
    int field_len = 22;

    char protection1[PROTECTION_FLAGS_STRING_LENGTH + 1];
    char protection2[PROTECTION_FLAGS_STRING_LENGTH + 1];
    char date1[DATE_LENGTH + 1] = {0};
    char date2[DATE_LENGTH + 1] = {0};
    char comment1[MAX_COMMENT_LENGTH + 1 + 2] = {0};
    char comment2[MAX_COMMENT_LENGTH + 1 + 2] = {0};
    char filename1[MAX_NAME_LENGTH + 1 + 2] = {0};
    char filename2[MAX_NAME_LENGTH + 1 + 2] = {0};

    HardLink* b1 = Block_new_sector_verify(sizeof(HardLink), adf, sector, block_type);
    HardLink* b2 = Block_new_sector_verify(sizeof(HardLink), adf2, sector2, block_type);
    if (b1 != NULL && b2 != NULL) {
        print_block_header_diff(adf, adf2, sector, sector2, label_len, field_len);

        print_field_diff_long("Primary Type", b1->type, b2->type, only_diff);
        print_field_diff_long("Secondary Type", b1->sec_type, b2->sec_type, only_diff);
        print_field_diff_long("Header Key", b1->header_key, b2->header_key, only_diff);
        print_field_diff_long_hex("Checksum", b1->chksum, b2->chksum, only_diff);

        protection_flags_to_string(b1->protect, protection1);
        protection_flags_to_string(b2->protect, protection2);

        print_field_diff_string("Protection", protection1, protection2, only_diff);

        print_field_diff_byte("Comment Length", b1->comm_len, b2->comm_len, 1, only_diff);

        get_string_with_length(b1->comment, b1->comm_len, MAX_COMMENT_LENGTH, comment1);
        quote_if_space(comment1);
        get_string_with_length(b2->comment, b2->comm_len, MAX_COMMENT_LENGTH, comment2);
        quote_if_space(comment2);
        print_field_diff_string("Comment", comment1, comment2, only_diff);

        datetime_to_string(b1->days, b1->mins, b1->ticks, date1);
        datetime_to_string(b2->days, b2->mins, b2->ticks, date2);

        print_field_diff_string("Last Access Time", date1, date2, only_diff);

        get_string_with_length(b1->name, b1->name_len, MAX_NAME_LENGTH, filename1);
        quote_if_space(filename1);
        get_string_with_length(b2->name, b2->name_len, MAX_NAME_LENGTH, filename2);
        quote_if_space(filename2);
        print_field_diff_string("Link Name", filename1, filename2, only_diff);

        print_field_diff_long("Real Entry", b1->real_entry, b2->real_entry, only_diff);
        print_field_diff_long("Next Hard Link", b1->next_link, b2->next_link, only_diff);
        print_field_diff_long("Hash Chain", b1->hash_chain, b2->hash_chain, only_diff);
        print_field_diff_long("Parent", b1->parent, b2->parent, only_diff);
    } else {
        log_message(LOG_DEBUG, "Block is not a Hard Link.\n");
    }
    if (b1) {
        free(b1);
    }
    if (b2) {
        free(b2);
    }
}

void print_softlink_details_diff(const ADF_File* adf, uint32_t sector, const ADF_File* adf2, uint32_t sector2, int only_diff) {
    int label_len = 22;
    int field_len = 22;

    char protection1[PROTECTION_FLAGS_STRING_LENGTH + 1];
    char protection2[PROTECTION_FLAGS_STRING_LENGTH + 1];
    char date1[DATE_LENGTH + 1] = {0};
    char date2[DATE_LENGTH + 1] = {0};
    char comment1[MAX_COMMENT_LENGTH + 1 + 2] = {0};
    char comment2[MAX_COMMENT_LENGTH + 1 + 2] = {0};
    char filename1[MAX_NAME_LENGTH + 1 + 2] = {0};
    char filename2[MAX_NAME_LENGTH + 1 + 2] = {0};

    SoftLink* b1 = Block_new_sector_verify(sizeof(SoftLink), adf, sector, SECTOR_IS_SOFTLINK);
    SoftLink* b2 = Block_new_sector_verify(sizeof(SoftLink), adf2, sector2, SECTOR_IS_SOFTLINK);
    if (b1 != NULL && b2 != NULL) {
        print_block_header_diff(adf, adf2, sector, sector2, label_len, field_len);

        print_field_diff_long("Primary Type", b1->type, b2->type, only_diff);
        print_field_diff_long("Secondary Type", b1->sec_type, b2->sec_type, only_diff);
        print_field_diff_long("Header Key", b1->header_key, b2->header_key, only_diff);
        print_field_diff_long_hex("Checksum", b1->chksum, b2->chksum, only_diff);

        print_field_diff_string("Symbolic Name", b1->symbolic_name, b2->symbolic_name, only_diff);

        protection_flags_to_string(b1->protect, protection1);
        protection_flags_to_string(b2->protect, protection2);

        print_field_diff_string("Protection", protection1, protection2, only_diff);

        print_field_diff_byte("Comment Length", b1->comm_len, b2->comm_len, 1, only_diff);

        get_string_with_length(b1->comment, b1->comm_len, MAX_COMMENT_LENGTH, comment1);
        quote_if_space(comment1);
        get_string_with_length(b2->comment, b2->comm_len, MAX_COMMENT_LENGTH, comment2);
        quote_if_space(comment2);
        print_field_diff_string("Comment", comment1, comment2, only_diff);

        datetime_to_string(b1->days, b1->mins, b1->ticks, date1);
        datetime_to_string(b2->days, b2->mins, b2->ticks, date2);

        print_field_diff_string("Last Access Time", date1, date2, only_diff);

        get_string_with_length(b1->slname, b1->name_len, MAX_NAME_LENGTH, filename1);
        quote_if_space(filename1);
        get_string_with_length(b2->slname, b2->name_len, MAX_NAME_LENGTH, filename2);
        quote_if_space(filename2);
        print_field_diff_string("Link Name", filename1, filename2, only_diff);

        print_field_diff_long("Hash Chain", b1->hash_chain, b2->hash_chain, only_diff);
        print_field_diff_long("Parent", b1->parent, b2->parent, only_diff);
    } else {
        log_message(LOG_DEBUG, "Block is not a Soft Link.\n");
    }
    if (b1) {
        free(b1);
    }
    if (b2) {
        free(b2);
    }
}

void print_dir_cache_details_diff(const ADF_File* adf, uint32_t sector, const ADF_File* adf2, uint32_t sector2, int only_diff) {
    int label_len = 22;
    int field_len = 22;

    DirectoryCacheBlock* b1 = DirectoryCacheBlock_new(&adf->data[sector * SECTOR_SIZE]);
    DirectoryCacheBlock* b2 = DirectoryCacheBlock_new(&adf2->data[sector2 * SECTOR_SIZE]);
    if (b1 != NULL && b2 != NULL) {
        print_block_header_diff(adf, adf2, sector, sector2, label_len, field_len);

        print_field_diff_long("Type", b1->type, b2->type, only_diff);
        print_field_diff_long("Header Key", b1->header_key, b2->header_key, only_diff);
        print_field_diff_long("Parent", b1->parent, b2->parent, only_diff);
        print_field_diff_long("Records number", b1->records_nb, b2->records_nb, only_diff);
        print_field_diff_long("Next DirCache", b1->next_dirc, b2->next_dirc, only_diff);
        print_field_diff_long_hex("Checksum", b1->chksum, b2->chksum, only_diff);

        size_t records1 = swap_uint32_endian(b1->records_nb);
        size_t records2 = swap_uint32_endian(b2->records_nb);
        size_t records = __max(records1, records2);

        if (records > 0) {
            print_field_label("Records");
            print_field_string("#1", field_len, C_ENTRY1, SD_SEP);
            print_field_string("#2", field_len, C_ENTRY2, SD_NL);

            print_dir_cache_entries_table_header(1);
            for (size_t record = 0; record < records; record++) {
                if (record < records1 && record < records2) {
                    print_dir_cache_entry_diff(&b1->records[record], &b2->records[record], only_diff);
                } else {
                    if (record < records1) {
                        printf("%s%s%s%s", C_ENTRY1, "#1", C_RST, DIR_SEPARATOR);
                        print_dir_cache_entry(&b1->records[record]);
                    }
                    if (record < records2) {
                        printf("%s%s%s%s", C_ENTRY2, "#2", C_RST, DIR_SEPARATOR);
                        print_dir_cache_entry(&b2->records[record]);
                    }
                }
            }
        }
    } else {
        log_message(LOG_DEBUG, "Block is not a Directory Cache.\n");
    }
    if (b1) {
        DirectoryCacheBlock_free(b1);
    }
    if (b2) {
        DirectoryCacheBlock_free(b2);
    }
}

void print_raw_sector_details_diff(const ADF_File* adf, uint32_t sector, const ADF_File* adf2, uint32_t sector2, int only_diff) {
    int         label_len = 22;
    int         field_len = 22;
    const char* c;

    uint8_t* b1 = Block_new_sector(SECTOR_SIZE, adf, sector);
    uint8_t* b2 = Block_new_sector(SECTOR_SIZE, adf2, sector2);
    if (b1 != NULL && b2 != NULL) {
        print_block_header_diff(adf, adf2, sector, sector2, label_len, field_len);

        print_field_label_len_nl("Data", label_len);
        print_buffers_hex_diff(b1, b2, SECTOR_SIZE, sector * SECTOR_SIZE, sector2 * SECTOR_SIZE);
    }
    if (b1) {
        free(b1);
    }
    if (b2) {
        free(b2);
    }
}

void print_block_diff_details(const ADF_File* adf, uint32_t sector, const ADF_File* adf2, uint32_t sector2, int only_diff, int block_type) {
    int sector_type = block_type != -1 ? block_type : adf_categorize_sector(adf, sector);
    int sector_type_2 = block_type != -1 ? block_type : adf_categorize_sector(adf2, sector2);

    if (sector_type == SECTOR_IS_BOOTBLOCK && sector_type_2 == SECTOR_IS_BOOTBLOCK) {
        print_bootblock_details_diff(adf, sector, adf2, sector2, only_diff);
    } else if (sector_type == SECTOR_IS_OFS_DATA && sector_type_2 == SECTOR_IS_OFS_DATA) {
        print_data_block_details_diff(adf, sector, adf2, sector2, only_diff);
    } else if (sector_type == SECTOR_IS_FFS_DATA && sector_type_2 == SECTOR_IS_FFS_DATA) {
        print_data_block_ffs_details_diff(adf, sector, adf2, sector2, only_diff);
    } else if (sector_type == SECTOR_IS_FILE_HEADER && sector_type_2 == SECTOR_IS_FILE_HEADER) {
        print_file_header_block_details_diff(adf, sector, adf2, sector2, only_diff);
    } else if (sector_type == SECTOR_IS_FILE_EXTENSION_BLOCK && sector_type_2 == SECTOR_IS_FILE_EXTENSION_BLOCK) {
        print_file_extension_block_details_diff(adf, sector, adf2, sector2, only_diff);
    } else if (sector_type == SECTOR_IS_DIR_HEADER && sector_type_2 == SECTOR_IS_DIR_HEADER) {
        print_dir_header_block_details_diff(adf, sector, adf2, sector2, only_diff);
    } else if (sector_type == SECTOR_IS_ROOTBLOCK && sector_type_2 == SECTOR_IS_ROOTBLOCK) {
        print_rootblock_block_details_diff(adf, sector, adf2, sector2, only_diff);
    } else if (sector_type == SECTOR_IS_BAM && sector_type_2 == SECTOR_IS_BAM) {
        print_bam_block_details_diff(adf, sector, adf2, sector2, only_diff, block_type > 0);
    } else if (sector_type == SECTOR_IS_DIR_HARDLINK && sector_type_2 == SECTOR_IS_DIR_HARDLINK) {
        print_hardlink_details_diff(adf, sector, adf2, sector2, SECTOR_IS_DIR_HARDLINK, only_diff);
    } else if (sector_type == SECTOR_IS_FILE_HARDLINK && sector_type_2 == SECTOR_IS_FILE_HARDLINK) {
        print_hardlink_details_diff(adf, sector, adf2, sector2, SECTOR_IS_FILE_HARDLINK, only_diff);
    } else if (sector_type == SECTOR_IS_SOFTLINK && sector_type_2 == SECTOR_IS_SOFTLINK) {
        print_softlink_details_diff(adf, sector, adf2, sector2, only_diff);
    } else if (sector_type == SECTOR_IS_DIRECTORY_CACHE && sector_type_2 == SECTOR_IS_DIRECTORY_CACHE) {
        print_dir_cache_details_diff(adf, sector, adf2, sector2, only_diff);
    } else {
        print_raw_sector_details_diff(adf, sector, adf2, sector2, only_diff);
    }
    printf("\n");
}

void adf_show_sector_details(const ADF_File* adf, vector_t* sectors, int block_type) {
    for (uint32_t sector_index = 0; sector_index < sectors->size; ++sector_index) {
        uint32_t sector = sectors->data[sector_index];
        if (!adf_is_sector_num_valid(adf, sector, 0)) {
            return;
        }
        int sector_type = block_type != -1 ? block_type : adf_categorize_sector(adf, sector);
        // if (show_verbose_messages) {
        //     log_message(LOG_ERROR, "Sector type : %d (%s)\n", sector_type, get_sector_category_name(sector_type));
        // }
        if (sector_type == SECTOR_IS_OFS_DATA) {
            print_data_block_details(adf, sector);
        } else if (sector_type == SECTOR_IS_FFS_DATA) {
            print_data_block_ffs_details(adf, sector);
        } else if (sector_type == SECTOR_IS_FILE_HEADER) {
            print_file_header_block_details(adf, sector);
        } else if (sector_type == SECTOR_IS_ROOTBLOCK) {
            print_rootblock_block_details(adf, sector);
        } else if (sector_type == SECTOR_IS_BOOTBLOCK) {
            print_bootblock_block_details(adf, sector, 0);
        } else if (sector_type == SECTOR_IS_DIR_HEADER) {
            print_dir_header_block_details(adf, sector);
        } else if (sector_type == SECTOR_IS_SOFTLINK) {
            print_softlink_block_details(adf, sector);
        } else if (sector_type == SECTOR_IS_DIR_HARDLINK) {
            print_hardlink_block_details(adf, sector, SECTOR_IS_DIR_HARDLINK);
        } else if (sector_type == SECTOR_IS_FILE_HARDLINK) {
            print_hardlink_block_details(adf, sector, SECTOR_IS_FILE_HARDLINK);
        } else if (sector_type == SECTOR_IS_DIRECTORY_CACHE) {
            print_dir_cache_block_details(adf, sector);
        } else if (sector_type == SECTOR_IS_COMMENT_BLOCK) {
            print_comment_block_details(adf, sector);
        } else if (sector_type == SECTOR_IS_BAM) {
            print_bam_block_details(adf, sector, block_type > 0);
        } else if (sector_type == SECTOR_IS_FILE_EXTENSION_BLOCK) {
            print_file_extension_block_details(adf, sector);
        } else {
            print_raw_sector_details(adf, sector);
        }
    }
}
