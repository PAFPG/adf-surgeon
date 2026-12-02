#include "../archives/lzx/lzx.h"
#include "minunit.h"

MU_TEST(lzx_year_decodes_unpatched_packer_y2k_ranges) {
    mu_assert_uint32_eq(2006, lzx_decode_year((uint32_t)0 << 17));
    mu_assert_uint32_eq(2011, lzx_decode_year((uint32_t)5 << 17));
    mu_assert_uint32_eq(2013, lzx_decode_year((uint32_t)7 << 17));
    mu_assert_uint32_eq(1978, lzx_decode_year((uint32_t)8 << 17));
    mu_assert_uint32_eq(1979, lzx_decode_year((uint32_t)9 << 17));
    mu_assert_uint32_eq(2027, lzx_decode_year((uint32_t)57 << 17));
    mu_assert_uint32_eq(2000, lzx_decode_year((uint32_t)58 << 17));
    mu_assert_uint32_eq(2005, lzx_decode_year((uint32_t)63 << 17));
    mu_assert_uint32_eq(2011, lzx_decode_year(UINT32_C(0xE38B6723)));
}

MU_TEST_SUITE(test_suite__lzx) {
    MU_RUN_TEST(lzx_year_decodes_unpatched_packer_y2k_ranges);
}