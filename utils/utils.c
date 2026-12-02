#include "utils.h"

#include <ctype.h>
// #include <direct.h>  // For _mkdir
#include <errno.h>  // For errno
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdarg.h>
#include <wchar.h>

#include <stdint.h>
#ifdef __linux__
#include <unistd.h>
#else
#include <windows.h>
#endif
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#endif

#include "adf_operations.h"
#include "color.h"
#include "constants.h"
#include "globals.h"
#include "hashes/crc16.h"
#include "hashes/crc32.h"
#include "hashes/md5.h"
#include "hashes/sha1.h"
#include "hashes/sum16.h"

static const int days_in_month[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
static uint8_t   hex_lut[256] = {0xff};
static uint8_t   hex_lookup[256];
uint8_t          hex_byte[256][256];

uint16_t swap_uint16_ptr_endian(const uint8_t const* word_ptr) {
    return (uint16_t)(word_ptr[0] << 8 | word_ptr[1]);
}

uint32_t swap_uint32_ptr_endian(const uint8_t const* long_ptr) {
    return (uint32_t)(long_ptr[0] << 24 | long_ptr[1] << 16 | long_ptr[2] << 8 | long_ptr[3]);
}

uint16_t swap_uint16_endian(uint16_t value) {
    uint8_t* data = (uint8_t*)&value;
    return swap_uint16_ptr_endian(data);
}

uint32_t swap_uint32_endian(uint32_t value) {
    const uint8_t* data = (const uint8_t*)&value;
    return swap_uint32_ptr_endian(data);
}

void set_uint32_as_le(uint32_t* long_ptr, uint32_t value) {
    *long_ptr = swap_uint32_endian(value);
}

void set_uint16_as_le(uint16_t* word_ptr, uint16_t value) {
    *word_ptr = swap_uint16_endian(value);
}

void get_long_as_hex_bytes(uint32_t value, char* buffer, size_t buffer_size) {
    // Ensure the buffer is large enough for "ab cd 07 1e" (11 chars + null terminator)
    if (buffer_size < 12) {
        printf("Buffer too small!\n");
        return;
    }

    // Format the value into the caller's buffer
    snprintf(buffer, buffer_size, "%02x %02x %02x %02x",
             (value >> 24) & 0xFF,  // Most significant byte
             (value >> 16) & 0xFF,
             (value >> 8) & 0xFF,
             value & 0xFF  // Least significant byte
    );
}

void get_buffer_hex_bytes(uint8_t* buffer, size_t buffer_size, char* hex_buffer, size_t hex_buffer_size, int space, int uppercase) {
    // Each byte requires 3 characters (2 hex digits + space), so we need at least (buffer_size * 3 - 1) bytes
    size_t required_size = (buffer_size > 0) ? (buffer_size * (space ? 3 : 2) - 1) : 0;

    // Check if the hex_buffer is large enough
    if (hex_buffer_size < required_size + 1) {  // +1 for null-terminator
        if (hex_buffer_size > 0) {
            hex_buffer[0] = '\0';  // Set as empty string if not enough space
        }
        printf("Buffer too small\n");
        return;
    }

    // Format each byte as a two-digit hex value
    size_t pos = 0;
    for (size_t i = 0; i < buffer_size; i++) {
        if (space && i > 0) {
            hex_buffer[pos++] = ' ';  // Add space between bytes
        }
        pos += snprintf(hex_buffer + pos, hex_buffer_size - pos, uppercase ? "%02X" : "%02x", buffer[i]);
    }

    // Null-terminate the resulting string
    hex_buffer[pos] = '\0';
}

void print_buffer_as_hex_bytes(mem_buffer_t buffer) {
    for (size_t i = 0; i < buffer.size; i++) {
        if (i > 0) {
            printf(" ");
        }
        printf("%02x", (uint8_t)buffer.data[i]);
    }
}

char* strsep(char** stringp, const char* delim) {
    char* rv = *stringp;
    if (rv) {
        *stringp += strcspn(*stringp, delim);
        if (**stringp)
            *(*stringp)++ = '\0';
        else
            *stringp = 0;
    }
    return rv;
}

// Function to parse a single sector in the format (T<cylinder>.<track>)
int parse_cylinder_track(const char* token) {
    int cylinder, track;
    if (sscanf(token, "T%d.%d", &cylinder, &track) == 2) {
        if (cylinder < 0 || cylinder > CYLINDERS || track < 0 || track > TRACKS_PER_CYLINDER) {
            fprintf(stderr, "Wrong cylinder/track value.\n");
            return -1;
        }
        return cylinder * TRACKS_PER_CYLINDER * SECTORS_PER_TRACK + track * SECTORS_PER_TRACK;
    }
    return -1;  // Invalid sector
}

// Function to parse a range of sectors in the format (T<cylinder>.<track>-T<cylinder>.<track>)
void parse_cylinder_track_range(const char* range_token, int* sectors, int* num_sectors) {
    char *start_token, *end_token;
    char* range_copy = strdup(range_token);  // Make a copy since strsep modifies the original string
    char* original_range_copy = range_copy;  // Save the original pointer

    // Parse the start token
    start_token = strsep(&range_copy, "-");
    // Parse the end token
    end_token = strsep(&range_copy, "-");

    if (start_token && end_token) {
        int start_sector = parse_cylinder_track(start_token);
        int end_sector = parse_cylinder_track(end_token) + SECTORS_PER_TRACK - 1;
        if (start_sector != -1 && end_sector != -1) {
            for (int i = start_sector; i <= end_sector; ++i) {
                sectors[(*num_sectors)++] = i;
            }
        }
    }
    free(original_range_copy);
}

// Function to parse a range of individual sectors (e.g., 1-5)
void parse_sector_range(const char* range_token, int* sectors, int* num_sectors) {
    char *start_token, *end_token;
    char* range_copy = strdup(range_token);  // Make a copy since strsep modifies the original string
    char* original_range_copy = range_copy;  // Save the original pointer

    // Parse the start token
    start_token = strsep(&range_copy, "-");
    // Parse the end token
    end_token = strsep(&range_copy, "-");

    if (start_token && end_token) {
        int start_sector = atoi(start_token);
        int end_sector = atoi(end_token);
        for (int i = start_sector; i <= end_sector; ++i) {
            if (i >= 0 && i < CYLINDERS * TRACKS_PER_CYLINDER * SECTORS_PER_TRACK) {
                sectors[(*num_sectors)++] = i;
            }
        }
    }
    free(original_range_copy);
}

// Function to parse individual sectors in the old format (single integers)
void parse_sector(const char* token, int* sectors, int* num_sectors) {
    int sector = atoi(token);
    if (sector >= 0 && sector < CYLINDERS * TRACKS_PER_CYLINDER * SECTORS_PER_TRACK) {
        sectors[(*num_sectors)++] = sector;
    }
}

// Main function to parse the sectors string
void parse_sectors_string(const char* str, int* sectors, int* num_sectors) {
    *num_sectors = 0;
    char* token;
    char* str_copy = strdup(str);        // Make a copy since strsep modifies the original string
    char* original_str_copy = str_copy;  // Save the original pointer

    // Parse the start token
    token = strsep(&str_copy, ",");

    while (token != NULL) {
        // Check if the token contains a range
        char* range_token = strchr(token, '-');
        if (range_token != NULL) {
            // Check if it's a range of sectors in the new format
            char* dot_token = strchr(token, '.');
            if (dot_token != NULL && dot_token != token && dot_token[1] != '\0') {
                parse_cylinder_track_range(token, sectors, num_sectors);
            } else {
                parse_sector_range(token, sectors, num_sectors);
            }
        } else {
            char* dot_token = strchr(token, '.');
            if (dot_token != NULL && dot_token != token && dot_token[1] != '\0') {
                int sector = parse_cylinder_track(token);
                if (sector != -1) {
                    for (int j = 0; j < SECTORS_PER_TRACK; ++j) {
                        sectors[(*num_sectors)++] = sector + j;
                    }
                }
            } else {
                parse_sector(token, sectors, num_sectors);
            }
        }

        token = strsep(&str_copy, ",");
    }

    free(original_str_copy);
}

void hex_string_to_binary(const char* hex_string, uint8_t** buffer, size_t* buffer_size) {
    if (!hex_string || !buffer || !buffer_size) {
        return;
    }

    *buffer = NULL;
    *buffer_size = 0;

    size_t hex_char_count = 0;

    // Count valid hex characters
    for (const char* ptr = hex_string; *ptr; ++ptr) {
        if (isxdigit(*ptr)) {
            ++hex_char_count;
        }
    }

    if (hex_char_count == 0) {
        return;
    }

    // Calculate buffer size
    *buffer_size = hex_char_count;
    *buffer = (uint8_t*)malloc(*buffer_size + 1);  // for null terminator;
    if (!*buffer) {
        *buffer_size = 0;
        return;
    }

    uint8_t*    current = *buffer;
    const char* ptr = hex_string;
    int         nibble_read = 0;
    uint8_t     byte = 0;

    if (hex_char_count % 2 == 1) {
        // Odd number of hex characters: process first character as low nibble
        while (*ptr && !isxdigit(*ptr)) {
            ++ptr;  // Skip non-hex characters
        }
        if (*ptr && sscanf(ptr, "%1hhx", &byte) == 1) {
            *current++ = byte;  // Store the byte with only low nibble
            ++ptr;
        }
    }

    // Process the remaining characters in pairs
    while (*ptr) {
        // Skip non-hex characters
        while (*ptr && !isxdigit(*ptr)) {
            ++ptr;
        }
        if (*ptr) {
            uint8_t high_nibble __attribute__((aligned(4))) = 0;
            uint8_t low_nibble __attribute__((aligned(4))) = 0;
            // Read high nibble
            if (sscanf(ptr, "%1hhx", &high_nibble) == 1) {
                ++ptr;
            }

            // Skip non-hex characters again before reading the low nibble
            while (*ptr && !isxdigit(*ptr)) {
                ++ptr;
            }

            // Read low nibble
            if (*ptr && sscanf(ptr, "%1hhx", &low_nibble) == 1) {
                ++ptr;
            }

            *current++ = (high_nibble << 4) | low_nibble;
        }
    }

    *buffer_size = current - *buffer;
    (*buffer)[*buffer_size] = '\0';
}

int hex_char_to_int(char c) {
    if (isdigit(c))
        return c - '0';
    else if (c >= 'a' && c <= 'f')
        return 10 + c - 'a';
    else if (c >= 'A' && c <= 'F')
        return 10 + c - 'A';
    else
        return -1;  // Invalid hex character
}

bool parse_uint32_value(const char* text, unsigned int default_base, uint32_t* value) {
    uint32_t     parsed = 0;
    unsigned int base = default_base;
    if (!text || !value || (base != 10 && base != 16)) return false;
    if (*text == '$') {
        ++text;
        base = 16;
    } else if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        text += 2;
        base = 16;
    }
    if (!*text) return false;
    for (; *text; ++text) {
        int digit = hex_char_to_int(*text);
        if (digit < 0 || (unsigned int)digit >= base ||
            parsed > (UINT32_MAX - (uint32_t)digit) / base) return false;
        parsed = parsed * base + (uint32_t)digit;
    }
    *value = parsed;
    return true;
}

