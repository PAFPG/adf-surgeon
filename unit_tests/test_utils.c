#include "test_utils.h"

#include <stdbool.h>
#include <windows.h>

// Mock implementation
// bool is_leap_year(int year)
// {
//     return (year == 2024);  // Example mock logic
// }

#include "../utils/utils.h"
#include "../utils/utils-file.h"
#include "../utils/adf_integrity.h"
#include "../utils/lfn.h"
#include "../utils/search_pattern.h"
#include "../utils/search_token.h"
#include "minunit.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

MU_TEST(lfn_parse_nac__decodes_name_and_comment) {
    const uint8_t nac[] = {4, 'N', 'a', 'm', 'e', 7, 'C', 'o', 'm', 'm', 'e', 'n', 't'};
    char          name[16];
    char          comment[16];

    lfn_parse_nac((const char*)nac, sizeof(nac), name, sizeof(name), comment, sizeof(comment));

    ASSERT_STREQ("Name", name);
    ASSERT_STREQ("Comment", comment);
}

MU_TEST(lfn_parse_nac__supports_empty_comment) {
    const uint8_t nac[] = {4, 'N', 'a', 'm', 'e', 0};
    char          name[16];
    char          comment[16];

    lfn_parse_nac((const char*)nac, sizeof(nac), name, sizeof(name), comment, sizeof(comment));

    ASSERT_STREQ("Name", name);
    ASSERT_STREQ("", comment);
}

MU_TEST(lfn_parse_nac__truncates_output_buffers) {
    const uint8_t nac[] = {8, 'L', 'o', 'n', 'g', 'N', 'a', 'm', 'e', 8, 'C', 'o', 'm', 'm', 'e', 'n', 't', 's'};
    char          name[5];
    char          comment[5];

    lfn_parse_nac((const char*)nac, sizeof(nac), name, sizeof(name), comment, sizeof(comment));

    ASSERT_STREQ("Long", name);
    ASSERT_STREQ("Comm", comment);
}

MU_TEST(lfn_set_nac_comment__preserves_name_and_rejects_overflow) {
    char nac[12] = {4, 'N', 'a', 'm', 'e', 0};
    char name[16];
    char comment[16];

    mu_assert_int_eq(FN_OK, lfn_set_nac_comment(nac, sizeof(nac), "Hello"));
    lfn_parse_nac(nac, sizeof(nac), name, sizeof(name), comment, sizeof(comment));
    ASSERT_STREQ("Name", name);
    ASSERT_STREQ("Hello", comment);
    mu_assert_int_eq(FN_FAIL, lfn_set_nac_comment(nac, sizeof(nac), "TooLong"));
}

MU_TEST(get_file_name_without_extension__simple_file_path) {
    char output[256];
    get_file_name_without_extension("C:\\path\\to\\file.txt", output);
    ASSERT_STREQ("file", output);
}

MU_TEST(search_pattern_wildcard_matches_legacy_syntax) {
    SearchPattern matcher;
    mu_assert(search_pattern_init(&matcher, "?karb", false, true), "Wildcard matcher initialization failed");
    mu_assert(search_pattern_matches(&matcher, "Akarb"), "Wildcard matcher did not match");
    mu_assert(!search_pattern_matches(&matcher, "Askarb"), "Wildcard matcher changed its full-match behavior");
}

MU_TEST(search_pattern_regex_matches_character_class) {
    SearchPattern matcher;
    mu_assert(search_pattern_init(&matcher, "[ABC]skarb", true, true), "Regex matcher initialization failed");
    mu_assert(search_pattern_matches(&matcher, "Askarb"), "Regex matcher missed A");
    mu_assert(search_pattern_matches(&matcher, "Bskarb"), "Regex matcher missed B");
    mu_assert(search_pattern_matches(&matcher, "Cskarb"), "Regex matcher missed C");
    mu_assert(!search_pattern_matches(&matcher, "Dskarb"), "Regex matcher accepted D");
}

MU_TEST(search_pattern_regex_honors_case_insensitive_mode) {
    SearchPattern matcher;
    mu_assert(search_pattern_init(&matcher, "[abc]skarb", true, false), "Case-insensitive regex initialization failed");
    mu_assert(search_pattern_matches(&matcher, "Bskarb"), "Case-insensitive regex did not match");
}

