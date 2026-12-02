#include "search_token.h"

#include <ctype.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "blocks.h"
#include "globals.h"
#include "logs.h"
#include "utils.h"

// Token format

// Tokens = <token> | <token>+<token> - + means AND
// Token = <block>:<offset><operator><value_type><value>
// <block> = * | <block_number> | <block_type_letter>
// <block_number> = 0-1759
// <block_type_letter> = BAM_SYMBOL_*, eg. b, B, R, G, d, F, E, D, C, H, h, S
// <offset> = * | $00-$01FF
// <operator> = [=|:] | ! | > | <
// <value_type> = s | $ | l | w | b | *
// <value> = <string> | <hexadecimal> | <long> | <word> | <byte>
// <string> = string enclosed in double quotes, e.g. "test string"
// <hexadecimal> = $<hex_value>
// <long> = l$<hex_value> | l<decimal_value>
// <word> = w$<hex_value> | w<decimal_value>
// <byte> = b$<hex_value> | b<decimal_value>
// <hex_value> = [0-9a-fA-F]+

// Example tokens:
// 0:3=b$01+*:0=sIRAK+*:4!sR+880:320>b$12
//  - 0:3=b$01     - Block 0, offset 3, byte value $01
//  - *:0=sIRAK    - Wildcard block *, offset 0, string value equal "IRAK"
//  - *:*=sIRAK    - Wildcard block *, offset any, string value equal "IRAK"
//  - *:4!sR       - Wildcard block *, offset 4, string value NOT equal "R"
//  - 880:320>b$12 - Block 880, offset 320, byte value greater $12

// as search token 010.adf "*:10=l15"
// "0:3=b$01+*:0=\"IRAK\"+*:4!\"R\"+880:320>b$12"
// "0:$10=sVirus" - "Virus" string in sector 0, offset $10
// "0:16:sVirus" - "Virus" string in sector 0, offset 16
// "*:0:sIRAK" - "IRAK" string in sector 0, offset 0
// 0:3=$01+*:0=sIRAK+*:4!sR+880:320>b$12

// File Name
// fn<operator><value_type><value>
// <operator> = [=|:] | !
// <value_type> = s | w | r
// <value> = <string> | <wildcard> | <regexp>
// fn:w:Pole* | fn:s:Pole | fn:r:[P-L]ole

// File size
// fs<operator><value_type><value>
// <operator> = [=|:] | ! | > | <
// <value_type> = $ | *
// <value> = <hex> | <decimal>

// fs=$3124 | fs>2345 | fs<1234

// File tokens
// fc:<offset><operator><value_type><value>
// <offset> = * | $00-$01FF | -$03
// <operator> = [=|:] | ! | > | <
// <value_type> = s | $ | l | w | b | r |*
// <value> = <string> | <hexadecimal> | <long> | <word> | <byte> | <regexp>
// fc:0=sPP20 | fc:0=$52522000 | fc:-3=l$03000000

// fn:s=startup-sequence+fs:256+fc:*:sLoadWB

typedef struct
{
    const char* name;
    size_t      offset;
    size_t      element_size;
    size_t      element_count;
} TokenFieldDefinition;

typedef struct
{
    int                         block_type;
    const TokenFieldDefinition* fields;
    size_t                      field_count;
} TokenBlockDefinition;

#define TOKEN_FIELD_SCALAR(struct_type, field_name)                                              \
    {                                                                                            \
        #field_name, offsetof(struct_type, field_name), sizeof(((struct_type*)0)->field_name), 1 \
    }
#define TOKEN_FIELD_ARRAY(struct_type, field_name)                                                                                                                                 \
    {                                                                                                                                                                              \
        #field_name, offsetof(struct_type, field_name), sizeof(((struct_type*)0)->field_name[0]), sizeof(((struct_type*)0)->field_name) / sizeof(((struct_type*)0)->field_name[0]) \
    }

static const TokenFieldDefinition bootblock_fields[] = {
  TOKEN_FIELD_ARRAY(BootBlock, diskType),
  TOKEN_FIELD_SCALAR(BootBlock, chksum),
  TOKEN_FIELD_SCALAR(BootBlock, rootblock),
  TOKEN_FIELD_ARRAY(BootBlock, bootblock_code)};

