#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../utils/adf_links.h"
#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/search_token.h"
#include "../utils/search_engine.h"
#include "../archives/archive_adapter.h"
#include "../utils/pl_enc.h"
#include "../utils/color.h"
#include "../utils/utils.h"
#include "../utils/utils-file.h"
#include "../hashes/crc32.h"

// #include "../entities/extension_count.h"

#include "command.h"

#define CMD_SEARCH "search"
#define CMD_SEARCH_PARAMS                                              \
    "<hex|string> <adf_pattern> <hex|string>\n"                        \
    "            token <adf_pattern> <token_query|token_query_file>\n" \
    "            file <adf_pattern> [--file-name=<pattern>|--file-name-regex=<regex>] [--file-size=<number>|<min>-<max>] [--disk-name=<pattern>|--disk-name-regex=<regex>] [--file-content=<string>|--file-content-regex=<regex>|--file-content-hex=<hex_data>] [--file-content-offset=<start>|--file-content-range=<start>-<end>] [--file-crc32=<hex_crc32>] [--case-insensitive|-i] [--collect-adfs=<dir>] [--collect-files=<dir>]"
#define CMD_SEARCH_DESC "Search for sectors which contains given string/hex or files matching given parameters (name, size, content)"
#define CMD_SEARCH_PARAMS_VALUES                                                                                                \
    "  " PARAM_STRING_HEX_TYPE                                                                                                  \
    "  file = search for file (filename, length, content switches)\n"                                                           \
    "  " PARAM_ADF_PATTERN                                                                                                      \
    "  " PARAM_STRING_HEX                                                                                                       \
    "  token_query = search for tokens in ADF file (<block>:<offset><operator><value_type><value>, see manual for more info)\n" \
    "  fn:r:<regex> = match file names; fc:<offset>:r<regex> = match file contents\n"                                           \
    "  token_query_file = path to file with token(s)\n"                                                                         \
    "  --file-name=<string_wildcard> = find for file which contains <string> in file/dir name\n"                                \
    "  --file-name-regex=<regex> = find for file whose name matches <regex>\n"                                                  \
    "  --file-size=<number>|<min>-<max> = find for file whose size equals <number> or is within the inclusive range\n"          \
    "  --disk-name=<string_wildcard> = find for ADFs with given Disk Name\n"                                                    \
    "  --disk-name-regex=<regex> = find for ADFs whose Disk Name matches <regex>\n"                                             \
    "  --file-content=<string> = find string <query> in file contents, e.g. mathtrans 31.64\n"                                  \
    "  --file-content-regex=<regex> = find a regular expression in file contents\n"                                             \
    "  --file-content-hex=<hex_data> = find hex data in file contents. e.g. 00 FF\n"                                            \
    "  --file-content-offset=<start> = search file contents from byte offset <start>\n"                                         \
    "  --file-content-range=<start>-<end> = search file contents in byte range [start, end)\n"                                  \
    "  --case-insensitive, -i = search case insensitive\n"                                                                      \
    "  --file-crc32=<hex_crc32> = search for file with given CRC32 value\n"                                                     \
    "  --collect-adfs=<dir> = collect matching ADFs in given directory\n"                                                       \
    "  --collect-files=<dir> = collect all matching files in given directory\n"                                                 \
    "  --recursive = search inside subdirectories\n"                                                                            \
    "  --archive-debug = show 7-Zip/plugin loading diagnostics\n"                                                               \
    "  --no-archive-plugins = disable external 7-Zip format plugins\n"                                                          \
    "  --archive-exts=<list> = add container extensions to automatic probing (comma/semicolon separated)\n"                     \
    "  --no-archive-exts=<list> = do not probe matching extensions as containers; takes precedence\n"                           \
    "  --scan-all-files = probe every file as a potential container\n"                                                          \
    "  --search-debug = show debug informations for search command (processed files, etc)\n"

#define CMD_SEARCH_EXAMPLE                                                                                                                                                               \
    "  " CMD_SEARCH                                                                                                                                                                      \
    " string disk.adf PARADOX = find sectors containing PARADOX string\n"                                                                                                                \
    "  " CMD_SEARCH                                                                                                                                                                      \
    " hex disk.adf \"4B 52 5A 59\" = find sectors with given hex value\n"                                                                                                                \
    "  " CMD_SEARCH                                                                                                                                                                      \
    " token disk.adf \"0:3=$01\" = find disks with value $01 at offset $03 in bootblock (sector 0)\n"                                                                                    \
    "  " CMD_SEARCH                                                                                                                                                                      \
    " token disk.adf valid_bitmap.token = find disks with tokens defined in file valid_bitmap.token\n"                                                                                   \
    "  " CMD_SEARCH                                                                                                                                                                      \
    " file disk.adf --file-name=icon.library --file-size=5688 --file-content=\"(22 Jun 1988)\" = find file with name icon.library, size 5688 and content containing \"(22 Jun 1988)\"\n" \
    "  " CMD_SEARCH                                                                                                                                                                      \
    " file disk.adf --file-size=1000-6000 = find files whose size is between 1000 and 6000 bytes\n"                                                                                      \
    "  " CMD_SEARCH                                                                                                                                                                      \
    " file disk.adf --file-name=\"s/startup-sequence\" --file-content=\"Cracked by)\" = find file with name startup-sequence and content containing \"Cracked by)\"\n"