int hex_string_to_int(const char* hexString) {
    int result = 0;
    while (*hexString) {
        if (!isspace(*hexString)) {
            if (isxdigit(*hexString)) {
                result = (result << 4) | hex_char_to_int(*hexString);
            } else {
                if (show_verbose_messages) {
                    fprintf(stderr, "Invalid hex character: '%c'\n", *hexString);
                }

                return -1;  // Error
            }
        }
        hexString++;
    }
    return result;
}

void init_hex_lut() {
    // for (int i = 0; i < 256; i++) {
    //     hex_lut[i] = 0xFF;  // Mark invalid characters
    // }
    for (char c = '0'; c <= '9'; c++) hex_lut[(uint8_t)c] = c - '0';
    for (char c = 'A'; c <= 'F'; c++) hex_lut[(uint8_t)c] = 10 + (c - 'A');
    for (char c = 'a'; c <= 'f'; c++) hex_lut[(uint8_t)c] = 10 + (c - 'a');
}

void hex_to_bin_lut(const char* hex, uint8_t* bin, size_t len, size_t* bin_len) {
    size_t bin_index = 0;
    size_t i = 0;

    // Skip leading spaces
    while (i < len && hex[i] == ' ') {
        i++;
    }

    // If the remaining length is odd, pad the first nibble with a leading zero
    if ((len - i) % 2 != 0) {
        uint8_t low_nibble = hex_lut[(uint8_t)hex[i++]];
        bin[bin_index++] = low_nibble;  // Pad with leading zero (implicitly)
    }

    // Process the remaining hex pairs
    while (i < len) {
        // Skip spaces
        if (hex[i] == ' ') {
            i++;
            continue;
        }

        uint8_t high_nibble = hex_lut[(uint8_t)hex[i++]];

        // Skip spaces before the low nibble
        while (i < len && hex[i] == ' ') {
            i++;
        }

        // Get the low nibble
        if (i < len) {
            uint8_t low_nibble = hex_lut[(uint8_t)hex[i++]];
            bin[bin_index++] = (high_nibble << 4) | low_nibble;
        } else {
            // If there is no low nibble, pad with a leading zero
            bin[bin_index++] = high_nibble << 4;
        }
    }
    *bin_len = bin_index;
}

// Function to check if a specific bit is set in a uint32_t variable stored as big-endian
bool is_bit_set(uint32_t value, int bit_position) {
    // Determine which byte contains the bit
    int byte_position = 3 - (bit_position / 8);
    // Determine the bit within the byte
    int bit_within_byte = bit_position % 8;
    // Shift the value to the right position and perform a bitwise AND with 1 to check if the bit is set
    return (value >> (byte_position * 8 + bit_within_byte)) & 1;
}

// Function to set or clear a specific bit in a uint32_t variable stored as big-endian
void set_long_bit(uint32_t* value, int bit_position, bool set) {
    // Determine which byte contains the bit
    int byte_position = 3 - (bit_position / 8);
    // Determine the bit within the byte
    int bit_within_byte = bit_position % 8;
    // Create a mask with the bit position set to 1
    uint32_t mask = 1 << (byte_position * 8 + bit_within_byte);
    // If set is 1, set the bit using bitwise OR; if set is 0, clear the bit using bitwise AND with complement
    *value = set ? (*value | mask) : (*value & ~mask);
}