static const TokenFieldDefinition rootblock_fields[] = {
  TOKEN_FIELD_SCALAR(RootBlock, type),
  TOKEN_FIELD_SCALAR(RootBlock, header_key),
  TOKEN_FIELD_SCALAR(RootBlock, high_seq),
  TOKEN_FIELD_SCALAR(RootBlock, ht_size),
  TOKEN_FIELD_SCALAR(RootBlock, first_data),
  TOKEN_FIELD_SCALAR(RootBlock, chksum),
  TOKEN_FIELD_ARRAY(RootBlock, ht),
  TOKEN_FIELD_SCALAR(RootBlock, bm_flag),
  TOKEN_FIELD_ARRAY(RootBlock, bm_pages),
  TOKEN_FIELD_SCALAR(RootBlock, bm_ext),
  TOKEN_FIELD_SCALAR(RootBlock, r_days),
  TOKEN_FIELD_SCALAR(RootBlock, r_mins),
  TOKEN_FIELD_SCALAR(RootBlock, r_ticks),
  TOKEN_FIELD_SCALAR(RootBlock, name_len),
  TOKEN_FIELD_ARRAY(RootBlock, diskname),
  TOKEN_FIELD_SCALAR(RootBlock, UNUSED1),
  TOKEN_FIELD_SCALAR(RootBlock, UNUSED2),
  TOKEN_FIELD_SCALAR(RootBlock, UNUSED3),
  TOKEN_FIELD_SCALAR(RootBlock, v_days),
  TOKEN_FIELD_SCALAR(RootBlock, v_mins),
  TOKEN_FIELD_SCALAR(RootBlock, v_ticks),
  TOKEN_FIELD_SCALAR(RootBlock, c_days),
  TOKEN_FIELD_SCALAR(RootBlock, c_mins),
  TOKEN_FIELD_SCALAR(RootBlock, c_ticks),
  TOKEN_FIELD_SCALAR(RootBlock, next_hash),
  TOKEN_FIELD_SCALAR(RootBlock, parent_dir),
  TOKEN_FIELD_SCALAR(RootBlock, extension),
  TOKEN_FIELD_SCALAR(RootBlock, sec_type)};

static const TokenFieldDefinition file_extension_fields[] = {
  TOKEN_FIELD_SCALAR(FileExtensionBlock, type),
  TOKEN_FIELD_SCALAR(FileExtensionBlock, header_key),
  TOKEN_FIELD_SCALAR(FileExtensionBlock, high_seq),
  TOKEN_FIELD_SCALAR(FileExtensionBlock, UNUSED1),
  TOKEN_FIELD_SCALAR(FileExtensionBlock, UNUSED2),
  TOKEN_FIELD_SCALAR(FileExtensionBlock, chksum),
  TOKEN_FIELD_ARRAY(FileExtensionBlock, data_blocks),
  TOKEN_FIELD_ARRAY(FileExtensionBlock, info),
  TOKEN_FIELD_SCALAR(FileExtensionBlock, UNUSED3),
  TOKEN_FIELD_SCALAR(FileExtensionBlock, parent),
  TOKEN_FIELD_SCALAR(FileExtensionBlock, extension),
  TOKEN_FIELD_SCALAR(FileExtensionBlock, sec_type)};