#ifdef __linux__
#undef CMD_SEARCH_PARAMS
#undef CMD_SEARCH_PARAMS_VALUES
#define CMD_SEARCH_PARAMS "<string|hex|token> <input> <query> | file <input> <filters>"
#define CMD_SEARCH_PARAMS_VALUES                                                                                              \
    "  input = file, directory or quoted filename pattern (ADF, EADF, DMS, LZX, PP)\n"                                        \
    "  file filters: --file-name, --file-name-regex, --file-size, --file-crc32, --disk-name, --disk-name-regex,\n"            \
    "                --file-content, --file-content-hex, --file-content-regex, --file-content-offset, --file-content-range\n" \
    "  --case-insensitive (-i) applies to name and regex filters; byte queries match exactly\n"                               \
    "  --recursive descends into real directories, not symlinks; --search-debug reports scanned files\n"                      \
    "  Read-only: --collect-adfs and --collect-files are unavailable; no external archive plugins.\n"
#endif

// [0][1]    [2]          [3]   [4]
// as search <hex|string> <adf> <hex|string>"
#define CMD_SEARCH_ADF_PARAM_INDEX 3
#define CMD_SEARCH_MIN_PARAMS_COUNT 5

typedef enum
{
    AND,
    OR,
    NONE
} TokenOperator;

// Declare global variables
FileSearchArguments searchParams = {0};
Token               tokens[MAX_TOKENS];
int                 token_count = 0;
CommandStats        command_stats = {0};
SearchContext       g_search_ctx = {0};

static bool parse_file_size_value(const char* text, size_t* value) {
    char* endptr;
    long  parsed;

    if (!text || !text[0] || text[0] == '-') return false;

    errno = 0;
    parsed = strtol(text, &endptr, 10);
    if (errno == ERANGE || *endptr != '\0' || parsed < 0) return false;

    *value = (size_t)parsed;
    return true;
}

static int parse_file_size_argument(char** params, int* params_count, bool* present) {
    char* value = NULL;
    char* separator;
    bool  valid;

    *present = parse_string_argument(params, params_count, "--file-size", &value);
    if (!*present) return ERRORLEVEL_OK;

    separator = value ? strchr(value, '-') : NULL;
    if (separator) {
        *separator = '\0';
        valid = parse_file_size_value(value, &searchParams.file_size_min) &&
                parse_file_size_value(separator + 1, &searchParams.file_size_max) &&
                searchParams.file_size_min <= searchParams.file_size_max;
    } else {
        valid = parse_file_size_value(value, &searchParams.file_size_min);
        searchParams.file_size_max = searchParams.file_size_min;
    }

    free(value);
    if (!valid) {
        log_message(LOG_ERROR, "Invalid --file-size value. Use <number> or <min>-<max>.\n");
        return ERRORLEVEL_BAD_PARAMS;
    }
    return ERRORLEVEL_OK;
}

static bool parse_file_content_offset(const char* text, size_t* value) {
    size_t       parsed = 0;
    unsigned int base = 10;

    if (!text || !text[0] || text[0] == '-') return false;

    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        base = 16;
        text += 2;
        if (!text[0]) return false;
    }

    while (*text) {
        unsigned int digit;
        if (*text >= '0' && *text <= '9') {
            digit = (unsigned int)(*text - '0');
        } else if (*text >= 'a' && *text <= 'f') {
            digit = (unsigned int)(*text - 'a') + 10;
        } else if (*text >= 'A' && *text <= 'F') {
            digit = (unsigned int)(*text - 'A') + 10;
        } else {
            return false;
        }
        if (digit >= base || parsed > (SIZE_MAX - digit) / base) return false;
        parsed = parsed * base + digit;
        ++text;
    }

    *value = parsed;
    return true;
}

static int parse_file_content_range_arguments(char** params, int* params_count) {
    char* offset = NULL;
    char* range = NULL;
    bool  has_offset = parse_string_argument(params, params_count, "--file-content-offset", &offset);
    bool  has_range = parse_string_argument(params, params_count, "--file-content-range", &range);
    bool  valid = true;

    if (has_offset && has_range) {
        log_message(LOG_ERROR, "--file-content-offset and --file-content-range are mutually exclusive.\n");
        valid = false;
    } else if (has_offset) {
        valid = parse_file_content_offset(offset, &searchParams.file_content_range_start);
        searchParams.file_content_range_end = SIZE_MAX;
    } else if (has_range) {
        char* separator = strchr(range, '-');
        if (!separator) {
            valid = false;
        } else {
            *separator = '\0';
            valid = parse_file_content_offset(range, &searchParams.file_content_range_start) &&
                    parse_file_content_offset(separator + 1, &searchParams.file_content_range_end) &&
                    searchParams.file_content_range_start < searchParams.file_content_range_end;
        }
    }

    if (offset) free(offset);
    if (range) free(range);
    if (!valid) {
        if (!(has_offset && has_range)) {
            log_message(LOG_ERROR, "Invalid file-content range. Use <start> or <start>-<end>.\n");
        }
        return ERRORLEVEL_BAD_PARAMS;
    }

    searchParams.file_content_range_set = has_offset || has_range;
    return ERRORLEVEL_OK;
}

