#ifndef SEARCH_TOKEN_H
#define SEARCH_TOKEN_H

#include <stdbool.h>
#include <stdint.h>

#include "adf_operations.h"
#include "search_pattern.h"

#define MAX_TOKENS 100
#define TOKEN_BLOCK_TYPE_SECTOR 0
#define TOKEN_BLOCK_TYPE_ALL_SECTORS -1
#define TOKEN_BLOCK_TYPE_BLOCKTYPE -2

#define TOKEN_OPERATOR_NONE -1
#define TOKEN_OPERATOR_AND 0
#define TOKEN_OPERATOR_OR 1

#define OFFSET_NOT_SET -1

typedef enum
{
    TOKEN_TARGET_SECTOR,
    TOKEN_TARGET_FILE_NAME,
    TOKEN_TARGET_FILE_CONTENT
} TokenTarget;

// Define a structure to store parsed tokens
typedef struct
{
    int           block;                // Block number, -1 for *
    int           block_type;           // >= 0 for specific block, -1 for wildcard, -2 for letter block types
    int           offset;               // Offset in block
    char          operator;             // Operator: '=', '!', '>', '<'
    char          value_type;           // 's' for string, 'h' for hex, 'l' for long, 'w' for word, 'b' for byte, '*' for none
    TokenTarget   target;               // Sector, file name, or file content
    bool          offset_from_end;      // Negative file-content offset is relative to file end
    int           next_token_operator;  // 0 for AND, 1 for OR, -1 for no operator
    uint8_t      *data;                 // Pointer to data (string or hex)
    size_t        data_length;          // Length of data
    uint32_t      long_value;           // Long value
    uint16_t      word_value;           // Word value
    uint8_t       byte_value;           // Byte value
    SearchPattern pattern_matcher;
} Token;

int  parse_tokens(const char *input, Token *tokens, int max_tokens);
void free_tokens(Token *tokens, int tokens_count);

/* Run all tokens against an ADF's sectors and combine their per-token match
 * counts through the AND/OR operators. Returns the combined match count.
 * Defined in commands/search.c; declared here so the search engine can apply
 * sector/token search to any ADF-backed VFS node (including nested ones). */
int adf_search_with_tokens(ADF_File *adf, Token *tokens, int token_count, int *error_code);

#endif
