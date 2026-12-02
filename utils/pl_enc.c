#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "pl_enc.h"
#include "globals.h"
#include "constants.h"

#define CHAR_COUNT 256
#define SPECIAL_CHARS_COUNT 18

// Define arrays for special characters in each encoding
//                          ą     ć     ę     ł     ń     ó     ś     ź     ż     Ą     Ć     Ę     Ł     Ń     Ó     Ś     Ź     Ż
unsigned char cp852[] = {0xA5, 0x86, 0xA9, 0x88, 0xE4, 0xA2, 0x98, 0xAB, 0xBE, 0xA4, 0x8F, 0xA8, 0x9D, 0xE3, 0xE0, 0x97, 0x8D, 0xBD};
unsigned char amigaPL[] = {0xE2, 0xEA, 0xEB, 0xEE, 0xEF, 0xF3, 0xF4, 0xFA, 0xFB, 0xC2, 0xCA, 0xCB, 0xCE, 0xCF, 0xD3, 0xD4, 0xDA, 0xDB};
unsigned char xJP[] = {0xE6, 0xE7, 0xEA, 0xEE, 0xF1, 0xF3, 0xF5, 0xFB, 0xFE, 0xC6, 0xC7, 0xCA, 0xCE, 0xD1, 0xD3, 0xD5, 0xDB, 0xDE};
unsigned char mazovia[] = {0x86, 0x8D, 0x91, 0x92, 0xA4, 0xA2, 0x9E, 0xA6, 0xA7, 0x8F, 0x95, 0x90, 0x9C, 0xA5, 0xA3, 0x98, 0xA0, 0xA1};
// ISO Latin 2 (ISO-8859-2) encoding
unsigned char latin2[] = {0xB1, 0xE6, 0xEA, 0xB3, 0xF1, 0xF3, 0xB6, 0xBC, 0xBF, 0xA1, 0xC6, 0xCA, 0xA3, 0xD1, 0xD3, 0xA6, 0xAC, 0xAF};

typedef struct
{
    const char   *sequence;     // e.g., "S1" (2-byte) or "Ô" (1-byte)
    unsigned char replacement;  // Target byte (e.g., CP852 0xA5 for Ą)
    int           seq_len;      // Length of the sequence (1 or 2)
} BiwMapping;

// BIW to CP852 mapping (adjust if using a different target encoding)
BiwMapping biw_mappings[] = {
  {"A1", 0xA5, 2},    // ą
  {"C1", 0x86, 2},    // ć
  {"E1", 0xA9, 2},    // ę
  {"L1", 0x88, 2},    // ł
  {"N1", 0xE4, 2},    // ń
  {"O1", 0xA2, 2},    // ó
  {"S1", 0x98, 2},    // ś
  {"Z2", 0xAB, 2},    // ź
  {"Z1", 0xBE, 2},    // ż
  {"a1", 0xA5, 2},    // ą
  {"\xE2", 0xA5, 1},  // ą
  {NULL, 0x00, 0}     // Sentinel (end of table)
};

unsigned char *internal = cp852;
unsigned int   internal_code = 852;

// Precomputed lookup table for fast translation
unsigned char lookup_table[CHAR_COUNT];

// Function to initialize the lookup table
void initialize_lookup(const char *from_enc) {
    unsigned char *from = NULL;

    if (strcmpi(from_enc, "biw") == 0) {
        // No lookup table needed for BIW (handled separately)
        return;
    }

    for (int i = 0; i < CHAR_COUNT; i++) {
        lookup_table[i] = i;  // Default: identity mapping
    }

    if (strcmpi(from_enc, "amigapl") == 0) {
        from = amigaPL;
    } else if (strcmpi(from_enc, "xjp") == 0) {
        from = xJP;
    } else if (strcmpi(from_enc, "mazovia") == 0) {
        from = mazovia;
    } else if (strcmpi(from_enc, "latin2") == 0) {
        from = latin2;
    }

    if (from == NULL) {
        return;
    }

    for (int i = 0; i < SPECIAL_CHARS_COUNT; i++) {
        lookup_table[from[i]] = internal[i];  // Map each special character
    }
}

void translate_biw_to_cp852(char *input, size_t input_size) {
    size_t i = 0;
    while (i < input_size) {
        if (input[i] == '\0') break;  // Stop at null terminator

        int replaced = 0;
        for (int j = 0; biw_mappings[j].sequence != NULL; j++) {
            int seq_len = biw_mappings[j].seq_len;

            // Check if remaining bytes are sufficient
            if (i + seq_len - 1 >= input_size) continue;

            // Compare sequence (1 or 2 bytes)
            int match = 1;
            for (int k = 0; k < seq_len; k++) {
                if (input[i + k] != biw_mappings[j].sequence[k]) {
                    match = 0;
                    break;
                }
            }

            if (match) {
                // Replace sequence with target byte
                input[i] = biw_mappings[j].replacement;

                // Shift buffer left if sequence was 2 bytes
                if (seq_len == 2) {
                    memmove(&input[i + 1], &input[i + 2], input_size - i - 2);
                    input_size--;  // Buffer shortened by 1 byte
                }
                replaced = 1;
                break;
            }
        }
        if (!replaced) {
            i++;  // Advance if no replacement was made
        }
    }
    input[i] = '\0';
}

// Translate a string using the precomputed lookup table
void translate_buffer_to_pl(mem_buffer_t *buffer) {
    char  *input;
    size_t input_size;

    if (!buffer || !buffer->data) return;

    input = (char *)buffer->data;
    input_size = buffer->size;

    if (pl_enc == NULL) return;

    if (strcmpi(pl_enc, "biw") == 0) {
        translate_biw_to_cp852(input, input_size);
    } else {
        // Original single-byte conversion logic
        for (size_t i = 0; i < input_size; i++) {
            input[i] = lookup_table[(unsigned char)input[i]];
        }
    }
}

const char *get_pl_string(const char *input) {
    static char tmp[MAX_PATH_LENGTH];
    if (pl_enc == NULL) return input;
    size_t length = strlen(input);
    if (length >= sizeof(tmp)) return input;
    for (size_t i = 0; i < length; i++) {
        tmp[i] = lookup_table[(unsigned char)input[i]];
    }
    tmp[length] = '\0';
    return tmp;
}