static bool compare_numeric_token_value(uint32_t actual, uint32_t expected, char operator) {
    switch (operator) {
        case '=':
            return actual == expected;
        case '!':
            return actual != expected;
        case '>':
            return actual > expected;
        case '<':
            return actual < expected;
        default:
            return false;
    }
}

static size_t token_value_size(const Token* token) {
    switch (token->value_type) {
        case 's':
        case 'h':
            return token->data_length;
        case 'l':
            return sizeof(uint32_t);
        case 'w':
            return sizeof(uint16_t);
        case 'b':
            return sizeof(uint8_t);
        default:
            return 0;
    }
}

static bool token_operator_is_supported(const Token* token) {
    if (token->value_type == 'b' || token->value_type == 'w' || token->value_type == 'l') {
        return token->operator== '=' || token->operator== '!' || token->operator== '>' || token->operator== '<';
    }
    if (token->value_type == 's' || token->value_type == 'h') {
        return token->operator== '=' || token->operator== '!';
    }
    return token->value_type == '*' && token->operator== '=';
}

int validate_token_against_adf(Token* tokens, int i, ADF_File* adf) {
    Token* token = &tokens[i];
    bool   has_offset = token->offset != OFFSET_NOT_SET;

    if (!token_operator_is_supported(token)) {
        log_message(LOG_ERROR, "Unsupported operator '%c' for token %d\n", token->operator, i);
        return ERRORLEVEL_BAD_PARAMS;
    }

    if (token->block_type == TOKEN_BLOCK_TYPE_SECTOR &&
        (token->block < 0 || token->block >= adf->num_sectors)) {
        log_message(LOG_ERROR, "Invalid block number %d for token %d\n", token->block, i);
        return ERRORLEVEL_BAD_PARAMS;
    }
    if (token->block_type == TOKEN_BLOCK_TYPE_BLOCKTYPE && token->block < 0) {
        log_message(LOG_ERROR, "Invalid block type for token %d\n", i);
        return ERRORLEVEL_BAD_PARAMS;
    }

    if (has_offset && (token->offset < 0 || token->offset >= SECTOR_SIZE)) {
        log_message(LOG_ERROR, "Invalid offset %d for token %d\n", token->offset, i);
        return ERRORLEVEL_BAD_PARAMS;
    }

    if (has_offset && token_value_size(token) > (size_t)(SECTOR_SIZE - token->offset)) {
        log_message(LOG_ERROR, "Token %d value exceeds sector size\n", i);
        return ERRORLEVEL_BAD_PARAMS;
    }

    // check if adf size is within bounds
    if (token->block_type == TOKEN_BLOCK_TYPE_SECTOR && has_offset &&
        token->block * SECTOR_SIZE + token->offset >= adf->filesize) {
        log_message(LOG_ERROR, "Token %d exceeds ADF file size\n", i);
        return ERRORLEVEL_BAD_PARAMS;
    }
    return FN_OK;
}

int match_string(ADF_File* adf, Token* token, int sector, size_t* total_matches) {
    int  match_offset = token->offset;
    bool equal;

    if (token->offset == OFFSET_NOT_SET) {
        match_offset = adf_search_sector_with_offset(&adf->data[sector * SECTOR_SIZE], token->data, token->data_length);
        equal = match_offset != -1;
    } else {
        char* sector_data = (char*)&adf->data[sector * SECTOR_SIZE + token->offset];
        equal = strncmp(sector_data, (char*)token->data, token->data_length) == 0;
    }

    bool matched = token->operator== '=' ? equal : token->operator== '!' && !equal;
    if (!matched) return -1;

    print_sector(sector, *total_matches, PRINT_MODE_SECTOR, "%sMatch (%s) found at offset %d%s\n", C_GOOD, (char*)token->data, match_offset < 0 ? 0 : match_offset, C_RST);
    (*total_matches)++;
    return match_offset < 0 ? 0 : match_offset;
}

int match_hex(ADF_File* adf, Token* token, int sector, size_t* total_matches) {
    int  match_offset = token->offset;
    bool equal;

    if (token->offset == OFFSET_NOT_SET) {
        match_offset = adf_search_sector_with_offset(&adf->data[sector * SECTOR_SIZE], token->data, token->data_length);
        equal = match_offset != -1;
    } else {
        uint8_t* sector_data = &adf->data[sector * SECTOR_SIZE + token->offset];
        equal = memcmp(sector_data, token->data, token->data_length) == 0;
    }

    bool matched = token->operator== '=' ? equal : token->operator== '!' && !equal;
    if (!matched) return -1;

    print_sector(sector, *total_matches, PRINT_MODE_SECTOR, "%s%s %d%s\n", C_GOOD, "Match found at offset", match_offset < 0 ? 0 : match_offset, C_RST);
    (*total_matches)++;
    return match_offset < 0 ? 0 : match_offset;
}

static uint32_t read_numeric_token_value(const uint8_t* data, char value_type) {
    if (value_type == 'b') return data[0];
    if (value_type == 'w') return swap_uint16_ptr_endian(data);
    return swap_uint32_ptr_endian(data);
}

