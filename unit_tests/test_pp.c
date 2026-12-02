#include "../archives/pp/pp.h"
#include "minunit.h"

MU_TEST(pp_depackedlen_rejects_invalid_headers) {
    uint8_t      truncated[] = {'P', 'P', '2', '0', 9, 10, 11, 11};
    uint8_t      invalid_magic[] = {'P', 'P', '2', '1', 9, 10, 11, 11, 0, 0, 1, 0};
    mem_buffer_t truncated_buffer = mem_buffer_borrow(truncated, sizeof(truncated));
    mem_buffer_t invalid_magic_buffer = mem_buffer_borrow(invalid_magic, sizeof(invalid_magic));

    mu_assert_uint32_eq(0, pp_depackedlen(&truncated_buffer));
    mu_assert_uint32_eq(0, pp_depackedlen(&invalid_magic_buffer));
}

MU_TEST(pp_depack_decodes_a_literal_only_stream) {
    uint8_t packed[] = {
      'P', 'P', '2', '0', 9, 10, 11, 11,
      0x04, 0x10,
      0x00, 0x00, 0x01, 0x00};
    uint8_t      output[1] = {0};
    mem_buffer_t packed_buffer = mem_buffer_borrow(packed, sizeof(packed));
    mem_buffer_t output_buffer = mem_buffer_borrow(output, sizeof(output));

    mu_assert_uint32_eq(1, pp_depackedlen(&packed_buffer));
    mu_assert(pp_depack(&packed_buffer, &output_buffer), "Literal-only PP20 stream was rejected");
    mu_assert_int_eq('A', output[0]);
}

MU_TEST(pp_depack_rejects_truncated_bitstream) {
    uint8_t packed[] = {
      'P', 'P', '2', '0', 9, 10, 11, 11,
      0x00, 0x00, 0x01, 0x00};
    uint8_t      output[1] = {0};
    mem_buffer_t packed_buffer = mem_buffer_borrow(packed, sizeof(packed));
    mem_buffer_t output_buffer = mem_buffer_borrow(output, sizeof(output));

    mu_assert(!pp_depack(&packed_buffer, &output_buffer), "Truncated PP20 stream was accepted");
}

MU_TEST_SUITE(test_suite__pp) {
    MU_RUN_TEST(pp_depackedlen_rejects_invalid_headers);
    MU_RUN_TEST(pp_depack_decodes_a_literal_only_stream);
    MU_RUN_TEST(pp_depack_rejects_truncated_bitstream);
}