void print_sector(uint32_t sector, uint32_t counter, int print_mode, ...) {
    va_list args;
    va_start(args, print_mode);  // Use the last fixed parameter (print_mode)
    if (show_messages) {
        if (print_mode == PRINT_MODE_SECTOR_VALUE) {
            printf("%u", sector);
        } else {
            if (print_mode == PRINT_MODE_SECTOR) {
                printf("Sector %s%4u%s: ", C_SEC, sector, C_RST);
            } else if (print_mode == PRINT_MODE_TRACKS) {
                int cylinder, head;
                sector_to_cylinder_track(sector, &cylinder, &head);
                printf("%sT%02d.%d%s: ", C_SEC, cylinder, head, C_RST);
            } else if (print_mode == PRINT_MODE_TRACKS_WITH_SECTOR) {
                int cylinder, head, chs_sector;
                logical_sector_to_chs(sector, &cylinder, &head, &chs_sector);
                printf("%sT%02d.%d.%d%s: ", C_SEC, cylinder, head, chs_sector, C_RST);
            }

            char* message = va_arg(args, char*);
            if (message) {
                vprintf(message, args);
            } else {
                printf("\n");
            }
        }
    } else if (raw || raw2) {
        if (raw2 && counter > 0) {
            printf(",");
        }
        if (print_mode == PRINT_MODE_SECTOR || print_mode == PRINT_MODE_SECTOR_VALUE) {
            printf("%u", sector);
        } else if (print_mode == PRINT_MODE_TRACKS) {
            int cylinder, head;
            sector_to_cylinder_track(sector, &cylinder, &head);
            printf("T%02d.%d", cylinder, head);
        } else if (print_mode == PRINT_MODE_TRACKS_WITH_SECTOR) {
            int cylinder, head, chs_sector;
            logical_sector_to_chs(sector, &cylinder, &head, &chs_sector);
            printf("T%02d.%d.%d", cylinder, head, chs_sector);
        }

        if (raw) {
            printf("\n");
        }
    }
    va_end(args);
}

void print_cylinder_track_message(const char* message, const char* raw_message, uint32_t matches, uint32_t cyl, uint32_t track) {
    if (show_messages) {
        printf(message, cyl, track);
    } else if (raw || raw2) {
        if (raw2 && matches > 0) {
            printf(",");
        }
        printf(raw_message, cyl, track);
        if (raw) {
            printf("\n");
        }
    }
}

// Helper function to check if two characters match (considering ? wildcard), case insensitive
bool charMatch(char c, char p) {
    return p == '?' || tolower(c) == tolower(p);
}

bool char_match_cs(char c, char p, bool case_sensitive) {
    if (case_sensitive) {
        return p == '?' || c == p;
    }
    // If not case sensitive, use tolower for comparison
    return p == '?' || tolower(c) == tolower(p);
}

// Function to match a string against a pattern with * and ? wildcards, case insensitive
bool match(const char* str, const char* pattern) {
    const char* s = NULL;
    const char* p = NULL;

    // Iterate through the string
    while (*str) {
        if (*pattern == '*') {
            // If the pattern character is '*', skip over it
            p = pattern++;
            s = str;
        } else if (charMatch(*str, *pattern)) {
            // If the characters match or pattern character is '?'
            str++;
            pattern++;
        } else if (p) {
            // If the previous pattern character was '*', retry with one more character from the string
            pattern = p + 1;
            str = ++s;
        } else {
            // No match found
            return false;
        }
    }

    // Check for remaining '*' in the pattern
    while (*pattern == '*') {
        pattern++;
    }

    // If we have exhausted the pattern, the string matches the pattern
    return *pattern == '\0';
}

bool match_cs(const char* str, const char* pattern, bool case_sensitive) {
    const char* s = NULL;
    const char* p = NULL;

    // Iterate through the string
    while (*str) {
        if (*pattern == '*') {
            // If the pattern character is '*', skip over it
            p = pattern++;
            s = str;
        } else if (char_match_cs(*str, *pattern, case_sensitive)) {
            // If the characters match or pattern character is '?'
            str++;
            pattern++;
        } else if (p) {
            // If the previous pattern character was '*', retry with one more character from the string
            pattern = p + 1;
            str = ++s;
        } else {
            // No match found
            return false;
        }
    }

    // Check for remaining '*' in the pattern
    while (*pattern == '*') {
        pattern++;
    }

    // If we have exhausted the pattern, the string matches the pattern
    return *pattern == '\0';
}
// Function to convert AmigaDOS date and time format to AmigaDateTime structure
DateTime amigaTimeFormat(uint32_t days, uint32_t mins, uint32_t ticks) {
    DateTime result;

    // Define the starting date: January 1, 1978
    struct tm start_time = {0};
    start_time.tm_year = AMIGA_EPOCH_YEAR - 1900;  // Years since 1900
    start_time.tm_mon = 0;                         // Month (0-11)
    start_time.tm_mday = 1;                        // Day of the month (1-31)
    start_time.tm_hour = 0;                        // Hours since midnight (0-23)
    start_time.tm_min = 0;                         // Minutes after the hour (0-59)
    start_time.tm_sec = 0;                         // Seconds after the minute (0-60)

    // Add the number of days since January 1, 1978
    start_time.tm_mday += days;

    // Normalize the time structure (handles month and year overflow)
    mktime(&start_time);

    // Calculate hours and minutes from mins
    result.hour = mins / 60;
    result.minute = mins % 60;

    // Calculate seconds and milliseconds from ticks
    result.second = ticks / 50;
    result.millisecond = (ticks % 50) * 20;  // Each tick is 20ms

    // Set the date components
    result.day = start_time.tm_mday;
    result.month = start_time.tm_mon + 1;
    result.year = start_time.tm_year + 1900;

    return result;
}

AmigaTime get_current_amiga_time() {
    AmigaTime amigaTime = {0};

    // In test mode, return a fixed timestamp so commands that stamp the current
    // time into blocks (format, mkdir, ...) produce byte-stable images the E2E
    // fixtures can be compared against. Matches the date the fixtures were
    // captured with: 2025-03-22 22:22:32.
    if (getenv("TEST_MODE") != NULL) {
        amigaTime.days = 17247;  // days since 1978-01-01 -> 2025-03-22
        amigaTime.mins = 1342;   // 22:22
        amigaTime.ticks = 1600;  // 32s * 50
        return amigaTime;
    }

    time_t     now = time(NULL);
    struct tm* local_time = localtime(&now);
    if (!local_time) {
        return amigaTime;
    }

    DateTime local_date_time = {
      .day = local_time->tm_mday,
      .month = local_time->tm_mon + 1,
      .year = local_time->tm_year + 1900,
      .hour = local_time->tm_hour,
      .minute = local_time->tm_min,
      .second = local_time->tm_sec,
      .millisecond = 0};
    datetime_to_amiga_time(&local_date_time, &amigaTime);

    return amigaTime;
}