MU_TEST(search_pattern_rejects_invalid_regex) {
    SearchPattern matcher;
    mu_assert(!search_pattern_init(&matcher, "[abc", true, true), "Invalid regex was accepted");
}

MU_TEST(search_pattern_regex_matches_after_embedded_nul) {
    SearchPattern matcher;
    const uint8_t value[] = {'x', '\0', 'A', 'b', 'c'};
    mem_buffer_t  value_buffer = mem_buffer_borrow((uint8_t*)value, sizeof(value));
    mu_assert(search_pattern_init(&matcher, "^Abc$", true, true), "Buffer regex initialization failed");
    mu_assert(search_pattern_matches_buffer(&matcher, &value_buffer), "Regex missed the segment after NUL");
    mu_assert(!search_pattern_matches_buffer_at(&matcher, &value_buffer, 0), "Regex crossed an embedded NUL");
    mu_assert(search_pattern_matches_buffer_at(&matcher, &value_buffer, 2), "Regex failed at the segment offset");
}

MU_TEST(search_pattern_benchmark) {
    static const char* values[] = {"Askarb", "Bskarb", "Cskarb", "Dskarb", "Xskarb", "Axxx"};
    const int          iterations = 200000;
    SearchPattern      wildcard;
    SearchPattern      regex;
    volatile int       wildcard_matches = 0;
    volatile int       regex_matches = 0;

    mu_assert(search_pattern_init(&wildcard, "?skarb", false, true), "Benchmark wildcard initialization failed");
    mu_assert(search_pattern_init(&regex, "^.skarb$", true, true), "Benchmark regex initialization failed");

    clock_t wildcard_start = clock();
    for (int i = 0; i < iterations; i++) {
        wildcard_matches += search_pattern_matches(&wildcard, values[i % 6]);
    }
    double wildcard_ms = (double)(clock() - wildcard_start) * 1000.0 / (double)CLOCKS_PER_SEC;

    clock_t regex_start = clock();
    for (int i = 0; i < iterations; i++) {
        regex_matches += search_pattern_matches(&regex, values[i % 6]);
    }
    double regex_ms = (double)(clock() - regex_start) * 1000.0 / (double)CLOCKS_PER_SEC;

    ASSERT_EQ_INT(wildcard_matches, regex_matches);
    printf("Matcher benchmark: wildcard %.3f ms, regex %.3f ms, slowdown %.2fx\n",
           wildcard_ms, regex_ms, wildcard_ms > 0.0 ? regex_ms / wildcard_ms : 0.0);
}

MU_TEST(get_file_name_without_extension__no_extension) {
    char output[256];
    get_file_name_without_extension("C:\\path\\to\\file", output);
    ASSERT_STREQ("file", output);
}

MU_TEST(get_file_name_without_extension__root_directory) {
    char output[256];
    get_file_name_without_extension("C:\\file.txt", output);
    ASSERT_STREQ("file", output);
}

MU_TEST(get_file_name_without_extension__multiple_dots) {
    char output[256];
    get_file_name_without_extension("C:\\path\\to\\my.file.name.txt", output);
    ASSERT_STREQ("my.file.name", output);
}

MU_TEST(get_file_name_without_extension__no_path) {
    char output[256];
    get_file_name_without_extension("file.txt", output);
    ASSERT_STREQ("file", output);
}

MU_TEST(test_valid_date) {
    uint32_t days, mins, ticks;
    mu_assert(string_to_datetime("01.01.1978 00:00:00.00", &days, &mins, &ticks), "Valid date failed");
    mu_assert_int_eq(0, days);
    mu_assert_int_eq(0, mins);
    mu_assert_int_eq(0, ticks);
}

MU_TEST(test_leap_year) {
    uint32_t days, mins, ticks;
    mu_assert(string_to_datetime("29.02.2024 12:34:56.78", &days, &mins, &ticks), "Leap year date failed");
    mu_assert_int_eq(16860, days);  // Days for 29 Feb 2024
    mu_assert_int_eq(754, mins);    // 12:34 = 754 mins
    mu_assert_int_eq(2839, ticks);  // 56.78 seconds = 2839 ticks
}