static const TokenFieldDefinition directory_header_fields[] = {
  TOKEN_FIELD_SCALAR(DirectoryHeaderBlock, type),
  TOKEN_FIELD_SCALAR(DirectoryHeaderBlock, header_key),
  TOKEN_FIELD_ARRAY(DirectoryHeaderBlock, UNUSED1),
  TOKEN_FIELD_SCALAR(DirectoryHeaderBlock, chksum),
  TOKEN_FIELD_ARRAY(DirectoryHeaderBlock, ht),
  TOKEN_FIELD_ARRAY(DirectoryHeaderBlock, UNUSED2),
  TOKEN_FIELD_SCALAR(DirectoryHeaderBlock, protect),
  TOKEN_FIELD_SCALAR(DirectoryHeaderBlock, UNUSED3),
  TOKEN_FIELD_SCALAR(DirectoryHeaderBlock, comm_len),
  TOKEN_FIELD_ARRAY(DirectoryHeaderBlock, comment),
  TOKEN_FIELD_ARRAY(DirectoryHeaderBlock, UNUSED4),
  TOKEN_FIELD_SCALAR(DirectoryHeaderBlock, days),
  TOKEN_FIELD_SCALAR(DirectoryHeaderBlock, mins),
  TOKEN_FIELD_SCALAR(DirectoryHeaderBlock, ticks),
  TOKEN_FIELD_SCALAR(DirectoryHeaderBlock, name_len),
  TOKEN_FIELD_ARRAY(DirectoryHeaderBlock, dirname),
  TOKEN_FIELD_ARRAY(DirectoryHeaderBlock, UNUSED5),
  TOKEN_FIELD_SCALAR(DirectoryHeaderBlock, next_link),
  TOKEN_FIELD_ARRAY(DirectoryHeaderBlock, UNUSED6),
  TOKEN_FIELD_SCALAR(DirectoryHeaderBlock, hash_chain),
  TOKEN_FIELD_SCALAR(DirectoryHeaderBlock, parent),
  TOKEN_FIELD_SCALAR(DirectoryHeaderBlock, extension),
  TOKEN_FIELD_SCALAR(DirectoryHeaderBlock, sec_type)};

static const TokenFieldDefinition file_header_fields[] = {
  TOKEN_FIELD_SCALAR(FileHeaderBlock, type),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, header_key),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, high_seq),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, data_size),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, first_data),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, chksum),
  TOKEN_FIELD_ARRAY(FileHeaderBlock, data_blocks),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, UNUSED1),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, UID),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, GID),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, protect),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, byte_size),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, comm_len),
  TOKEN_FIELD_ARRAY(FileHeaderBlock, comment),
  TOKEN_FIELD_ARRAY(FileHeaderBlock, UNUSED2),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, days),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, mins),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, ticks),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, name_len),
  TOKEN_FIELD_ARRAY(FileHeaderBlock, filename),
  TOKEN_FIELD_ARRAY(FileHeaderBlock, UNUSED3),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, UNUSED4),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, real_entry),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, next_link),
  TOKEN_FIELD_ARRAY(FileHeaderBlock, UNUSED5),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, hash_chain),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, parent),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, extension),
  TOKEN_FIELD_SCALAR(FileHeaderBlock, sec_type)};

static const TokenFieldDefinition ofs_data_fields[] = {
  TOKEN_FIELD_SCALAR(DataBlockOFS, type),
  TOKEN_FIELD_SCALAR(DataBlockOFS, header_key),
  TOKEN_FIELD_SCALAR(DataBlockOFS, seq_num),
  TOKEN_FIELD_SCALAR(DataBlockOFS, data_size),
  TOKEN_FIELD_SCALAR(DataBlockOFS, next_data),
  TOKEN_FIELD_SCALAR(DataBlockOFS, chksum),
  TOKEN_FIELD_ARRAY(DataBlockOFS, data)};

static const TokenFieldDefinition ffs_data_fields[] = {
  TOKEN_FIELD_ARRAY(DataBlockFFS, data)};

static const TokenFieldDefinition directory_cache_fields[] = {
  TOKEN_FIELD_SCALAR(DirectoryCacheBlock, type),
  TOKEN_FIELD_SCALAR(DirectoryCacheBlock, header_key),
  TOKEN_FIELD_SCALAR(DirectoryCacheBlock, parent),
  TOKEN_FIELD_SCALAR(DirectoryCacheBlock, records_nb),
  TOKEN_FIELD_SCALAR(DirectoryCacheBlock, next_dirc),
  TOKEN_FIELD_SCALAR(DirectoryCacheBlock, chksum)};

static const TokenFieldDefinition bitmap_fields[] = {
  TOKEN_FIELD_SCALAR(BitmapAllocationBlock, chksum),
  TOKEN_FIELD_ARRAY(BitmapAllocationBlock, map)};

