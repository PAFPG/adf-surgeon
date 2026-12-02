#include <string.h>
#include "../utils/common.h"
#include "../archives/dms/dms.h"
#include "../archives/dms/crc_csum.h"
#include "../archives/dms/getbits.h"
#include "../archives/dms/u_heavy.h"
#include "../archives/dms/u_rle.h"
#include "minunit.h"

static void dms_test_word(uint8_t *destination, uint16_t value) {
    destination[0] = (uint8_t)(value >> 8);
    destination[1] = (uint8_t)value;
}

static void dms_test_encrypted_heavy(uint8_t *archive, uint16_t key) {
    const uint8_t payload[] = {0x00, 0x10, 0x40, 0x00};
    memset(archive, 0, 80);
    memcpy(archive, "DMS!", 4);
    archive[11] = 2;
    dms_test_word(archive + 54, CreateCRC(archive + 4, 50));
    memcpy(archive + 56, "TR", 2);
    dms_test_word(archive + 62, sizeof(payload));
    dms_test_word(archive + 64, 11264);
    dms_test_word(archive + 66, 11264);
    archive[68] = 2;
    archive[69] = 6;
    dms_test_word(archive + 70, (uint16_t)(11264 * 'A'));
    for (size_t index = 0; index < sizeof(payload); index++) {
        uint8_t encrypted = payload[index] ^ (uint8_t)key;
        archive[76 + index] = encrypted;
        key = (uint16_t)((key >> 1) + encrypted);
    }
    dms_test_word(archive + 72, CreateCRC(archive + 76, sizeof(payload)));
    dms_test_word(archive + 74, CreateCRC(archive + 56, 18));
}

MU_TEST(dms_recovers_boundary_keys_without_banner) {
    const uint16_t keys[] = {0, UINT16_MAX, 0};
    for (size_t index = 0; index < sizeof(keys) / sizeof(keys[0]); index++) {
        uint8_t archive[80];
        dms_test_encrypted_heavy(archive, keys[index]);
        mem_buffer_t input = mem_buffer_borrow(archive, sizeof(archive));
        mem_buffer_t output = mem_buffer_init();
        uint16_t     result = extractDMS(&input, &output);
        bool         valid = output.size == 11264;
        for (size_t position = 0; position < output.size; position++) {
            if (output.data[position] != 'A') valid = false;
        }
        mem_buffer_free(&output);
        mu_assert_int_eq(NO_PROBLEM, result);
        mu_assert(valid, "Encrypted HEAVY payload was not recovered exactly");
    }
}

MU_TEST(dms_rejects_truncated_encrypted_track) {
    uint8_t archive[80];
    dms_test_encrypted_heavy(archive, 0);
    mem_buffer_t input = mem_buffer_borrow(archive, sizeof(archive) - 1);
    mem_buffer_t output = mem_buffer_init();
    uint16_t     result = extractDMS(&input, &output);
    size_t       output_size = output.size;
    mem_buffer_free(&output);
    mu_assert_int_eq(ERR_SREAD, result);
    mu_assert_uint32_eq(0, output_size);
}

MU_TEST(dms_rejects_encrypted_crc_error_despite_override) {
    uint8_t archive[80];
    dms_test_encrypted_heavy(archive, 0);
    archive[79] ^= 1;
    mem_buffer_t input = mem_buffer_borrow(archive, sizeof(archive));
    mem_buffer_t output = mem_buffer_init();
    uint16_t     result = extractDMS(&input, &output);
    mem_buffer_free(&output);
    mu_assert_int_eq(ERR_TDCRC, result);
}

MU_TEST(dms_rle_rejects_truncated_and_oversized_runs) {
    const uint8_t truncated[] = {0x90};
    const uint8_t oversized[] = {0x90, 0xff, 'A', 0xff, 0xff};
    uint8_t       output[2] = {0, 0};
    mu_assert_int_eq(1, Unpack_RLE_Bounded(truncated, sizeof(truncated), output, sizeof(output)));
    mu_assert_int_eq(1, Unpack_RLE_Bounded(oversized, sizeof(oversized), output, sizeof(output)));
    mu_assert_int_eq(0, output[0]);
}

MU_TEST(dms_heavy_rejects_oversized_tree) {
    uint8_t input[] = {0xff, 0x80};
    uint8_t output[1];
    dms_input_end = input + sizeof(input);
    Reset_HEAVY();
    uint16_t result = Unpack_HEAVY(input, output, 10, sizeof(output));
    dms_input_end = NULL;
    mu_assert(result != 0, "HEAVY accepted more than 510 symbols");
}

MU_TEST_SUITE(test_suite__dms) {
    MU_RUN_TEST(dms_recovers_boundary_keys_without_banner);
    MU_RUN_TEST(dms_rejects_truncated_encrypted_track);
    MU_RUN_TEST(dms_rejects_encrypted_crc_error_despite_override);
    MU_RUN_TEST(dms_rle_rejects_truncated_and_oversized_runs);
    MU_RUN_TEST(dms_heavy_rejects_oversized_tree);
}