MU_TEST(test_invalid_date) {
    uint32_t days, mins, ticks;
    mu_assert(!string_to_datetime("30.02.2023 12:00:00.00", &days, &mins, &ticks), "Invalid date passed");
}

MU_TEST(test_end_of_day) {
    uint32_t days, mins, ticks;
    mu_assert(string_to_datetime("31.12.1999 23:59:59.99", &days, &mins, &ticks), "Valid date failed");
    mu_assert_int_eq(8034, days);   // Days for 31 Dec 1999
    mu_assert_int_eq(1439, mins);   // 23:59 = 1439 mins
    mu_assert_int_eq(2999, ticks);  // 59.99 seconds = 2999 ticks
}

MU_TEST(test_no_milliseconds) {
    uint32_t days, mins, ticks;
    mu_assert(string_to_datetime("31.12.1999 23:59:59", &days, &mins, &ticks), "Valid date failed");
    mu_assert_int_eq(8034, days);   // Days for 31 Dec 1999
    mu_assert_int_eq(1439, mins);   // 23:59 = 1439 mins
    mu_assert_int_eq(2950, ticks);  // 59 seconds = 2950 ticks
}

MU_TEST(test_no_seconds) {
    uint32_t days, mins, ticks;
    mu_assert(string_to_datetime("31.12.1999 23:59", &days, &mins, &ticks), "Valid date failed");
    mu_assert_int_eq(8034, days);  // Days for 31 Dec 1999
    mu_assert_int_eq(1439, mins);  // 23:59 = 1439 mins
    mu_assert_int_eq(0, ticks);    // 0 seconds = 0 ticks
}

MU_TEST(test_no_time) {
    uint32_t days, mins, ticks;
    mu_assert(string_to_datetime("31.12.1999", &days, &mins, &ticks), "Valid date failed");
    mu_assert_int_eq(8034, days);  // Days for 31 Dec 1999
    mu_assert_int_eq(0, mins);
    mu_assert_int_eq(0, ticks);
}

MU_TEST(test_wrong_format) {
    uint32_t days, mins, ticks;
    mu_assert(!string_to_datetime("2024-10-10 15:46:00", &days, &mins, &ticks), "Wrong date format was accepted");
    mu_assert_int_eq(0, days);
    mu_assert_int_eq(0, mins);
    mu_assert_int_eq(0, ticks);
}

MU_TEST(test_datetime_to_amiga_time__uses_local_calendar_fields) {
    DateTime local_date_time = {
      .day = 3,
      .month = 8,
      .year = 2026,
      .hour = 22,
      .minute = 15,
      .second = 44,
      .millisecond = 380};
    AmigaTime amiga_time;
    DateTime  converted_date_time;

    mu_assert(datetime_to_amiga_time(&local_date_time, &amiga_time), "Local calendar time was rejected");
    converted_date_time = amigaTimeFormat(amiga_time.days, amiga_time.mins, amiga_time.ticks);
    mu_assert_int_eq(local_date_time.day, converted_date_time.day);
    mu_assert_int_eq(local_date_time.month, converted_date_time.month);
    mu_assert_int_eq(local_date_time.year, converted_date_time.year);
    mu_assert_int_eq(local_date_time.hour, converted_date_time.hour);
    mu_assert_int_eq(local_date_time.minute, converted_date_time.minute);
    mu_assert_int_eq(local_date_time.second, converted_date_time.second);
    mu_assert_int_eq(local_date_time.millisecond, converted_date_time.millisecond);
}

MU_TEST(test_adf_date_validation__accepts_current_local_time) {
    time_t     now = time(NULL);
    struct tm* local_now = localtime(&now);
    DateTime   local_date_time;
    AmigaTime  amiga_time;

    mu_assert(local_now != NULL, "Unable to read local time");
    local_date_time.day = local_now->tm_mday;
    local_date_time.month = local_now->tm_mon + 1;
    local_date_time.year = local_now->tm_year + 1900;
    local_date_time.hour = local_now->tm_hour;
    local_date_time.minute = local_now->tm_min;
    local_date_time.second = local_now->tm_sec;
    local_date_time.millisecond = 0;
    mu_assert(datetime_to_amiga_time(&local_date_time, &amiga_time),
              "Unable to encode current local time");
    mu_assert(adf_is_amiga_date_valid(swap_uint32_endian(amiga_time.days),
                                      swap_uint32_endian(amiga_time.mins),
                                      swap_uint32_endian(amiga_time.ticks)),
              "Current local time was reported as a future ADF date");
}