static const TokenFieldDefinition hard_link_fields[] = {
  TOKEN_FIELD_SCALAR(HardLink, type),
  TOKEN_FIELD_SCALAR(HardLink, header_key),
  TOKEN_FIELD_ARRAY(HardLink, UNUSED1),
  TOKEN_FIELD_SCALAR(HardLink, chksum),
  TOKEN_FIELD_ARRAY(HardLink, UNUSED2),
  TOKEN_FIELD_SCALAR(HardLink, protect),
  TOKEN_FIELD_SCALAR(HardLink, UNUSED3),
  TOKEN_FIELD_SCALAR(HardLink, comm_len),
  TOKEN_FIELD_ARRAY(HardLink, comment),
  TOKEN_FIELD_ARRAY(HardLink, UNUSED4),
  TOKEN_FIELD_SCALAR(HardLink, days),
  TOKEN_FIELD_SCALAR(HardLink, mins),
  TOKEN_FIELD_SCALAR(HardLink, ticks),
  TOKEN_FIELD_SCALAR(HardLink, name_len),
  TOKEN_FIELD_ARRAY(HardLink, name),
  TOKEN_FIELD_SCALAR(HardLink, UNUSED5),
  TOKEN_FIELD_SCALAR(HardLink, real_entry),
  TOKEN_FIELD_SCALAR(HardLink, next_link),
  TOKEN_FIELD_ARRAY(HardLink, UNUSED6),
  TOKEN_FIELD_SCALAR(HardLink, hash_chain),
  TOKEN_FIELD_SCALAR(HardLink, parent),
  TOKEN_FIELD_SCALAR(HardLink, UNUSED7),
  TOKEN_FIELD_SCALAR(HardLink, sec_type)};

static const TokenFieldDefinition soft_link_fields[] = {
  TOKEN_FIELD_SCALAR(SoftLink, type),
  TOKEN_FIELD_SCALAR(SoftLink, header_key),
  TOKEN_FIELD_ARRAY(SoftLink, UNUSED1),
  TOKEN_FIELD_SCALAR(SoftLink, chksum),
  TOKEN_FIELD_ARRAY(SoftLink, symbolic_name),
  TOKEN_FIELD_ARRAY(SoftLink, UNUSED2),
  TOKEN_FIELD_SCALAR(SoftLink, protect),
  TOKEN_FIELD_SCALAR(SoftLink, comm_len),
  TOKEN_FIELD_ARRAY(SoftLink, comment),
  TOKEN_FIELD_ARRAY(SoftLink, UNUSED3),
  TOKEN_FIELD_SCALAR(SoftLink, days),
  TOKEN_FIELD_SCALAR(SoftLink, mins),
  TOKEN_FIELD_SCALAR(SoftLink, ticks),
  TOKEN_FIELD_SCALAR(SoftLink, name_len),
  TOKEN_FIELD_ARRAY(SoftLink, slname),
  TOKEN_FIELD_ARRAY(SoftLink, UNUSED4),
  TOKEN_FIELD_SCALAR(SoftLink, hash_chain),
  TOKEN_FIELD_SCALAR(SoftLink, parent),
  TOKEN_FIELD_SCALAR(SoftLink, UNUSED5),
  TOKEN_FIELD_SCALAR(SoftLink, sec_type)};

static const TokenBlockDefinition token_block_definitions[] = {
  {SECTOR_IS_BOOTBLOCK, bootblock_fields, sizeof(bootblock_fields) / sizeof(bootblock_fields[0])},
  {SECTOR_IS_ROOTBLOCK, rootblock_fields, sizeof(rootblock_fields) / sizeof(rootblock_fields[0])},
  {SECTOR_IS_FILE_EXTENSION_BLOCK, file_extension_fields, sizeof(file_extension_fields) / sizeof(file_extension_fields[0])},
  {SECTOR_IS_DIR_HEADER, directory_header_fields, sizeof(directory_header_fields) / sizeof(directory_header_fields[0])},
  {SECTOR_IS_FILE_HEADER, file_header_fields, sizeof(file_header_fields) / sizeof(file_header_fields[0])},
  {SECTOR_IS_OFS_DATA, ofs_data_fields, sizeof(ofs_data_fields) / sizeof(ofs_data_fields[0])},
  {SECTOR_IS_FFS_DATA, ffs_data_fields, sizeof(ffs_data_fields) / sizeof(ffs_data_fields[0])},
  {SECTOR_IS_DIRECTORY_CACHE, directory_cache_fields, sizeof(directory_cache_fields) / sizeof(directory_cache_fields[0])},
  {SECTOR_IS_BAM, bitmap_fields, sizeof(bitmap_fields) / sizeof(bitmap_fields[0])},
  {SECTOR_IS_BAM_EXTENSION, bitmap_fields, sizeof(bitmap_fields) / sizeof(bitmap_fields[0])},
  {SECTOR_IS_DIR_HARDLINK, hard_link_fields, sizeof(hard_link_fields) / sizeof(hard_link_fields[0])},
  {SECTOR_IS_FILE_HARDLINK, hard_link_fields, sizeof(hard_link_fields) / sizeof(hard_link_fields[0])},
  {SECTOR_IS_SOFTLINK, soft_link_fields, sizeof(soft_link_fields) / sizeof(soft_link_fields[0])}};