static bool match_numeric_token(const uint8_t* sector_data, const Token* token, int* match_offset) {
    size_t   value_size = token_value_size(token);
    uint32_t expected = token->value_type == 'b' ? token->byte_value : token->value_type == 'w' ? token->word_value
                                                                                                : token->long_value;

    if (token->offset != OFFSET_NOT_SET) {
        uint32_t actual = read_numeric_token_value(sector_data + token->offset, token->value_type);
        *match_offset = token->offset;
        return compare_numeric_token_value(actual, expected, token->operator);
    }

    size_t candidate_count = SECTOR_SIZE - value_size + 1;
    if (token->operator== '!') {
        for (size_t offset = 0; offset < candidate_count; offset++) {
            uint32_t actual = read_numeric_token_value(sector_data + offset, token->value_type);
            if (actual == expected) return false;
        }
        *match_offset = 0;
        return true;
    }

    for (size_t offset = 0; offset < candidate_count; offset++) {
        uint32_t actual = read_numeric_token_value(sector_data + offset, token->value_type);
        if (compare_numeric_token_value(actual, expected, token->operator)) {
            *match_offset = (int)offset;
            return true;
        }
    }
    return false;
}

int match_byte(ADF_File* adf, Token* token, int sector, size_t* total_matches) {
    int  match_offset = 0;
    bool matched = match_numeric_token(&adf->data[sector * SECTOR_SIZE], token, &match_offset);
    if (!matched) return 0;

    if (token->offset == OFFSET_NOT_SET)
        print_sector(sector, *total_matches, PRINT_MODE_SECTOR, "Match found\n");
    else
        print_sector(sector, *total_matches, PRINT_MODE_SECTOR, "Match found at offset %d\n", match_offset);
    (*total_matches)++;
    return 1;
}

int match_long(ADF_File* adf, Token* token, int sector, size_t* total_matches) {
    int match_offset = 0;
    if (!match_numeric_token(&adf->data[sector * SECTOR_SIZE], token, &match_offset)) return 0;

    print_sector(sector, *total_matches, PRINT_MODE_SECTOR, "%sFound at offset %d @ %s%s\n", C_GOOD, match_offset, adf->filename, C_RST);
    (*total_matches)++;
    return 1;
}

int match_word(ADF_File* adf, Token* token, int sector, size_t* total_matches) {
    int match_offset = 0;
    if (!match_numeric_token(&adf->data[sector * SECTOR_SIZE], token, &match_offset)) return 0;

    print_sector(sector, *total_matches, PRINT_MODE_SECTOR, "Match found at offset %d\n", match_offset);
    (*total_matches)++;
    return 1;
}

static bool match_file_token_content(const Token* token, const mem_buffer_t* content) {
    const uint8_t* buffer = content ? content->data : NULL;
    size_t         buffer_length = content ? content->size : 0;

    if (!buffer) return false;

    if (token->offset == OFFSET_NOT_SET && !token->offset_from_end) {
        return search_pattern_matches_buffer(&token->pattern_matcher, content);
    }

    size_t offset;
    if (token->offset_from_end) {
        size_t distance = (size_t)(token->offset < 0 ? -token->offset : token->offset);
        if (distance > buffer_length) return false;
        offset = buffer_length - distance;
    } else {
        if (token->offset < 0 || (size_t)token->offset >= buffer_length) return false;
        offset = (size_t)token->offset;
    }
    return search_pattern_matches_buffer_at(&token->pattern_matcher, content, offset);
}

static int match_file_token(ADF_File* adf, Token* token, size_t* total_matches) {
    DirectoryEntries entries;
    DirFlags         dir_flags = {0};
    int              matches = 0;

    dir_flags.show_sectors = token->target == TOKEN_TARGET_FILE_CONTENT;
    DirectoryEntries_init(&entries);
    if (adf_get_dir_light(adf, NULL, &entries, &dir_flags) < 0) {
        DirectoryEntries_free(&entries);
        return 0;
    }

    for (size_t i = 0; i < entries.size; i++) {
        DirectoryEntry* entry = &entries.array[i];
        bool            matched = false;

        if (entry->is_dir) continue;
        if (token->target == TOKEN_TARGET_FILE_NAME) {
            matched = search_pattern_matches(&token->pattern_matcher, entry->filename);
        } else if (token->target == TOKEN_TARGET_FILE_CONTENT && entry->byte_size > 0) {
            uint8_t* buffer = NULL;
            uint32_t buffer_length = 0;
            if (adf_extract_file_from_fileheader_to_buffer_dt(adf, adf_entry_target_sector(entry), &buffer, &buffer_length, 1, 0) == FN_OK) {
                mem_buffer_t content = mem_buffer_borrow(buffer, buffer_length);
                matched = match_file_token_content(token, &content);
                free(buffer);
            }
        }

        if (token->operator== '!') matched = !matched;
        if (matched) {
            matches++;
            if (show_messages) {
                printf("%sFound%s: %s%s%s in %s%s%s\n",
                       C_GOOD, C_RST, C_FOUND_FILE, get_string_safe_to_display(entry->path), C_RST,
                       C_GOOD, adf->filename, C_RST);
            }
        }
    }

    *total_matches += (size_t)matches;
    DirectoryEntries_free(&entries);
    return matches;
}

