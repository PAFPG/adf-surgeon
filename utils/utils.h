#ifndef UTILS_H
#define UTILS_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "pl_enc.h"
#include "entities/vector.h"
#include "entities/mem_buffer.h"

typedef struct
{
    uint32_t start_time;
} ExecutionTimer;

typedef struct
{
    int day;
    int month;
    int year;
    int hour;
    int minute;
    int second;
    int millisecond;
} DateTime;

typedef struct
{
    uint32_t days;
    uint32_t mins;
    uint32_t ticks;
} AmigaTime;

typedef struct
{
    bool is_deletable;
    bool is_executable;
    bool is_writable;
    bool is_readable;
    bool is_archived;
    bool is_pure;
    bool is_script;
    bool is_hold;
} ProtectionFlags;

// Function prototypes
void parse_sectors_string(const char* str, int* sectors, int* num_sectors);
void parse_sectors_string_dt(const char* str, vector_t* sectors);

bool is_bit_set(uint32_t value, int bit_position);
void set_long_bit(uint32_t* value, int bit_position, bool set);

void print_cylinder_track_message(const char* message, const char* raw_message, uint32_t matches, uint32_t cyl, uint32_t track);
void print_sector(uint32_t sector, uint32_t counter, int print_mode, ...);
void print_ranges(uint32_t array[], size_t length);

// === HEX helpers
void hex_string_to_binary(const char* hex_string, uint8_t** binary_data, size_t* data_size);
void get_long_as_hex_bytes(uint32_t value, char* buffer, size_t buffer_size);
int  hex_char_to_int(char c);
bool parse_uint32_value(const char* text, unsigned int default_base, uint32_t* value);
int  hex_string_to_int(const char* hex_string);
void get_buffer_hex_bytes(uint8_t* buffer, size_t buffer_size, char* hex_buffer, size_t hex_buffer_size, int space, int uppercase);
void print_buffer_as_hex_bytes(mem_buffer_t buffer);
void init_hex_lut();
void hex_to_bin_lut(const char* hex, uint8_t* bin, size_t len, size_t* bin_len);

// Fast hex digit lookup table for optimized hex parsing
extern const uint8_t hex_lookup_table[256];

static inline uint32_t safe_hex8_to_uint32(const char* hex_str) {
    // if hex_str length is less than 8, add leading zeros
    char   buffer[9] = "00000000";
    size_t len = strlen(hex_str);
    if (len > 8) len = 8;
    memcpy(buffer + (8 - len), hex_str, len);
    buffer[8] = '\0';
    return (hex_lookup_table[(unsigned char)buffer[0]] << 28) |
           (hex_lookup_table[(unsigned char)buffer[1]] << 24) |
           (hex_lookup_table[(unsigned char)buffer[2]] << 20) |
           (hex_lookup_table[(unsigned char)buffer[3]] << 16) |
           (hex_lookup_table[(unsigned char)buffer[4]] << 12) |
           (hex_lookup_table[(unsigned char)buffer[5]] << 8) |
           (hex_lookup_table[(unsigned char)buffer[6]] << 4) |
           hex_lookup_table[(unsigned char)buffer[7]];
}

// Optimized functions for fixed-width hex parsing
// static inline uint32_t fast_hex8_to_uint32(const char* hex_str)
// {
//     return (hex_lookup_table[(unsigned char)hex_str[0]] << 28) |
//            (hex_lookup_table[(unsigned char)hex_str[1]] << 24) |
//            (hex_lookup_table[(unsigned char)hex_str[2]] << 20) |
//            (hex_lookup_table[(unsigned char)hex_str[3]] << 16) |
//            (hex_lookup_table[(unsigned char)hex_str[4]] << 12) |
//            (hex_lookup_table[(unsigned char)hex_str[5]] << 8) |
//            (hex_lookup_table[(unsigned char)hex_str[6]] << 4) |
//            hex_lookup_table[(unsigned char)hex_str[7]];
// }

// static inline uint16_t fast_hex4_to_uint16(const char* hex_str)
// {
//     return (hex_lookup_table[(unsigned char)hex_str[0]] << 12) |
//            (hex_lookup_table[(unsigned char)hex_str[1]] << 8) |
//            (hex_lookup_table[(unsigned char)hex_str[2]] << 4) |
//            hex_lookup_table[(unsigned char)hex_str[3]];
// }

// === AMIGA protection flags
ProtectionFlags decode_protection_flags(uint32_t protect);
uint32_t        encode_protection_flags(ProtectionFlags flags);
void            protection_flags_to_string(uint32_t protection, char* protection_string);