static const TokenFieldDefinition* find_token_field(int block_type, const char* name, size_t name_length) {
    for (size_t block_index = 0; block_index < sizeof(token_block_definitions) / sizeof(token_block_definitions[0]); block_index++) {
        const TokenBlockDefinition* block_definition = &token_block_definitions[block_index];
        if (block_definition->block_type != block_type) continue;

        for (size_t field_index = 0; field_index < block_definition->field_count; field_index++) {
            const TokenFieldDefinition* field = &block_definition->fields[field_index];
            if (strlen(field->name) == name_length && strncmp(field->name, name, name_length) == 0) return field;
        }
    }
    return NULL;
}

static int parse_named_token_offset(const char* input, int block_type, int* offset) {
    const char* ptr = input;
    const char* name_start = ptr;
    size_t      name_length;
    size_t      index = 0;

    while (isalnum((unsigned char)*ptr) || *ptr == '_') ptr++;
    name_length = (size_t)(ptr - name_start);
    if (name_length == 0) {
        log_message(LOG_ERROR, "Invalid field name\n");
        return -1;
    }

    const TokenFieldDefinition* field = find_token_field(block_type, name_start, name_length);
    if (!field) {
        log_message(LOG_ERROR, "Unknown field '%.*s' for block type %c\n", (int)name_length, name_start, get_slug_by_block_type(block_type));
        return -1;
    }

    if (*ptr == '[') {
        const char*   index_start = ++ptr;
        char*         index_end;
        unsigned long parsed_index;

        if (!isdigit((unsigned char)*index_start)) {
            log_message(LOG_ERROR, "Invalid index for field '%.*s'\n", (int)name_length, name_start);
            return -1;
        }
        parsed_index = strtoul(index_start, &index_end, 10);
        if (*index_end != ']') {
            log_message(LOG_ERROR, "Invalid index for field '%.*s'\n", (int)name_length, name_start);
            return -1;
        }
        index = (size_t)parsed_index;
        ptr = index_end + 1;
    }

    if (index >= field->element_count) {
        log_message(LOG_ERROR, "Index %zu is out of range for field '%.*s'\n", index, (int)name_length, name_start);
        return -1;
    }

    *offset = (int)(field->offset + index * field->element_size);
    return (int)(ptr - input);
}

// Function to parse a single token and populate the Token struct
static bool token_continues_with_token(const char* value) {
    if (*value == '*' || *value == 'f') return value[1] == ':' || value[1] == 'n' || value[1] == 'c';
    if (isdigit((unsigned char)*value)) {
        while (isdigit((unsigned char)*value)) value++;
        return *value == ':';
    }
    return isalpha((unsigned char)*value) && value[1] == ':';
}

static const char* find_regex_token_end(const char* value) {
    if (*value == '"') {
        const char* ptr = value + 1;
        while (*ptr) {
            if (*ptr == '\\' && ptr[1]) {
                ptr += 2;
                continue;
            }
            if (*ptr == '"') return ptr + 1;
            ptr++;
        }
        return NULL;
    }

    const char* ptr = value;
    while (*ptr) {
        if (*ptr == '\\' && ptr[1]) {
            ptr += 2;
            continue;
        }
        if ((*ptr == '+' || *ptr == '|') && token_continues_with_token(ptr + 1)) {
            return ptr;
        }
        ptr++;
    }
    return ptr;
}