bool validate_amiga_time(uint32_t days, uint32_t mins, uint32_t ticks) {
    // Validate 'days'
    // if (days > 18250) {  // 50 years from 1978
    //     if (show_verbose_messages) {
    //         printf("mins value incorrect: %d (max. 1440)\n", mins);
    //     }
    //     return false;
    // }

    // Validate 'mins'
    if (mins >= 1440) {  // 1440 minutes in a day
        if (show_verbose_messages) {
            printf("mins value incorrect: %d (max. 1440)\n", mins);
        }
        return false;
    }

    // Validate 'ticks'
    if (ticks >= 3000) {  // 3000 ticks per minute (1/50s per tick)
        if (show_verbose_messages) {
            printf("ticks value incorrect: %d (max. 3000)\n", ticks);
        }
        return false;
    }

    // Compare local Amiga date components directly. Adding elapsed seconds to
    // the January 1978 epoch shifts summer dates by the DST offset.
    AmigaTime current = get_current_amiga_time();
    bool      valid = days < 49710 && (days < current.days ||
                                  (days == current.days && mins < current.mins) ||
                                  (days == current.days && mins == current.mins && ticks / 50 <= current.ticks / 50));
    if (!valid && show_verbose_messages) {
        printf("Stored time later than current time or outside supported range\n");
    }
    return valid;
}

bool compare_amiga_times(uint32_t days1, uint32_t mins1, uint32_t ticks1, uint32_t days2, uint32_t mins2, uint32_t ticks2) {
    struct tm amiga_time1 = {0};
    amiga_time1.tm_year = AMIGA_EPOCH_YEAR - 1900;  // tm_year is years since 1900
    amiga_time1.tm_mday = 1;                        // Start on January 1, 1978
    amiga_time1.tm_min = mins1;
    amiga_time1.tm_sec = ticks1 / 50;  // Convert ticks to seconds (1 tick = 1/50 second)
    // Add the days since January 1, 1978
    time_t amiga_epoch_time1 = mktime(&amiga_time1) + days1 * 86400;  // 86400 seconds in a day

    struct tm amiga_time2 = {0};
    amiga_time2.tm_year = AMIGA_EPOCH_YEAR - 1900;  // tm_year is years since 1900
    amiga_time2.tm_mday = 1;                        // Start on January 1, 1978
    amiga_time2.tm_min = mins2;
    amiga_time2.tm_sec = ticks2 / 50;  // Convert ticks to seconds (1 tick = 1/50 second)
    // Add the days since January 1, 1978
    time_t amiga_epoch_time2 = mktime(&amiga_time2) + days2 * 86400;  // 86400 seconds in a day

    if (amiga_epoch_time2 > amiga_epoch_time1) {
        return true;
    }

    return false;
}

void datetime_struct_to_string(const DateTime* date_time, char* date_string) {
    snprintf(
        date_string,
        DATE_LENGTH,
        "%02d.%02d.%04d %02d:%02d:%02d.%02d",
        date_time->day, date_time->month, date_time->year,
        date_time->hour, date_time->minute, date_time->second,
        date_time->millisecond / 10);
}

void datetime_to_string(uint32_t days, uint32_t mins, uint32_t ticks, char* date_string) {
    // 1440 minutes in a day
    // 3000 ticks per minute (1/50s per tick)
    if (swap_uint32_endian(mins) >= 1440 || swap_uint32_endian(ticks) >= 3000) {
        snprintf(date_string, strlen(INVALID_DATE), "%s", INVALID_DATE);
        return;
    }

    DateTime dt = amigaTimeFormat(
        swap_uint32_endian(days),
        swap_uint32_endian(mins),
        swap_uint32_endian(ticks));
    datetime_struct_to_string(&dt, date_string);
}

void datetime_word_to_string(uint16_t days, uint16_t mins, uint16_t ticks, char* date_string) {
    // 1440 minutes in a day
    // 3000 ticks per minute (1/50s per tick)
    if (swap_uint16_endian(mins) >= 1440 || swap_uint16_endian(ticks) >= 3000) {
        snprintf(date_string, strlen(INVALID_DATE), "%s", INVALID_DATE);
        return;
    }

    DateTime dt = amigaTimeFormat(
        swap_uint16_endian(days),
        swap_uint16_endian(mins),
        swap_uint16_endian(ticks));
    datetime_struct_to_string(&dt, date_string);
}