// === AMIGA dates
DateTime  amigaTimeFormat(uint32_t days, uint32_t mins, uint32_t ticks);
void      datetime_struct_to_string(const DateTime* date_time, char* date_string);
bool      validate_amiga_time(uint32_t days, uint32_t mins, uint32_t ticks);
bool      compare_amiga_times(uint32_t days1, uint32_t mins1, uint32_t ticks1, uint32_t days2, uint32_t mins2, uint32_t ticks2);
void      datetime_to_string(uint32_t days, uint32_t mins, uint32_t ticks, char* date_string);
void      datetime_word_to_string(uint16_t days, uint16_t mins, uint16_t ticks, char* date_string);
bool      string_to_datetime(const char* date_string, uint32_t* days, uint32_t* mins, uint32_t* ticks);
bool      datetime_to_amiga_time(const DateTime* date_time, AmigaTime* amiga_time);
AmigaTime get_current_amiga_time();
bool      is_leap_year(int year);

// === String sanitization
char* sanitize_string(const char* str);
char* sanitize_buffer(const char* str, size_t str_len);
char* sanitize_amiga_filename(const char* str);

// === String helpers
size_t      strlen_no_ansi(const char* str);
size_t      strlen_printable(const char* str);
bool        match(const char* str, const char* pattern);
bool        match_cs(const char* str, const char* pattern, bool case_sensitive);
int         count_char(const char* str, char ch);
int         ends_with_case_insensitive(const char* str, const char* suffix);
int         ends_with_case_insensitive_wc(const wchar_t* str, const wchar_t* suffix);
int         ends_with_any(const char* filename, char** suffixes, int suffix_count);
void        quote_if_space(char* disk_label);
void        fill_buffer_with_string(uint8_t* buffer, size_t buffer_size, const char* fill_string);
char*       remove_quotes(char* str);
void        tolowercase(char* str);
const char* replace_ampersand(const char* str);

// === Endianness conversion
uint16_t swap_uint16_ptr_endian(const uint8_t const* word_ptr);
uint32_t swap_uint32_ptr_endian(const uint8_t const* long_ptr);
uint16_t swap_uint16_endian(uint16_t value);
uint32_t swap_uint32_endian(uint32_t value);
void     set_uint32_as_le(uint32_t* long_ptr, uint32_t value);
void     set_uint16_as_le(uint16_t* word_ptr, uint16_t value);

// === Block related string formatting helpers
int         get_block_type_by_slug(char* slug);
char        get_slug_by_block_type(int block_type);
const char* get_slug_color_by_block_type(int block_type);

// === Search helpers
int os_memmem_search(const char* haystack, int haystack_len, const char* needle, int needle_len);

// === Timer
ExecutionTimer* timer_start();
ExecutionTimer* timer_start_print(const char* message, ...);
ExecutionTimer* timer_start_print_debug(const char* message, ...);
double          timer_stop(ExecutionTimer* timer);
void            timer_stop_print(ExecutionTimer* timer, const char* message, ...);
void            timer_stop_print_time_only(ExecutionTimer* timer);
void            timer_stats(double time_elapsed, const char* message, ...);

// String formatting helpers
char* get_buffer_sum16(mem_buffer_t buffer, int uppercase);
char* get_buffer_crc16(mem_buffer_t buffer, int wrp_mode, int uppercase);
char* get_buffer_crc32(mem_buffer_t buffer, int uppercase);
char* get_buffer_md5(mem_buffer_t buffer);
char* get_buffer_sha1(mem_buffer_t buffer);

char* get_crc32_as_string(uint32_t crc32, int uppercase);

char* format_size(uint64_t size);
void  replace_unsafe_chars(char* str, char replacement);
void  make_name_safe_to_display(char* name);
char* trim_whitespace(char* str);
void  trim(char* s);
char* get_string_safe_to_display(char* str);

// === Other
bool enable_virtual_terminal(void);

void                   init_hex_lookup();
static inline uint32_t fast_parse_crc32(const char* s) {
    extern uint8_t hex_byte[256][256];
    return ((uint32_t)hex_byte[(unsigned char)s[0]][(unsigned char)s[1]] << 24) |
           ((uint32_t)hex_byte[(unsigned char)s[2]][(unsigned char)s[3]] << 16) |
           ((uint32_t)hex_byte[(unsigned char)s[4]][(unsigned char)s[5]] << 8) |
           ((uint32_t)hex_byte[(unsigned char)s[6]][(unsigned char)s[7]]);
}

static inline uint16_t fast_parse_crc16(const char* s) {
    extern uint8_t hex_byte[256][256];
    return ((uint16_t)hex_byte[(unsigned char)s[0]][(unsigned char)s[1]] << 8) |
           ((uint16_t)hex_byte[(unsigned char)s[2]][(unsigned char)s[3]]);
}

#endif  // UTILS_H