static int copy_regex_token_value(const char* input, const char* value, Token* token) {
    const char* end = find_regex_token_end(value);
    if (!end || end == value || (end == value + 1 && value[0] == '"')) {
        log_message(LOG_ERROR, "Empty or unterminated regular expression\n");
        return -1;
    }

    const char* pattern_start = value;
    const char* pattern_end = end;
    if (value[0] == '"') {
        pattern_start++;
        pattern_end--;
    }
    token->data_length = (size_t)(pattern_end - pattern_start);
    token->data = (uint8_t*)malloc(token->data_length + 1);
    if (!token->data) {
        log_message(LOG_ERROR, "Memory allocation failed for regular expression\n");
        return -1;
    }
    memcpy(token->data, pattern_start, token->data_length);
    token->data[token->data_length] = '\0';
    return (int)(end - input);
}

static int parse_file_name_regex_token(const char* input, Token* token) {
    const char* ptr = input + 2;
    if (*ptr != '=' && *ptr != ':' && *ptr != '!') {
        log_message(LOG_ERROR, "Invalid fn operator '%c'\n", *ptr);
        return -1;
    }
    token->target = TOKEN_TARGET_FILE_NAME;
    token->operator= * ptr == ':' ? '=' : * ptr;
    ptr++;
    if (*ptr != 'r') {
        log_message(LOG_ERROR, "fn supports only regexp value type 'r'\n");
        return -1;
    }
    token->value_type = 'r';
    ptr++;
    if (*ptr == ':') ptr++;

    int consumed = copy_regex_token_value(input, ptr, token);
    if (consumed < 0) return -1;
    if (!search_pattern_init(&token->pattern_matcher, (const char*)token->data, true, true)) {
        log_message(LOG_ERROR, "Invalid fn regular expression '%s'\n", token->data);
        free(token->data);
        token->data = NULL;
        return -1;
    }
    return consumed;
}

static int parse_file_content_regex_token(const char* input, Token* token) {
    const char*   ptr = input + 3;
    char*         end = NULL;
    bool          negative = false;
    unsigned long offset_value;

    if (*ptr == '*') {
        token->offset = OFFSET_NOT_SET;
        ptr++;
    } else {
        if (*ptr == '-') {
            negative = true;
            token->offset_from_end = true;
            ptr++;
        }
        if (*ptr == '$') {
            ptr++;
            offset_value = strtoul(ptr, &end, 16);
        } else {
            offset_value = strtoul(ptr, &end, 10);
        }
        if (end == ptr || offset_value > (unsigned long)INT_MAX) {
            log_message(LOG_ERROR, "Invalid fc offset\n");
            return -1;
        }
        token->offset = negative ? -(int)offset_value : (int)offset_value;
        ptr = end;
    }

    if (*ptr != '=' && *ptr != ':' && *ptr != '!') {
        log_message(LOG_ERROR, "Invalid fc operator '%c'\n", *ptr);
        return -1;
    }
    token->operator= * ptr == ':' ? '=' : * ptr;
    ptr++;
    if (*ptr != 'r') {
        log_message(LOG_ERROR, "fc supports only regexp value type 'r'\n");
        return -1;
    }
    token->value_type = 'r';
    token->target = TOKEN_TARGET_FILE_CONTENT;
    ptr++;
    if (*ptr == ':') ptr++;

    int consumed = copy_regex_token_value(input, ptr, token);
    if (consumed < 0) return -1;
    if (!search_pattern_init(&token->pattern_matcher, (const char*)token->data, true, true)) {
        log_message(LOG_ERROR, "Invalid fc regular expression '%s'\n", token->data);
        free(token->data);
        token->data = NULL;
        return -1;
    }
    return consumed;
}