MU_TEST(test_local_file_metadata__preserves_write_time_and_attributes) {
    const char*       filename = "local-file-metadata.test";
    FILE*             file = NULL;
    HANDLE            handle = INVALID_HANDLE_VALUE;
    SYSTEMTIME        local_system_time = {0};
    SYSTEMTIME        utc_system_time = {0};
    FILETIME          file_time;
    LocalFileMetadata metadata;
    uint32_t          expected_days = 0;
    uint32_t          expected_mins = 0;
    uint32_t          expected_ticks = 0;
    bool              metadata_read = false;

    file = fopen(filename, "wb");
    if (!file) goto cleanup;
    fputs("metadata", file);
    fclose(file);
    file = NULL;

    local_system_time.wYear = 2025;
    local_system_time.wMonth = 1;
    local_system_time.wDay = 15;
    local_system_time.wHour = 10;
    local_system_time.wMinute = 11;
    local_system_time.wSecond = 12;
    local_system_time.wMilliseconds = 340;
    if (!TzSpecificLocalTimeToSystemTime(NULL, &local_system_time, &utc_system_time) ||
        !SystemTimeToFileTime(&utc_system_time, &file_time)) goto cleanup;

    handle = CreateFileA(filename, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (handle == INVALID_HANDLE_VALUE ||
        !SetFileTime(handle, NULL, NULL, &file_time) ||
        !SetFileAttributesA(filename, FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_ARCHIVE)) goto cleanup;
    CloseHandle(handle);
    handle = INVALID_HANDLE_VALUE;

    metadata_read = get_local_file_metadata(filename, &metadata);
    string_to_datetime("15.01.2025 10:11:12.34", &expected_days, &expected_mins, &expected_ticks);

cleanup:
    if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
    if (file) fclose(file);
    SetFileAttributesA(filename, FILE_ATTRIBUTE_NORMAL);
    remove(filename);

    mu_assert(metadata_read, "Failed to read local file metadata");
    if (getenv("TEST_MODE") != NULL) {
        mu_assert_uint32_eq(17247, metadata.modification_time.days);
        mu_assert_uint32_eq(1342, metadata.modification_time.mins);
        mu_assert_uint32_eq(1600, metadata.modification_time.ticks);
        mu_assert(metadata.protection.is_writable, "TEST_MODE metadata should use default writable protection");
    } else {
        mu_assert_uint32_eq(expected_days, metadata.modification_time.days);
        mu_assert_uint32_eq(expected_mins, metadata.modification_time.mins);
        mu_assert_uint32_eq(expected_ticks, metadata.modification_time.ticks);
        mu_assert(!metadata.protection.is_writable, "Read-only input file should not be writable");
    }
    mu_assert(metadata.protection.is_readable, "Imported file should be readable");
    mu_assert(metadata.protection.is_executable, "Imported file should be executable by default");
    mu_assert(!metadata.protection.is_archived, "Windows archive attribute should not map to Amiga archive protection");
}

MU_TEST(test_local_file_metadata__writes_amiga_timestamp_and_protection) {
    const char*       filename = "local-file-metadata-output.test";
    FILE*             file = NULL;
    LocalFileMetadata expected_metadata = {0};
    LocalFileMetadata actual_metadata = {0};
    bool              metadata_written = false;
    bool              metadata_read = false;

    file = fopen(filename, "wb");
    if (!file) goto cleanup;
    fputs("metadata", file);
    fclose(file);
    file = NULL;

    if (!string_to_datetime("15.01.2025 10:11:12.34",
                            &expected_metadata.modification_time.days,
                            &expected_metadata.modification_time.mins,
                            &expected_metadata.modification_time.ticks)) goto cleanup;
    expected_metadata.protection.is_writable = false;

    metadata_written = set_local_file_metadata(filename, &expected_metadata);
    metadata_read = get_local_file_metadata(filename, &actual_metadata);

cleanup:
    if (file) fclose(file);
    SetFileAttributesA(filename, FILE_ATTRIBUTE_NORMAL);
    remove(filename);

    mu_assert(metadata_written, "Failed to write local file metadata");
    mu_assert(metadata_read, "Failed to read local file metadata");
    if (getenv("TEST_MODE") != NULL) {
        mu_assert_uint32_eq(17247, actual_metadata.modification_time.days);
        mu_assert_uint32_eq(1342, actual_metadata.modification_time.mins);
        mu_assert_uint32_eq(1600, actual_metadata.modification_time.ticks);
        mu_assert(actual_metadata.protection.is_writable, "TEST_MODE metadata should use default writable protection");
    } else {
        mu_assert_uint32_eq(expected_metadata.modification_time.days, actual_metadata.modification_time.days);
        mu_assert_uint32_eq(expected_metadata.modification_time.mins, actual_metadata.modification_time.mins);
        mu_assert_uint32_eq(expected_metadata.modification_time.ticks, actual_metadata.modification_time.ticks);
        mu_assert(!actual_metadata.protection.is_writable, "Read-only Amiga protection should map to a read-only local file");
    }
}

MU_TEST(test_invalid_chars) {
    ASSERT_STREQ("My_File_Name_with_Invalid_Chars", sanitize_amiga_filename("My:File/Name*with|Invalid?Chars"));
}

MU_TEST(test_reserved_name) {
    ASSERT_STREQ("_ON.txt", sanitize_amiga_filename("CON.txt"));
    ASSERT_STREQ("_PT1.doc", sanitize_amiga_filename("LPT1.doc"));
}

MU_TEST(test_trailing_space_and_dot) {
    ASSERT_STREQ("FileWithSpaceAtEnd", sanitize_amiga_filename("FileWithSpaceAtEnd "));
    ASSERT_STREQ("FileWithDotAtEnd", sanitize_amiga_filename("FileWithDotAtEnd."));
}

MU_TEST(test_valid_names) {
    ASSERT_STREQ("NormalFileName", sanitize_amiga_filename("NormalFileName"));
    ASSERT_STREQ("ValidFileName123", sanitize_amiga_filename("ValidFileName123"));
    ASSERT_STREQ("imploder.exe", sanitize_amiga_filename("imploder.exe"));
}

MU_TEST_SUITE(test_suite__utils_sanitize_amiga_filename) {
    MU_RUN_TEST(test_invalid_chars);
    MU_RUN_TEST(test_reserved_name);
    MU_RUN_TEST(test_trailing_space_and_dot);
    MU_RUN_TEST(test_valid_names);
}

MU_TEST_SUITE(test_suite__utils__amiga_dates) {
    MU_RUN_TEST(test_valid_date);
    MU_RUN_TEST(test_leap_year);
    MU_RUN_TEST(test_invalid_date);
    MU_RUN_TEST(test_end_of_day);
    MU_RUN_TEST(test_no_milliseconds);
    MU_RUN_TEST(test_no_seconds);
    MU_RUN_TEST(test_no_time);
    MU_RUN_TEST(test_wrong_format);
    MU_RUN_TEST(test_datetime_to_amiga_time__uses_local_calendar_fields);
    MU_RUN_TEST(test_adf_date_validation__accepts_current_local_time);
}

MU_TEST_SUITE(test_suite__utils__local_file_metadata) {
    MU_RUN_TEST(test_local_file_metadata__preserves_write_time_and_attributes);
    MU_RUN_TEST(test_local_file_metadata__writes_amiga_timestamp_and_protection);
}

MU_TEST_SUITE(test_suite__utils__get_file_name_without_extension) {
    MU_RUN_TEST(get_file_name_without_extension__simple_file_path);
    MU_RUN_TEST(get_file_name_without_extension__no_extension);
    MU_RUN_TEST(get_file_name_without_extension__root_directory);
    MU_RUN_TEST(get_file_name_without_extension__multiple_dots);
    MU_RUN_TEST(get_file_name_without_extension__no_path);
}

MU_TEST(search_tokens_reject_invalid_block_and_offset) {
    const char* invalid_queries[] = {
      "[DE AD BE EF]",
      "20:[=$DEADBEEF",
      "20:0=$DEADBEEF+[DE AD BE EF]"};
    Token tokens[2] = {0};

    for (size_t index = 0; index < sizeof(invalid_queries) / sizeof(invalid_queries[0]); ++index) {
        int token_count = parse_tokens(invalid_queries[index], tokens, 2);
        if (token_count >= 0) free_tokens(tokens, token_count);
        mu_assert_int_eq(-1, token_count);
    }

    int token_count = parse_tokens("20:0=$DEADBEEF", tokens, 2);
    free_tokens(tokens, token_count);
    mu_assert_int_eq(1, token_count);
    mu_assert_int_eq(20, tokens[0].block);
    mu_assert_int_eq(0, tokens[0].offset);
    mu_assert_int_eq(4, tokens[0].data_length);
}

MU_TEST(parse_uint32_value_supports_decimal_and_hex) {
    struct
    {
        const char*  text;
        unsigned int base;
        uint32_t     expected;
    } valid[] = {
      {"0", 10, 0}, {"1058", 10, 1058}, {"01058", 10, 1058}, {"0x422", 10, 1058}, {"$422", 10, 1058}, {"0X422", 10, 1058}, {"4294967295", 10, UINT32_MAX}, {"0xFFFFFFFF", 10, UINT32_MAX}, {"FFFFFFFF", 16, UINT32_MAX}, {"1058", 16, 0x1058}, {"deadBEEF", 16, 0xdeadbeef}, {"$422", 16, 1058}};
    for (size_t index = 0; index < sizeof(valid) / sizeof(valid[0]); ++index) {
        uint32_t value = 42;
        mu_assert(parse_uint32_value(valid[index].text, valid[index].base, &value), "Valid uint32 rejected");
        mu_assert_uint32_eq(valid[index].expected, value);
    }
}

MU_TEST(parse_uint32_value_rejects_invalid_input_without_changes) {
    const char* invalid[] = {NULL, "", "$", "0x", "-1", "+1", " 1", "1 ", "4e",
                             "42junk", "4294967296", "0x100000000", "$100000000", "18446744073709551616",
                             "1.0", "1,2", "1-2", "0x-1"};
    for (size_t index = 0; index < sizeof(invalid) / sizeof(invalid[0]); ++index) {
        uint32_t value = 42;
        mu_assert(!parse_uint32_value(invalid[index], 10, &value), "Invalid uint32 accepted");
        mu_assert_uint32_eq(42, value);
    }
    uint32_t value = 42;
    mu_assert(!parse_uint32_value("10", 8, &value), "Unsupported base accepted");
    mu_assert_uint32_eq(42, value);
    mu_assert(!parse_uint32_value("10", 10, NULL), "NULL result pointer accepted");
    mu_assert(!parse_uint32_value("100000000", 16, &value), "Hex overflow accepted");
    mu_assert_uint32_eq(42, value);
}

MU_TEST_SUITE(test_suite__utils__search_patterns) {
    MU_RUN_TEST(parse_uint32_value_supports_decimal_and_hex);
    MU_RUN_TEST(parse_uint32_value_rejects_invalid_input_without_changes);
    MU_RUN_TEST(search_tokens_reject_invalid_block_and_offset);
    MU_RUN_TEST(lfn_parse_nac__decodes_name_and_comment);
    MU_RUN_TEST(lfn_parse_nac__supports_empty_comment);
    MU_RUN_TEST(lfn_parse_nac__truncates_output_buffers);
    MU_RUN_TEST(lfn_set_nac_comment__preserves_name_and_rejects_overflow);
    MU_RUN_TEST(search_pattern_wildcard_matches_legacy_syntax);
    MU_RUN_TEST(search_pattern_regex_matches_character_class);
    MU_RUN_TEST(search_pattern_regex_honors_case_insensitive_mode);
    MU_RUN_TEST(search_pattern_rejects_invalid_regex);
    MU_RUN_TEST(search_pattern_regex_matches_after_embedded_nul);
    MU_RUN_TEST(search_pattern_benchmark);
}