int match_sector_with_token(Token* token, ADF_File* adf, int sector, size_t* total_matches) {
    switch (token->value_type) {
        case '*':
            // Wildcard match, always returns true.
            print_sector(sector, *total_matches, PRINT_MODE_SECTOR, "%s%s%s\n", C_GOOD, "Match found", C_RST);
            (*total_matches)++;
            return 1;
        case 'b':
            return match_byte(adf, token, sector, total_matches);
            break;
        case 's':
            return match_string(adf, token, sector, total_matches) != -1;
            break;
        case 'h':
            return match_hex(adf, token, sector, total_matches) != -1;
            break;
        case 'l':
            return match_long(adf, token, sector, total_matches);
            break;
        case 'w':
            return match_word(adf, token, sector, total_matches);
            break;
        default:
            log_message(LOG_ERROR, "Unsupported token value type: %c\n", token->value_type);
            break;
    }
    return 0;  // No match found
}

int evaluate_groups2(int* matches, Token* tokens, int token_count) {
    if (token_count <= 0) return 0;

    // Step 1: Evaluate all AND operations first (higher precedence).
    int           and_counts[MAX_TOKENS];
    TokenOperator or_ops[MAX_TOKENS];
    if (token_count > MAX_TOKENS) token_count = MAX_TOKENS;
    int result_count = 0;

    int i = 0;
    while (i < token_count) {
        int current_and_count = matches[i] > 0 ? matches[i] : 0;

        // Continue while we have AND operations
        while (i < token_count - 1 && tokens[i].next_token_operator == AND) {
            i++;
            if (matches[i] > 0 && current_and_count > 0) {
                // For AND, only count if all are nonzero, take minimum
                if (matches[i] < current_and_count)
                    current_and_count = matches[i];
            } else {
                current_and_count = 0;
            }
        }

        // Store the AND group result
        and_counts[result_count] = current_and_count;

        // Store the operator that follows this AND group (OR or NONE)
        if (i < token_count - 1) {
            or_ops[result_count] = tokens[i].next_token_operator;
        } else {
            or_ops[result_count] = NONE;
        }

        result_count++;
        i++;
    }

    // Step 2: Evaluate OR operations on the AND results
    int final_result = and_counts[0];
    for (int j = 1; j < result_count; j++) {
        if (or_ops[j - 1] == OR) {
            final_result += and_counts[j];
        }
    }

    return final_result;
}

int adf_search_with_tokens(ADF_File* adf, Token* tokens, int token_count, int* error_code) {
    if (error_code) *error_code = FN_OK;

    // store token matches for each token
    int    matches[token_count];
    size_t total_matches = 0;
    memset(matches, 0, sizeof(matches));  // Initialize matches to 0

    for (int i = 0; i < token_count; i++) {
        if (tokens[i].target != TOKEN_TARGET_SECTOR) {
            if (adf->is_nodos || adf->rootblock_sector < 0) continue;
            matches[i] = match_file_token(adf, &tokens[i], &total_matches);
            continue;
        }
        int validation_status = validate_token_against_adf(tokens, i, adf);
        if (validation_status != FN_OK) {
            if (error_code) *error_code = validation_status;
            return 0;
        }

        if (tokens[i].block_type == TOKEN_BLOCK_TYPE_ALL_SECTORS) {  // '*' wildcard for block
            // Wildcard search
            for (int j = 0; j < adf->num_sectors; j++) {
                matches[i] += match_sector_with_token(&tokens[i], adf, j, &total_matches);
            }
        } else if (tokens[i].block_type == TOKEN_BLOCK_TYPE_SECTOR) {  // '10:....'
            // Specific block search
            matches[i] += match_sector_with_token(&tokens[i], adf, tokens[i].block, &total_matches);
        } else if (tokens[i].block_type == TOKEN_BLOCK_TYPE_BLOCKTYPE) {  // Letter block type
            // check if the block type matches given token block type
            for (int j = 0; j < adf->num_sectors; j++) {
                // Handle letter block types (e.g., 'D', 'R', etc.)
                int sector_type = adf_categorize_sector(adf, j);
                if (sector_type > 0 && sector_type == tokens[i].block) {
                    matches[i] += match_sector_with_token(&tokens[i], adf, j, &total_matches);
                }
            }
        } else {
            log_message(LOG_ERROR, "Unknown block type for token %d\n", i);
            if (error_code) *error_code = ERRORLEVEL_BAD_PARAMS;
            return 0;
        }
    }

    return evaluate_groups2(matches, tokens, token_count);
}

// Wrapper for process_file to match the callback signature
size_t process_file_wrapper(char* filePath, char* fileName, size_t fileSize, int depth) {
    ExecutionTimer* timer = timer_start();
    bool            streaming_archive = search_path_uses_streaming_archive(
        &g_search_ctx, filePath, (uint64_t)fileSize);

    if (!streaming_archive) {
        command_stats.adf_files_found++;
    }
    size_t matches = search_walk_path(&g_search_ctx, filePath, fileName, depth);
    if (matches > 0) {
        command_stats.matches_found += matches;
    }
    if (!streaming_archive) {
        command_stats.adf_files_processed++;
        command_stats.adf_files_processed_size += fileSize;
    }

    double time_elapsed = timer_stop(timer);
    if (time_elapsed > (double)0.2) {
        log_message(LOG_WARNING, "Processing %s took longer than 200ms: %.3f\n", filePath, time_elapsed);
    }

    if (!streaming_archive) {
        display_progress_line(filePath, fileName, &command_stats);
    }
    return matches;
}

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    ADF_File* adf = NULL;
    size_t    matches_found = 0;
    bool      string_data = false;
    bool      hex_data = false;
    bool      collect_adfs = false;
    bool      collect_files = false;

    char* subcommand = NULL;
    char* search_string = NULL;
    int   is_search_string_file = 0;  // 1 if search_string is a file, 0 otherwise
    char* adf_file_name = NULL;
    char* query = NULL;
    char* collect_adfs_dir = NULL;
    char* collect_files_dir = NULL;
    char* file_name_wildcard = NULL;
    char* file_name_regex = NULL;
    char* disk_name_wildcard = NULL;
    char* disk_name_regex = NULL;
    char* file_content_regex = NULL;