int parse_single_token(const char* input, Token* token) {
    memset(token, 0, sizeof(*token));
    const char* ptr = input;
    char        buf[256] = {0};

    if (strncmp(ptr, "fn", 2) == 0) return parse_file_name_regex_token(input, token);
    if (strncmp(ptr, "fc:", 3) == 0) return parse_file_content_regex_token(input, token);

    // Parse block number
    if (*ptr == '*') {
        token->block = TOKEN_BLOCK_TYPE_ALL_SECTORS;       // * for all blocks
        token->block_type = TOKEN_BLOCK_TYPE_ALL_SECTORS;  // Wildcard block
        ptr++;
    } else if (isdigit(*ptr)) {
        token->block_type = TOKEN_BLOCK_TYPE_SECTOR;  // Specific block type
        token->block = strtol(ptr, (char**)&ptr, 10);
    } else if (isalpha(*ptr)) {
        // Allow to use block type letters
        token->block_type = TOKEN_BLOCK_TYPE_BLOCKTYPE;  // Letter block type
        // use get_block_type_by_slug to convert letter to block type
        // get_block_type_by_slug expects null-terminated string
        char* ptr_end = buf;
        *ptr_end++ = *ptr;  // Copy the letter to buf
        *ptr_end = '\0';    // Null-terminate the string
        // Convert letter to block type
        token->block = get_block_type_by_slug(buf);
        if (token->block < 0) {
            // If the block type is not recognized, set it to -1
            log_message(LOG_ERROR, "Invalid block type slug '%c'\n", *ptr);
            token->block = -1;  // Wildcard for letter block types
        }
        ptr++;
    } else {
        log_message(LOG_ERROR, "Invalid block number '%c'\n", *ptr);
        return -1;  // Invalid block number
    }

    if (show_verbose_messages) {
        printf("Block: %d\n", token->block);
    }

    // Expect ':'
    if (*ptr != ':') {
        log_message(LOG_ERROR, "Separator missing, instead '%c' found\n", *ptr);
        return -1;
    }
    ptr++;

    // Parse offset
    if (*ptr == '*') {
        token->offset = OFFSET_NOT_SET;  // * to search in sector
        ptr++;
    } else if (*ptr == '$') {
        ptr++;
        token->offset = (int)strtoul(ptr, NULL, 16);
        while (isxdigit(*ptr)) ptr++;
    } else if (isdigit(*ptr)) {
        token->offset = strtol(ptr, (char**)&ptr, 10);
    } else if (isalpha((unsigned char)*ptr) || *ptr == '_') {
        int consumed = parse_named_token_offset(ptr, token->block, &token->offset);
        if (consumed < 0) return -1;
        ptr += consumed;
    } else {
        log_message(LOG_ERROR, "Invalid offset '%c'\n", *ptr);
        return -1;  // Invalid offset
    }

    if (show_verbose_messages) {
        printf("Offset: %d\n", token->offset);
    }

    // Parse operator
    if (*ptr == '=' || *ptr == '!' || *ptr == '>' || *ptr == '<' || *ptr == ':') {
        if (*ptr == ':') {
            token->operator= '=';
        } else {
            token->operator=(*ptr);
        }
        ptr++;
    } else {
        log_message(LOG_ERROR, "Invalid operator '%c'\n", *ptr);
        return -1;  // Invalid operator
    }

    // Parse value
    if (*ptr == '*') {
        // None
        token->value_type = '*';
        token->data = NULL;
        ptr++;
    } else if (*ptr == 's') {
        // String value
        token->value_type = 's';
        ptr++;
        char* str_start = buf;
        while (*ptr != '+' && *ptr != '|' && *ptr != '\0' && *ptr != '\"') {
            *str_start++ = *ptr++;
        }
        *str_start = '\0';

        token->data_length = strlen(buf);
        token->data = malloc(token->data_length + 1);
        if (!token->data) {
            log_message(LOG_ERROR, "Memory allocation failed for string token\n");
            return -1;
        }
        strcpy(token->data, buf);

        if (show_verbose_messages) {
            printf("Value (string): %s\n", token->data);
        }
    } else if (*ptr == '$') {
        // Hexadecimal value
        token->value_type = 'h';
        ptr++;
        char* data_start = buf;
        while (*ptr != '+' && *ptr != '|' && *ptr != '\0') {
            *data_start++ = *ptr++;
        }
        *data_start = '\0';

        size_t binary_size;
        token->data = (uint8_t*)malloc(256 + 1);

        hex_to_bin_lut(buf, token->data, strlen(buf), &binary_size);
        token->data_length = binary_size;

        if (show_verbose_messages) {
            printf("Value (hex)(len: %d):", token->data_length);
            print_buffer_as_hex_bytes(mem_buffer_borrow((uint8_t*)token->data, token->data_length));
            printf("\n");
        }
        // while (isxdigit(*ptr)) ptr++;
    } else if (*ptr == 'l') {
        // Long value
        token->value_type = 'l';
        ptr++;
        if (*ptr == '$') {
            ptr++;
            token->long_value = hex_string_to_int(ptr);
            while (isxdigit(*ptr)) ptr++;
        } else {
            token->long_value = atol(ptr);
            while (isdigit(*ptr)) ptr++;
        }
        if (show_verbose_messages) {
            printf("Value (long): %08lx\n", token->long_value);
        }
    } else if (*ptr == 'w') {
        // Word value
        token->value_type = 'w';
        ptr++;
        if (*ptr == '$') {
            ptr++;
            token->word_value = (unsigned short)hex_string_to_int(ptr);
            while (isxdigit(*ptr)) ptr++;
        } else {
            token->word_value = (unsigned short)strtol(ptr, (char**)&ptr, 10);
            while (isdigit(*ptr)) ptr++;
        }
        if (show_verbose_messages) {
            printf("Value (word): %hhx\n", token->word_value);
        }
    } else if (*ptr == 'b') {
        // Byte value
        token->value_type = 'b';
        ptr++;
        if (*ptr == '$') {
            ptr++;
            token->byte_value = (unsigned char)hex_string_to_int(ptr);
            while (isxdigit(*ptr)) ptr++;
        } else {
            token->byte_value = (unsigned char)strtol(ptr, (char**)&ptr, 10);
            while (isdigit(*ptr)) ptr++;
        }
        if (show_verbose_messages) {
            printf("Value (byte): %x\n", token->byte_value);
        }
    } else {
        log_message(LOG_ERROR, "Invalid value '%c' found", *ptr);
        return -1;  // Invalid value
    }

    return ptr - input;  // Return the number of characters consumed
}