// Helper function to check if a year is a leap year
//__attribute__((weak)) bool is_leap_year(int year)
bool is_leap_year(int year) {
    return (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
}

// Helper function to calculate the total number of days since 1978-01-01
uint32_t calculate_days(int year, int month, int day) {
    uint32_t total_days = 0;

    // Add days for full years
    for (int y = 1978; y < year; y++) {
        total_days += is_leap_year(y) ? 366 : 365;
    }

    // Add days for full months in the current year
    for (int m = 1; m < month; m++) {
        total_days += days_in_month[m - 1];
        if (m == 2 && is_leap_year(year)) {
            total_days += 1;  // February in a leap year
        }
    }

    // Add remaining days in the current month
    total_days += day - 1;

    return total_days;
}

bool datetime_to_amiga_time(const DateTime* date_time, AmigaTime* amiga_time) {
    if (!date_time || !amiga_time ||
        date_time->year < AMIGA_EPOCH_YEAR ||
        date_time->month < 1 || date_time->month > 12 ||
        date_time->day < 1 ||
        (date_time->day > days_in_month[date_time->month - 1] &&
         !(date_time->month == 2 && date_time->day == 29 && is_leap_year(date_time->year))) ||
        date_time->hour < 0 || date_time->hour > 23 ||
        date_time->minute < 0 || date_time->minute > 59 ||
        date_time->second < 0 || date_time->second > 59 ||
        date_time->millisecond < 0 || date_time->millisecond > 999) {
        return false;
    }

    amiga_time->days = calculate_days(date_time->year, date_time->month, date_time->day);
    amiga_time->mins = date_time->hour * 60 + date_time->minute;
    amiga_time->ticks = date_time->second * 50 + (date_time->millisecond * 50) / 1000;
    return true;
}

// Main function to convert datetime string to days, minutes, and ticks.
// The outputs are always written: they are zero when the string is not a valid date.
bool string_to_datetime(const char* date_string, uint32_t* days, uint32_t* mins, uint32_t* ticks) {
    if (!days || !mins || !ticks) {
        return false;
    }
    *days = 0;
    *mins = 0;
    *ticks = 0;
    if (!date_string) {
        return false;
    }

    // Parse input string
    int day = 0, month = 0, year = 0, hour = 0, minute = 0, second = 0, centisecond = 0;
    if (sscanf(date_string, "%02d.%02d.%04d %02d:%02d:%02d.%02d",
               &day, &month, &year, &hour, &minute, &second, &centisecond) < 3) {
        return false;  // Parsing failed
    }

    // Validate the parsed values
    if (year < 1978 || month < 1 || month > 12 || day < 1 ||
        (day > days_in_month[month - 1] && !(month == 2 && day == 29 && is_leap_year(year))) ||
        hour > 23 || minute > 59 || second > 59 || centisecond > 99) {
        return false;  // Invalid date-time components
    }

    DateTime date_time = {
      .day = day,
      .month = month,
      .year = year,
      .hour = hour,
      .minute = minute,
      .second = second,
      .millisecond = centisecond * 10};
    AmigaTime amiga_time;
    if (!datetime_to_amiga_time(&date_time, &amiga_time)) {
        return false;
    }

    *days = amiga_time.days;
    *mins = amiga_time.mins;
    *ticks = amiga_time.ticks;
    return true;
}
ProtectionFlags decode_protection_flags(uint32_t protect) {
    ProtectionFlags flags;

    flags.is_deletable = (protect & (1 << 0)) == 0;
    flags.is_executable = (protect & (1 << 1)) == 0;
    flags.is_writable = (protect & (1 << 2)) == 0;
    flags.is_readable = (protect & (1 << 3)) == 0;
    flags.is_archived = (protect & (1 << 4)) != 0;
    flags.is_pure = (protect & (1 << 5)) != 0;
    flags.is_script = (protect & (1 << 6)) != 0;
    flags.is_hold = (protect & (1 << 7)) != 0;
    // flags.group_delete_protected = (protect & (1 << 8)) != 0;
    // flags.group_executable = (protect & (1 << 9)) != 0;
    // flags.group_writable = (protect & (1 << 10)) != 0;
    // flags.group_readable = (protect & (1 << 11)) != 0;
    // flags.other_delete_protected = (protect & (1 << 12)) != 0;
    // flags.other_executable = (protect & (1 << 13)) != 0;
    // flags.other_writable = (protect & (1 << 14)) != 0;
    // flags.other_readable = (protect & (1 << 15)) != 0;
    // flags.suid = (protect & (1 << 31)) != 0;

    return flags;
}

uint32_t encode_protection_flags(ProtectionFlags flags) {
    uint32_t protect = 0;

    if (!flags.is_deletable) protect |= (1 << 0);
    if (!flags.is_executable) protect |= (1 << 1);
    if (!flags.is_writable) protect |= (1 << 2);
    if (!flags.is_readable) protect |= (1 << 3);
    if (flags.is_archived) protect |= (1 << 4);
    if (flags.is_pure) protect |= (1 << 5);
    if (flags.is_script) protect |= (1 << 6);
    if (flags.is_hold) protect |= (1 << 7);

    return protect;
}

bool enable_virtual_terminal(void) {
#ifdef __linux__
    return isatty(STDOUT_FILENO) != 0;
#else
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD  dwMode = 0;

    if (hOut == INVALID_HANDLE_VALUE) {
        return false;
    }

    // Get the current output mode
    if (!GetConsoleMode(hOut, &dwMode)) {
        return false;
    }

    // Enable the virtual terminal processing flag
    dwMode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;

    // Set the new console mode
    return SetConsoleMode(hOut, dwMode) != 0;
#endif
}

void protection_flags_to_string(uint32_t protection, char* protection_string) {
    ProtectionFlags flags = decode_protection_flags(swap_uint32_endian(protection));
    snprintf(
        protection_string,
        PROTECTION_FLAGS_STRING_LENGTH + 1,
        "%c%c%c%c%c%c%c%c",
        flags.is_hold ? 'H' : '-',
        flags.is_script ? 'S' : '-',
        flags.is_pure ? 'P' : '-',
        flags.is_archived ? 'A' : '-',
        flags.is_readable ? 'R' : '-',
        flags.is_writable ? 'W' : '-',
        flags.is_executable ? 'E' : '-',
        flags.is_deletable ? 'D' : '-');
}

static bool is_space_character(unsigned char character) {
    return isspace(character) || character == 0xA0;
}

void quote_if_space(char* disk_label) {
    size_t length = strlen(disk_label);

    // Check if the label starts or ends with a space
    if (length > 0 && (is_space_character((unsigned char)disk_label[0]) ||
                       is_space_character((unsigned char)disk_label[length - 1]))) {
        // Shift the original content to the right by 1 position to make space for the starting quote
        memmove(disk_label + 1, disk_label, length);

        // Insert the starting quote
        disk_label[0] = '"';

        // Append the closing quote
        disk_label[length + 1] = '"';
        disk_label[length + 2] = '\0';  // Null-terminate the string
    }
}

// Function to replace unsafe characters in a string with a specified replacement character
// Replace: control chars
void replace_unsafe_chars(char* str, char replacement) {
    for (size_t i = 0; str[i] != '\0'; i++) {
        if ((unsigned char)str[i] < 32 || (unsigned char)str[i] == 0x9b) {  // Control characters and non-printable ASCII
            str[i] = replacement;                                           // Replace unsafe characters with the specified replacement character
        }
    }
}

void make_name_safe_to_display(char* name) {
    get_pl_string(name);
    replace_unsafe_chars(name, '?');
    quote_if_space(name);
}

// Function to fill the buffer with a given string
void fill_buffer_with_string(uint8_t* buffer, size_t buffer_size, const char* fill_string) {
    size_t fill_len = strlen(fill_string);  // Length of the string to fill with
    size_t offset = 0;                      // Current position in the buffer

    // Fill the buffer with the string, repeating it as necessary
    while (offset + fill_len <= buffer_size) {
        memcpy(buffer + offset, fill_string, fill_len);
        offset += fill_len;
    }

    // If there is any remaining space in the buffer, fill it with a partial copy of the string
    if (offset < buffer_size) {
        memcpy(buffer + offset, fill_string, buffer_size - offset);
    }
}

void print_ranges(uint32_t array[], size_t length) {
    if (length == 0) return;

    size_t start = 0;

    while (start < length) {
        // Mark the beginning of a range
        size_t end = start;

        // Check if the sequence is ascending or descending
        int ascending = (end + 1 < length && array[end] < array[end + 1]) ? 1 : 0;

        // Find the end of the continuous range
        while (end + 1 < length &&
               ((ascending && array[end] + 1 == array[end + 1]) ||
                (!ascending && array[end] - 1 == array[end + 1]))) {
            end++;
        }

        // Print the range
        if (start == end) {
            printf("%u", array[start]);  // Single number
        } else {
            printf("%u-%u", array[start], array[end]);  // Range of numbers
        }

        // Move to the next range and print separator if needed
        start = end + 1;
        if (start < length) {
            printf(",");
        }
    }
}

int count_char(const char* str, char ch) {
    int count = 0;
    while (*str) {
        if (*str == ch) {
            count++;
        }
        str++;
    }
    return count;
}

// compare if string ends with given string with case insensitivity, wide char version, to compare use _wcsicmp
int ends_with_case_insensitive_wc(const wchar_t* str, const wchar_t* suffix) {
    if (!str || !suffix) return 0;

    size_t str_len = wcslen(str);
    size_t suffix_len = wcslen(suffix);
    if (suffix_len > str_len) return 0;

    return _wcsicmp(str + str_len - suffix_len, suffix) == 0;
}

int ends_with_case_insensitive(const char* str, const char* suffix) {
    if (!str || !suffix) return 0;

    size_t str_len = strlen(str);
    size_t suffix_len = strlen(suffix);

    if (suffix_len > str_len) return 0;

    return _stricmp(str + str_len - suffix_len, suffix) == 0;
}

int ends_with_any(const char* filename, char** suffixes, int suffix_count) {
    for (int i = 0; i < suffix_count; i++) {
        if (ends_with_case_insensitive(filename, suffixes[i])) {
            return 1;
        }
    }
    return 0;
}

char* sanitize_string(const char* str) {
    static char sanitized[1024];  // Adjust size if a larger buffer is needed
    size_t      i;

    // Copy and sanitize up to the buffer size
    for (i = 0; str[i] != '\0' && i < sizeof(sanitized) - 1; i++) {
        sanitized[i] = isprint((unsigned char)str[i]) ? str[i] : '_';
    }
    sanitized[i] = '\0';  // Null-terminate the new string

    return sanitized;
}

char* sanitize_buffer(const char* str, size_t str_len) {
    static char sanitized[1024];  // Adjust size if a larger buffer is needed
    size_t      i;

    // Copy and sanitize up to the buffer size
    for (i = 0; i < str_len && i < sizeof(sanitized) - 1; i++) {
        sanitized[i] = isprint((unsigned char)str[i]) ? str[i] : '_';
    }
    sanitized[i] = '\0';  // Null-terminate the new string

    return sanitized;
}

// List of reserved Windows filenames
const char* reserved_names[] = {
  "CON", "PRN", "AUX", "NUL",
  "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
  "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9",
  NULL};

// Helper function to check if a name is reserved on Windows
int is_reserved_name(const char* name) {
    for (const char** reserved = reserved_names; *reserved != NULL; reserved++) {
        if (strcasecmp(name, *reserved) == 0) {
            return 1;
        }
    }
    return 0;
}

char* sanitize_amiga_filename(const char* str) {
    static char sanitized[1024];  // Adjust the buffer size as needed
    size_t      i, len;

    // Step 1: Copy the original string and replace invalid characters
    for (i = 0; str[i] != '\0' && i < sizeof(sanitized) - 1; i++) {
        char c = str[i];
        // Replace characters not allowed on Windows with '_'
        if (c < 32 || c == '<' || c == '>' || c == ':' || c == '"' ||
            c == '/' || c == '\\' || c == '|' || c == '?' || c == '*') {
            sanitized[i] = '_';
        } else {
            sanitized[i] = c;
        }
    }
    sanitized[i] = '\0';  // Null-terminate the new string

    // Step 2: Extract base filename (before extension)
    char  base[1024], ext[1024] = "";
    char* dot_pos = strrchr(sanitized, '.');  // Find the last dot

    if (dot_pos) {
        size_t base_len = dot_pos - sanitized;
        strncpy(base, sanitized, base_len);
        base[base_len] = '\0';
        strcpy(ext, dot_pos);  // Copy the extension including the dot
    } else {
        strcpy(base, sanitized);
    }

    // Step 3: Check if the base name is a reserved Windows name
    if (is_reserved_name(base)) {
        base[0] = '_';  // Modify it to avoid issues
    }

    // Step 4: Combine base and extension
    snprintf(sanitized, sizeof(sanitized), "%s%s", base, ext);

    // Step 5: Ensure the filename does not end with a space or dot
    len = strlen(sanitized);
    while (len > 0 && (sanitized[len - 1] == ' ' || sanitized[len - 1] == '.')) {
        sanitized[--len] = '\0';
    }

    return sanitized;
}

// Parsing sectors with vector_t

void parse_sector_dt(const char* token, vector_t* sectors) {
    int sector = atoi(token);
    if (sector >= 0) {
        vector_push_distinct(sectors, sector);
    }
}

void parse_sector_range_dt(const char* range_token, vector_t* sectors) {
    char *start_token, *end_token;
    char* range_copy = strdup(range_token);  // Make a copy since strsep modifies the original string
    char* original_range_copy = range_copy;  // Save the original pointer

    // Parse the start token
    start_token = strsep(&range_copy, "-");
    // Parse the end token
    end_token = strsep(&range_copy, "-");

    if (start_token && end_token) {
        int start_sector = atoi(start_token);
        int end_sector = atoi(end_token);
        for (int i = start_sector; i <= end_sector; ++i) {
            if (i >= 0) {
                vector_push_distinct(sectors, i);
            }
        }
    }
    free(original_range_copy);
}

void parse_cylinder_track_range_dt(const char* range_token, vector_t* sectors) {
    char *start_token, *end_token;
    char* range_copy = strdup(range_token);  // Make a copy since strsep modifies the original string
    char* original_range_copy = range_copy;  // Save the original pointer

    // Parse the start token
    start_token = strsep(&range_copy, "-");
    // Parse the end token
    end_token = strsep(&range_copy, "-");

    if (start_token && end_token) {
        int start_sector = parse_cylinder_track(start_token);
        int end_sector = parse_cylinder_track(end_token) + SECTORS_PER_TRACK - 1;
        if (start_sector != -1 && end_sector != -1) {
            for (int i = start_sector; i <= end_sector; ++i) {
                vector_push_distinct(sectors, i);
            }
        }
    }
    free(original_range_copy);
}

void parse_sectors_string_dt(const char* str, vector_t* sectors) {
    char* token;
    char* str_copy = strdup(str);        // Make a copy since strsep modifies the original string
    char* original_str_copy = str_copy;  // Save the original pointer

    // Parse the start token
    token = strsep(&str_copy, ",");

    while (token != NULL) {
        // Check if the token contains a range
        char* range_token = strchr(token, '-');
        if (range_token != NULL) {
            // Check if it's a range of sectors in the new format
            char* dot_token = strchr(token, '.');
            if (dot_token != NULL && dot_token != token && dot_token[1] != '\0') {
                parse_cylinder_track_range_dt(token, sectors);
            } else {
                parse_sector_range_dt(token, sectors);
            }
        } else {
            char* dot_token = strchr(token, '.');
            if (dot_token != NULL && dot_token != token && dot_token[1] != '\0') {
                int sector = parse_cylinder_track(token);
                if (sector != -1) {
                    for (int j = 0; j < SECTORS_PER_TRACK; ++j) {
                        vector_push_distinct(sectors, sector + j);
                    }
                }
            } else {
                parse_sector_dt(token, sectors);
            }
        }

        token = strsep(&str_copy, ",");
    }

    free(original_str_copy);
}

// Function to check if a character starts an ANSI escape sequence
static bool is_ansi_escape_start(const char* str) {
    return (str[0] == '\033' && str[1] == '[');
}

// Function to calculate string length excluding ANSI control codes
size_t strlen_no_ansi(const char* str) {
    size_t length = 0;

    while (*str) {
        if (is_ansi_escape_start(str)) {
            // Skip the escape sequence
            str += 2;  // Skip "\033["
            while (*str && (*str < 'A' || *str > 'Z') && (*str < 'a' || *str > 'z')) {
                str++;  // Skip the intermediate numeric parameters
            }
            if (*str) {
                str++;  // Skip the final letter of the ANSI code
            }
        } else {
            length++;
            str++;
        }
    }

    return length;
}

size_t strlen_printable(const char* str) {
    size_t length = 0;

    while (*str) {
        if (isprint((unsigned char)*str)) length++;
        str++;
    }
    return length;
}

int get_block_type_by_slug(char* slug) {
    if (!slug || strlen(slug) != 1) {
        return -1;  // Invalid input
    }

    switch (slug[0]) {
        case BAM_SYMBOL_DATA:
            return SECTOR_IS_OFS_DATA;
        case BAM_SYMBOL_FILE_HEADER:
            return SECTOR_IS_FILE_HEADER;
        case BAM_SYMBOL_FILE_EXTENSION_BLOCK:
            return SECTOR_IS_FILE_EXTENSION_BLOCK;

        case BAM_SYMBOL_ROOTBLOCK:
            return SECTOR_IS_ROOTBLOCK;
        case BAM_SYMBOL_DIR_HEADER:
            return SECTOR_IS_DIR_HEADER;
        case BAM_SYMBOL_DIRECTORY_CACHE:
            return SECTOR_IS_DIRECTORY_CACHE;

        case BAM_SYMBOL_BOOTBLOCK:
            return SECTOR_IS_BOOTBLOCK;
        case BAM_SYMBOL_BAM:
            return SECTOR_IS_BAM;
        case BAM_SYMBOL_BAM_EXTENSION:
            return SECTOR_IS_BAM_EXTENSION;

        case BAM_SYMBOL_DIR_HARDLINK:
            return SECTOR_IS_DIR_HARDLINK;
        case BAM_SYMBOL_FILE_HARDLINK:
            return SECTOR_IS_FILE_HARDLINK;
        case BAM_SYMBOL_SOFTLINK:
            return SECTOR_IS_SOFTLINK;

        default:
            return -1;  // Unknown block type
    }
}

char get_slug_by_block_type(int block_type) {
    switch (block_type) {
        case SECTOR_IS_OFS_DATA:
            return BAM_SYMBOL_DATA;
        case SECTOR_IS_FFS_DATA:
            return BAM_SYMBOL_DATA;
        case SECTOR_IS_FILE_HEADER:
            return BAM_SYMBOL_FILE_HEADER;
        case SECTOR_IS_FILE_EXTENSION_BLOCK:
            return BAM_SYMBOL_FILE_EXTENSION_BLOCK;

        case SECTOR_IS_ROOTBLOCK:
            return BAM_SYMBOL_ROOTBLOCK;
        case SECTOR_IS_DIR_HEADER:
            return BAM_SYMBOL_DIR_HEADER;
        case SECTOR_IS_DIRECTORY_CACHE:
            return BAM_SYMBOL_DIRECTORY_CACHE;

        case SECTOR_IS_BOOTBLOCK:
            return BAM_SYMBOL_BOOTBLOCK;
        case SECTOR_IS_BAM:
            return BAM_SYMBOL_BAM;
        case SECTOR_IS_BAM_EXTENSION:
            return BAM_SYMBOL_BAM_EXTENSION;

        case SECTOR_IS_DIR_HARDLINK:
            return BAM_SYMBOL_DIR_HARDLINK;
        case SECTOR_IS_FILE_HARDLINK:
            return BAM_SYMBOL_FILE_HARDLINK;
        case SECTOR_IS_SOFTLINK:
            return BAM_SYMBOL_SOFTLINK;

        case SECTOR_IS_GW_BAD_SECTOR:
        case SECTOR_IS_DMS_ERR:
        case SECTOR_IS_WRONG_MFM_DECODED:
            return BAM_SYMBOL_BAD;

        case SECTOR_IS_DOS_FORMATTED:
        case SECTOR_IS_DOS_FORMATTED_ALT:
        case SECTOR_IS_REPEATING_PATTERN:
        case SECTOR_IS_XCOPY_FORMATTED:
        case SECTOR_IS_ZERO:
            return BAM_SYMBOL_EMPTY;

        default:
            return '?';  // Return null character for unknown block type
    }
}

const char* get_slug_color_by_block_type(int block_type) {
    switch (block_type) {
        case SECTOR_IS_OFS_DATA:
            return C_BAM_d;
        case SECTOR_IS_FFS_DATA:
            return C_BAM_d;
        case SECTOR_IS_FILE_HEADER:
            return C_BAM_F;
        case SECTOR_IS_FILE_EXTENSION_BLOCK:
            return C_BAM_E;

        case SECTOR_IS_ROOTBLOCK:
            return C_BAM_R;
        case SECTOR_IS_DIR_HEADER:
            return C_BAM_D;
        case SECTOR_IS_DIRECTORY_CACHE:
            return C_BAM_C;

        case SECTOR_IS_BOOTBLOCK:
            return C_BAM_b;
        case SECTOR_IS_BAM:
            return C_BAM_B;
        case SECTOR_IS_BAM_EXTENSION:
            return C_BAM_G;

        case SECTOR_IS_DIR_HARDLINK:
            return C_BAM_H;
        case SECTOR_IS_FILE_HARDLINK:
            return C_BAM_h;
        case SECTOR_IS_SOFTLINK:
            return C_BAM_S;

        case SECTOR_IS_GW_BAD_SECTOR:
        case SECTOR_IS_WRONG_MFM_DECODED:
        case SECTOR_IS_DMS_ERR:
            return C_BAD;

        default:
            return C_UN;
    }
}

int os_memmem_search(const char* haystack, int haystack_len, const char* needle, int needle_len) {
    const unsigned char* csrc = (const unsigned char*)haystack;
    const unsigned char* ctrg = (const unsigned char*)needle;
    const unsigned char *tptr, *cptr;
    int                  searchlen, ndx = 0;

    while (ndx <= haystack_len) {
        cptr = &csrc[ndx];
        if ((searchlen = haystack_len - ndx - needle_len + 1) <= 0) {
            return -1;  // Not found
        }
        if ((tptr = memchr(cptr, *ctrg, searchlen)) == NULL) {
            return -1;  // Not found
        }
        if (memcmp(tptr, ctrg, needle_len) == 0) {
            return tptr - csrc;  // Return the position where the needle is found
        }
        ndx += tptr - cptr + 1;
    }
    return -1;  // Not found
}

ExecutionTimer* timer_start() {
    ExecutionTimer* timer = (ExecutionTimer*)malloc(sizeof(ExecutionTimer));
    if (timer != NULL) {
        timer->start_time = clock();
    }
    return timer;
}

ExecutionTimer* timer_start_print(const char* message, ...) {
    va_list args;
    va_start(args, message);
    vprintf(message, args);
    va_end(args);
    return timer_start();
}

ExecutionTimer* timer_start_print_debug(const char* message, ...) {
    if (!debug) {
        return NULL;
    }
    va_list args;
    va_start(args, message);
    vprintf(message, args);
    va_end(args);
    return timer_start();
}

double timer_stop(ExecutionTimer* timer) {
    if (timer == NULL) {
        return 0.0;
    }
    clock_t end_time = clock();
    double  time_elapsed = (double)(end_time - timer->start_time) / CLOCKS_PER_SEC;
    free(timer);
    return time_elapsed;
}

void timer_stop_print(ExecutionTimer* timer, const char* message, ...) {
    if (timer == NULL) {
        return;
    }
    clock_t end_time = clock();
    double  time_elapsed = (double)(end_time - timer->start_time) / CLOCKS_PER_SEC;
    free(timer);

    if (debug) {
        if (time_elapsed > 0) {
            va_list args;
            va_start(args, message);
            if (message) {
                vprintf(message, args);
            }
            printf(" %s->%s %.3f s%s\n", C_UN, C_LBL_C, time_elapsed, C_RST);
            va_end(args);
        } else {
            printf(" %s->%s <0.001 s%s\n", C_UN, C_LBL_C, C_RST);
        }
    }
}

void timer_stop_print_time_only(ExecutionTimer* timer) {
    if (timer == NULL) {
        return;
    }
    clock_t end_time = clock();
    double  time_elapsed = (double)(end_time - timer->start_time) / CLOCKS_PER_SEC;
    free(timer);

    if (debug) {
        if (time_elapsed > 0) {
            printf(" %s->%s %.3f s%s\n", C_UN, C_LBL_C, time_elapsed, C_RST);
        } else {
            printf(" %s->%s <0.001 s%s\n", C_UN, C_LBL_C, C_RST);
        }
    }
}

void timer_stats(double time_elapsed, const char* message, ...) {
    if (time_elapsed > 0) {
        va_list args;
        va_start(args, message);
        if (message) {
            vprintf(message, args);
        }
        printf(" %s->%s %.3f s%s\n", C_UN, C_LBL_C, time_elapsed, C_RST);
        va_end(args);
    } else {
        printf(" %s->%s <0.001 s%s\n", C_UN, C_LBL_C, C_RST);
    }
}

// Function to remove leading/trailing quotes from a string
char* remove_quotes(char* str) {
    // Remove leading quote if present
    if (*str == '"') {
        str++;
    }

    // Find the end of the string
    char* end = str + strlen(str) - 1;

    // Remove trailing quote if present
    if (*end == '"') {
        *end = '\0';
    }

    return str;
}

void tolowercase(char* str) {
    if (!str) return;
    for (size_t i = 0; str[i]; i++) {
        str[i] = tolower((unsigned char)str[i]);
    }
}

char* get_buffer_sum16(mem_buffer_t buffer, int uppercase) {
    static char sum16_string[4 * 2 + 1];
    uint16_t    sum16 = calculate_sum16(buffer);
    uint32_t    sum16_be = swap_uint16_endian(sum16);
    get_buffer_hex_bytes((uint8_t*)&sum16_be, 2, sum16_string, sizeof(sum16_string), 0, uppercase);
    return sum16_string;
}

char* get_buffer_crc16(mem_buffer_t buffer, int wrp_mode, int uppercase) {
    static char crc16_string[4 * 2 + 1];
    uint16_t    crc16 = calculate_crc16(buffer, wrp_mode);
    uint32_t    crc16_be = swap_uint16_endian(crc16);
    get_buffer_hex_bytes((uint8_t*)&crc16_be, 2, crc16_string, sizeof(crc16_string), 0, uppercase);
    return crc16_string;
}

char* get_buffer_crc32(mem_buffer_t buffer, int uppercase) {
    static char crc32_string[8 * 2 + 1];
    uint32_t    crc32 = calculate_crc32(buffer);
    uint32_t    crc32_be = swap_uint32_endian(crc32);
    get_buffer_hex_bytes((uint8_t*)&crc32_be, 4, crc32_string, sizeof(crc32_string), 0, uppercase);
    return crc32_string;
}

char* get_buffer_md5(mem_buffer_t buffer) {
    uint8_t     md5[16];
    static char md5_string[16 * 2 + 1];
    calculate_md5((char*)buffer.data, buffer.size, md5);
    get_buffer_hex_bytes(md5, 16, md5_string, sizeof(md5_string), 0, 0);
    return md5_string;
}

char* get_buffer_sha1(mem_buffer_t buffer) {
    uint8_t     sha1[20];
    static char sha1_string[20 * 2 + 1];
    SHA1(sha1, (char*)buffer.data, buffer.size);
    get_buffer_hex_bytes(sha1, 20, sha1_string, sizeof(sha1_string), 0, 0);
    return sha1_string;
}

char* get_crc32_as_string(uint32_t crc32, int uppercase) {
    static char crc32_string[8 * 2 + 1];
    uint32_t    crc32_be = swap_uint32_endian(crc32);
    get_buffer_hex_bytes((uint8_t*)&crc32_be, 4, crc32_string, sizeof(crc32_string), 0, uppercase);
    return crc32_string;
}

// convert size in bytes to a human-readable format
char* format_size(uint64_t size) {
    static char buffer[32];
    const char* units[] = {"B", "KB", "MB", "GB", "TB", "PB", "EB", "ZB", "YB"};
    int         unit_index = 0;
    double      size_in_units = (double)size;

    while (size_in_units >= 1024.0 && unit_index < sizeof(units) / sizeof(units[0]) - 1) {
        size_in_units /= 1024.0;
        unit_index++;
    }

    snprintf(buffer, sizeof(buffer), "%.2f %s", size_in_units, units[unit_index]);
    buffer[sizeof(buffer) - 1] = '\0';  // Ensure null termination
    return buffer;
}

char* trim_whitespace(char* str) {
    char* end;

    // Trim leading whitespace
    while (isspace((unsigned char)*str)) str++;

    // Trim trailing whitespace
    end = str + strlen(str) - 1;
    while (end > str && isspace((unsigned char)*end)) end--;

    // Null-terminate the string after the last non-whitespace character
    *(end + 1) = '\0';

    return str;
}

void trim(char* s) {
    char* p = s;
    while (isspace(*p))
        ++p;
    if (p != s)
        memmove(s, p, strlen(p) + 1);
    size_t len = strlen(s);
    while (len && isspace(s[len - 1]))
        s[--len] = 0;
}

// Fast hex digit lookup table for optimized hex parsing
const uint8_t hex_lookup_table[256] = {
  ['0'] = 0, ['1'] = 1, ['2'] = 2, ['3'] = 3, ['4'] = 4, ['5'] = 5, ['6'] = 6, ['7'] = 7, ['8'] = 8, ['9'] = 9, ['A'] = 10, ['B'] = 11, ['C'] = 12, ['D'] = 13, ['E'] = 14, ['F'] = 15, ['a'] = 10, ['b'] = 11, ['c'] = 12, ['d'] = 13, ['e'] = 14, ['f'] = 15};

char* get_string_safe_to_display(char* str) {
    static char name_safe[1024 + 3];
    size_t      length = strlen(str);
    if (length > sizeof(name_safe) - 3) length = sizeof(name_safe) - 3;
    memcpy(name_safe, str, length);
    name_safe[length] = '\0';
    make_name_safe_to_display(name_safe);
    return name_safe;
}

const char* replace_ampersand(const char* str) {
    if (!str) return NULL;

    static char buffer[256];
    strncpy(buffer, str, sizeof(buffer) - 1);
    buffer[sizeof(buffer) - 1] = '\0';

    char* pos = buffer;
    while ((pos = strstr(pos, "&amp;")) != NULL) {
        // Replace &amp; with &
        size_t len = strlen(pos);
        if (len >= 5) {
            memmove(pos + 1, pos + 5, len - 4 + 1);  // +1 to include null terminator
            *pos = '&';
        }
        pos++;
    }

    return buffer;
}

void init_hex_lookup(void) {
    for (int i = 0; i < 256; i++) hex_lookup[i] = 0xFF;
    for (int i = '0'; i <= '9'; i++) hex_lookup[i] = i - '0';
    for (int i = 'A'; i <= 'F'; i++) hex_lookup[i] = i - 'A' + 10;
    for (int i = 'a'; i <= 'f'; i++) hex_lookup[i] = i - 'a' + 10;

    for (int hi = 0; hi < 256; hi++) {
        for (int lo = 0; lo < 256; lo++) {
            if (hex_lookup[hi] != 0xFF && hex_lookup[lo] != 0xFF) {
                hex_byte[hi][lo] = (hex_lookup[hi] << 4) | hex_lookup[lo];
            }
        }
    }
}