#ifdef __linux__
    for (int i = 2; i < params_count; ++i) {
        if (!strncmp(params[i], "--collect-adfs", 14) || !strncmp(params[i], "--collect-files", 15)) {
            log_message(LOG_ERROR, "Search collection is unavailable on Linux.\n");
            return ERRORLEVEL_BAD_PARAMS;
        }
    }
#endif

    // check if we have enough params to determine subcommand
    errorlevel = validate_param_count_full(params_count, 3, CMD_SEARCH, CMD_SEARCH_PARAMS, CMD_SEARCH_PARAMS_VALUES, CMD_SEARCH_DESC, CMD_SEARCH_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    subcommand = params[2];

    errorlevel = validate_param_with_set(subcommand, "hex|string|token|file");
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (strcmp(subcommand, "file") == 0) {
        // file subcommand requires at least 4 params
        errorlevel = validate_param_count_full(params_count, CMD_SEARCH_MIN_PARAMS_COUNT - 1, CMD_SEARCH, CMD_SEARCH_PARAMS, CMD_SEARCH_PARAMS_VALUES, CMD_SEARCH_DESC, CMD_SEARCH_EXAMPLE, params[0]);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    } else {
        // other subcommands require at least 5 params
        errorlevel = validate_param_count_full(params_count, CMD_SEARCH_MIN_PARAMS_COUNT, CMD_SEARCH, CMD_SEARCH_PARAMS, CMD_SEARCH_PARAMS_VALUES, CMD_SEARCH_DESC, CMD_SEARCH_EXAMPLE, params[0]);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    }

    adf_file_name = params[3];
    errorlevel = validate_string(adf_file_name, "adf");
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    bool file_search = strcmp(subcommand, "file") == 0;  // search for file metadata (file name, file size, file contents)

    searchParams.case_insensitive = check_param(&params_count, params, "--case-insensitive") || check_param(&params_count, params, "-i");

    if (!file_search) {
        if (!params[4] || !params[4][0]) {
            log_message(LOG_ERROR, "Expected one non-empty query after the input.\n");
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        search_string = params[4];
        // if search_string is path to existing file, then load file content
        if (is_file_or_directory(search_string) == IS_PATH_FILE) {
            mem_buffer_t text = file_read_binary(search_string);
            if (!text.data || !text.size || memchr(text.data, '\0', text.size) || mem_buffer_append(&text, "", 1) != 0) {
                mem_buffer_free(&text);
                log_message(LOG_ERROR, "Cannot read non-empty text query: %s\n", search_string);
                errorlevel = ERRORLEVEL_BAD_PARAMS;
                goto cleanup;
            }
            size_t normalized_size = 0;
            for (size_t pos = 0; pos + 1 < text.size; ++pos) {
                if (text.data[pos] == '\r' && text.data[pos + 1] == '\n') continue;
                text.data[normalized_size++] = text.data[pos];
            }
            text.data[normalized_size] = '\0';
            search_string = (char*)text.data;
            is_search_string_file = 1;  // Indicate that search_string is a file
        } else {
            is_search_string_file = 0;  // Indicate that search_string is not a file
        }
    }

    if (strcmp(subcommand, "hex") == 0) {
        tokens[0] = (Token){
          .block = -1,                                 // Default to wildcard block
          .block_type = TOKEN_BLOCK_TYPE_ALL_SECTORS,  // Wildcard for all sectors
          .offset = OFFSET_NOT_SET,                    // Default to no offset
          .operator= '=',                              // Default operator
          .value_type = 'h',                           // Default value type is string
          .next_token_operator = TOKEN_OPERATOR_NONE,  // No next token operator by default
          .data = NULL,
          .data_length = 0,
          .long_value = 0,
          .word_value = 0,
          .byte_value = 0};
        token_count++;
        searchParams.mode_sector_data = true;  // Set mode to sector data for token search
        hex_string_to_binary(search_string, &tokens[0].data, &tokens[0].data_length);
        if (!tokens[0].data_length || tokens[0].data_length > SECTOR_SIZE) {
            log_message(LOG_ERROR, "Expected a hex query of 1 to %d bytes.\n", SECTOR_SIZE);
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
    } else if (strcmp(subcommand, "string") == 0) {
        tokens[0] = (Token){
          .block = -1,                                 // Default to wildcard block
          .block_type = TOKEN_BLOCK_TYPE_ALL_SECTORS,  // Wildcard for all sectors
          .offset = OFFSET_NOT_SET,                    // Default to no offset
          .operator= '=',                              // Default operator
          .value_type = 's',                           // Default value type is string
          .next_token_operator = TOKEN_OPERATOR_NONE,  // No next token operator by default
          .data = strdup(search_string),               // Duplicate the search string
          .data_length = strlen(search_string),
          .long_value = 0,
          .word_value = 0,
          .byte_value = 0};
        token_count++;
        searchParams.mode_sector_data = true;  // Set mode to sector data for token search
        if (!tokens[0].data || !tokens[0].data_length || tokens[0].data_length > SECTOR_SIZE) {
            log_message(LOG_ERROR, "Expected a string query of 1 to %d bytes.\n", SECTOR_SIZE);
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
    } else if (strcmp(subcommand, "file") == 0) {
        // Search for a file with given name, length and content

        bool has_file_name_wildcard = parse_string_argument(params, &params_count, "--file-name", &file_name_wildcard);
        bool has_file_name_regex = parse_string_argument(params, &params_count, "--file-name-regex", &file_name_regex);
        if (has_file_name_wildcard && has_file_name_regex) {
            log_message(LOG_ERROR, "--file-name and --file-name-regex are mutually exclusive.\n");
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        searchParams.mode_file_name = has_file_name_wildcard || has_file_name_regex;
        searchParams.file_name_regex = has_file_name_regex;
        if (has_file_name_regex) {
            searchParams.file_name_pattern = file_name_regex;
            file_name_regex = NULL;
        } else {
            searchParams.file_name_pattern = file_name_wildcard;
            file_name_wildcard = NULL;
        }
        bool has_file_size = false;
        errorlevel = parse_file_size_argument(params, &params_count, &has_file_size);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
        searchParams.mode_file_size = has_file_size;
        bool has_disk_name_wildcard = parse_string_argument(params, &params_count, "--disk-name", &disk_name_wildcard);
        bool has_disk_name_regex = parse_string_argument(params, &params_count, "--disk-name-regex", &disk_name_regex);
        if (has_disk_name_wildcard && has_disk_name_regex) {
            log_message(LOG_ERROR, "--disk-name and --disk-name-regex are mutually exclusive.\n");
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        searchParams.mode_disk_name = has_disk_name_wildcard || has_disk_name_regex;
        searchParams.disk_name_regex = has_disk_name_regex;
        if (has_disk_name_regex) {
            searchParams.disk_name_pattern = disk_name_regex;
            disk_name_regex = NULL;
        } else {
            searchParams.disk_name_pattern = disk_name_wildcard;
            disk_name_wildcard = NULL;
        }
        searchParams.mode_file_crc32 = parse_string_argument(params, &params_count, "--file-crc32", &(searchParams.file_crc32_pattern));
        errorlevel = parse_file_content_range_arguments(params, &params_count);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
        string_data = parse_string_argument(params, &params_count, "--file-content", &query);
        bool regex_data = parse_string_argument(params, &params_count, "--file-content-regex", &file_content_regex);
        {
            char* hex_query = NULL;
            hex_data = parse_string_argument(params, &params_count, "--file-content-hex", &hex_query);
            if ((hex_data && (string_data || regex_data)) || (string_data && regex_data)) {
                free(query);
                query = NULL;
                free(file_content_regex);
                file_content_regex = NULL;
                free(hex_query);
                log_message(LOG_ERROR, "--file-content, --file-content-regex, and --file-content-hex are mutually exclusive.\n");
                errorlevel = ERRORLEVEL_BAD_PARAMS;
                goto cleanup;
            }
            if (hex_data) query = hex_query;
            if (regex_data) {
                query = file_content_regex;
                file_content_regex = NULL;
            }
        }

        if (hex_data) {
            searchParams.mode_file_content = true;
            query = remove_quotes(query);
            size_t search_size = strlen(query) / 2;
            hex_string_to_binary(query, &searchParams.search_query, &search_size);
            searchParams.search_query_size = search_size;
        } else if (string_data) {
            searchParams.mode_file_content = true;
            size_t search_size = strlen(query);
            searchParams.search_query_size = search_size;
            searchParams.search_query = (char*)malloc((search_size + 1) * sizeof(char));
            // Copy the contents of query into search_data
            strcpy((char*)searchParams.search_query, (const char*)query);
        } else if (regex_data) {
            searchParams.mode_file_content = true;
            searchParams.file_content_regex = true;
            size_t search_size = strlen(query);
            searchParams.search_query_size = search_size;
            searchParams.search_query = (char*)malloc((search_size + 1) * sizeof(char));
            strcpy((char*)searchParams.search_query, (const char*)query);
        }

        if (searchParams.file_content_range_set && !searchParams.mode_file_content) {
            log_message(LOG_ERROR, "--file-content-offset and --file-content-range require a --file-content option.\n");
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }

        if (searchParams.mode_file_name && !searchParams.file_name_regex && searchParams.case_insensitive) {
            tolowercase(searchParams.file_name_pattern);
        }
        if (searchParams.mode_disk_name && !searchParams.disk_name_regex && searchParams.case_insensitive) {
            tolowercase(searchParams.disk_name_pattern);
        }

        if (searchParams.mode_file_crc32) {
            searchParams.file_crc32 = hex_string_to_int(searchParams.file_crc32_pattern);
        }

        // printf("Searching for files with parameters:\n");
        // printf("Mode: %s\n", searchParams.mode_sector_data ? "sector data" : "file");
        // printf("Filename: %s\n", searchParams.mode_file_name ? searchParams.file_name_pattern : "Not specified");
        // printf("Diskname: %s\n", searchParams.mode_disk_name ? searchParams.disk_name_pattern : "Not specified");
        // printf("Filesize: %d\n", searchParams.mode_file_size ? searchParams.file_size : -1);
        // printf("Search query: %s\n", searchParams.mode_sector_data ? (const char*)searchParams.search_query : "Not specified");
        // printf("Case insensitive: %s\n", searchParams.case_insensitive ? "Yes" : "No");
        // printf("Hex data: %s\n", hex_data ? "Yes" : "No");
        // printf("String data: %s\n", string_data ? "Yes" : "No");

    } else if (strcmp(subcommand, "token") == 0) {
        token_count = parse_tokens(search_string, tokens, MAX_TOKENS);
        if (token_count < 0) {
            log_message(LOG_ERROR, "Failed to parse tokens\n");
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        if (token_count == 0) {
            log_message(LOG_ERROR, "No valid tokens found in the search string\n");
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        searchParams.mode_sector_data = true;  // Set mode to sector data for token search
    } else {
        log_message(LOG_ERROR, "Unknown subcommand: %s\n", subcommand);
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    collect_adfs = parse_string_argument(params, &params_count, "--collect-adfs", &collect_adfs_dir);
    if (collect_adfs && collect_adfs_dir) {
        searchParams.collect_adfs = true;
        searchParams.collect_adfs_dir = strdup(collect_adfs_dir);
    }
    collect_files = parse_string_argument(params, &params_count, "--collect-files", &collect_files_dir);
    if (collect_files && collect_files_dir) {
        searchParams.collect_files = true;
        searchParams.collect_files_dir = strdup(collect_files_dir);
    }
    command_stats.collection_requested = searchParams.collect_adfs || searchParams.collect_files;
    if (params_count != CMD_SEARCH_MIN_PARAMS_COUNT - (file_search ? 1 : 0)) {
        log_message(LOG_ERROR, "Unexpected search argument.\n");
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    if (!file_search && token_count == 0) {
        log_message(LOG_ERROR, "No valid tokens found in the search string: %s\n", search_string);
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    if (file_search && !searchParams.mode_file_name && !searchParams.mode_file_size && !searchParams.mode_disk_name && !searchParams.mode_file_content && !searchParams.mode_file_crc32) {
        log_message(LOG_ERROR, "No valid file search parameters provided.\n");
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    char* startPath = params[CMD_SEARCH_ADF_PARAM_INDEX];

    archive_adapters_init();
    if (!search_context_init(&g_search_ctx, &searchParams, tokens, token_count, &command_stats)) {
        log_message(LOG_ERROR, "Invalid regular expression in search pattern.\n");
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    if ((searchParams.mode_file_content || searchParams.mode_file_crc32) && searchParams.mode_file_name) {
        g_search_ctx.content_name_filter = searchParams.file_name_pattern;
    }

    matches_found = search_files_and_dirs(
        startPath,
        recursive,
        process_file_wrapper,
        NULL,
        &command_stats);

    if (g_search_ctx.error_code != FN_OK) {
        errorlevel = g_search_ctx.error_code;
        goto cleanup;
    }

    if (matches_found == (size_t)-1) {
        errorlevel = ERRORLEVEL_BAD_COMMAND;
        goto cleanup;
    }

    if (interrupt_requested()) {
        log_message(LOG_WARNING, "Search interrupted.\n");
    }
    display_stats(&command_stats);

    if (interrupt_requested()) {
        errorlevel = ERRORLEVEL_INTERRUPTED;
        goto cleanup;
    }

    // Return the number of matches as the exit code (0 when nothing matched),
    // so callers/scripts can branch on match count. Clamp to a byte-ish range
    // to stay clear of the ERRORLEVEL_* sentinels (>= 9000).
    errorlevel = (matches_found > 255) ? 255 : (int)matches_found;

cleanup:
    if (search_string && is_search_string_file) {
        free(search_string);  // Free the search string if it was a file
    }
    if (searchParams.mode_file_content) {
        free(searchParams.search_query);  // Free the search query if it was allocated
    }
    if (query != NULL) {
        free(query);  // Free the query string if it was allocated
    }
    if (collect_adfs_dir != NULL) {
        free(collect_adfs_dir);
    }
    if (collect_files_dir != NULL) {
        free(collect_files_dir);
    }
    if (searchParams.collect_adfs_dir != NULL) {
        free(searchParams.collect_adfs_dir);
    }
    if (searchParams.collect_files_dir != NULL) {
        free(searchParams.collect_files_dir);
    }
    if (searchParams.mode_file_name) {
        free(searchParams.file_name_pattern);  // Free the filename if it was allocated
    }
    if (searchParams.mode_disk_name) {
        free(searchParams.disk_name_pattern);  // Free the diskname if it was allocated
    }
    if (file_name_wildcard) free(file_name_wildcard);
    if (file_name_regex) free(file_name_regex);
    if (disk_name_wildcard) free(disk_name_wildcard);
    if (disk_name_regex) free(disk_name_regex);
    if (file_content_regex) free(file_content_regex);
    if (searchParams.mode_file_crc32) {
        free(searchParams.file_crc32_pattern);  // Free the filename if it was allocated
    }

    free_tokens(tokens, token_count);
    // ExtensionCount_destroy(command_stats.extensions_count);  // Free the extensions count

    return errorlevel;
}

DEFINE_COMMAND_NOADF(search, SEARCH);