// Function to parse the entire token string
int parse_tokens(const char* input, Token* tokens, int max_tokens) {
    init_hex_lut();
    int         token_count = 0;
    const char* ptr = input;

    while (*ptr != '\0' && token_count < max_tokens) {
        int consumed = parse_single_token(ptr, &tokens[token_count]);
        if (consumed < 0) {
            fprintf(stderr, "Error parsing token at: %s\n", ptr);
            free_tokens(tokens, token_count);
            return -1;
        }

        token_count++;
        ptr += consumed;

        // Skip '+' between tokens
        if (*ptr == '+') {
            tokens[token_count - 1].next_token_operator = TOKEN_OPERATOR_AND;  // Set token type to AND
            ptr++;
        } else if (*ptr == '|') {
            tokens[token_count - 1].next_token_operator = TOKEN_OPERATOR_OR;  // Set token type to OR
            ptr++;
        } else {
            tokens[token_count - 1].next_token_operator = TOKEN_OPERATOR_NONE;  // Set token type to no operator
        }
    }

    if (show_verbose_messages) {
        printf("Parsed %d tokens\n", token_count);
        for (int i = 0; i < token_count; i++) {
            printf("Token %d: Block: %d, Offset: %d, Operator: %c, Value Type: %c, Data Length: %zu, Token Operator Type: %s\n",
                   i, tokens[i].block, tokens[i].offset, tokens[i].operator, tokens[i].value_type, tokens[i].data_length,
                   tokens[i].next_token_operator == 1 ? "OR" : (tokens[i].next_token_operator == 0 ? "AND" : "NONE"));
            if (tokens[i].data) {
                printf("Data: ");
                print_buffer_as_hex_bytes(mem_buffer_borrow((uint8_t*)tokens[i].data, tokens[i].data_length));
                printf("\n");
            }
        }
    }

    return token_count;
}

void free_tokens(Token* tokens, int tokens_count) {
    for (int i = 0; i < tokens_count; i++) {
        if ((tokens[i].value_type == 's' || tokens[i].value_type == 'h' || tokens[i].value_type == 'r') && tokens[i].data) {
            free(tokens[i].data);
            tokens[i].data = NULL;
        }
    }
}
