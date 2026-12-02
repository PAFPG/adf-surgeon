#include "minunit.h"
#include "test_adf_operations.h"
#include "test_bootblock_parser.h"
#include "test_dynamic_array.h"
#include "test_utils.h"

void test_suite__pp(void);
void test_suite__lzx(void);
void test_suite__dms(void);

int main(int argc, char *argv[]) {
    MU_RUN_SUITE(test_suite__adf_operations, "ADF Operations / X");
    MU_RUN_SUITE(test_suite__bootblock_parser, "Bootblock parser");
    MU_RUN_SUITE(test_suite__utils__get_file_name_without_extension, "Utils / Get file name");
    MU_RUN_SUITE(test_suite__utils__search_patterns, "Utils / Search patterns");
    MU_RUN_SUITE(test_suite__utils__amiga_dates, "Utils / Dates");
    MU_RUN_SUITE(test_suite__utils__local_file_metadata, "Utils / Local file metadata");
    MU_RUN_SUITE(test_suite__utils_sanitize_amiga_filename, "Utils / Sanitize Amiga filenames");
    MU_RUN_SUITE(test_suite__dynamic_array, "Vector / struct_vector");
    MU_RUN_SUITE(test_suite__pp, "Archives / PowerPacker");
    MU_RUN_SUITE(test_suite__lzx, "Archives / LZX dates");
    MU_RUN_SUITE(test_suite__dms, "Archives / DMS encryption");

    MU_REPORT();

    return MU_EXIT_CODE;
}

// Assertion types
//     mu_check(condition, inMsg)
//     mu_assert(condition, inMsg)
//     mu_fail(message)
//     FAIL(message)
//     ASSERT_EQ(inParam1, inParam2, inMsg)
//     ASSERT_NE(inParam1, inParam2, inMsg)
//     ASSERT_LE(inParam1, inParam2, inMsg)
//     ASSERT_LT(inParam1, inParam2, inMsg)
//     ASSERT_GE(inParam1, inParam2, inMsg)
//     ASSERT_GT(inParam1, inParam2, inMsg)
//     ASSERT_NEAR_INT(inParam1, inParam2, inAbsErr, inMsg)
//     ASSERT_NEAR_DOUBLE(inParam1, inParam2, inAbsErr, inMsg)
//     ASSERT_EQ_INT(inExpected, inResult)
//     mu_assert_int_eq(expected, result)
//     ASSERT_EQ_DOUBLE(inExpected, inResult)
//     mu_assert_double_eq(expected, result)
//     ASSERT_STREQ(inExpected, inResult)
//     mu_assert_string_eq(expected, result)