#include "mfm.h"

#include <string.h>

#include "constants.h"

#define MFM_AMIGA_MASK 0x55555555U
#define MFM_AMIGA_SYNC_SIZE 4U
#define MFM_AMIGA_HEADER_SIZE 4U
#define MFM_AMIGA_LABEL_SIZE 16U
#define MFM_AMIGA_CHECKSUM_SIZE 4U
#define MFM_AMIGA_SECTOR_SIZE (MFM_AMIGA_SYNC_SIZE + ((MFM_AMIGA_HEADER_SIZE + MFM_AMIGA_LABEL_SIZE + (2U * MFM_AMIGA_CHECKSUM_SIZE) + SECTOR_SIZE) * 2U))
#define MFM_AMIGA_SYNC_WORD_VALUE 0x4489U

static uint8_t mfm_read_track_bit(const uint8_t* data, size_t track_bits, size_t bit_offset) {
    bit_offset %= track_bits;
    return (data[bit_offset / 8] >> (7 - (bit_offset % 8))) & 1;
}

static uint32_t mfm_read_long(const uint8_t* data, size_t track_bits, size_t bit_offset) {
    uint32_t value = 0;
    for (size_t bit = 0; bit < 32; ++bit) {
        value = (value << 1) | mfm_read_track_bit(data, track_bits, bit_offset + bit);
    }
    return value;
}

static void mfm_write_be_long(uint8_t* data, uint32_t value) {
    data[0] = (uint8_t)(value >> 24);
    data[1] = (uint8_t)(value >> 16);
    data[2] = (uint8_t)(value >> 8);
    data[3] = (uint8_t)value;
}

static uint32_t mfm_checksum_encoded_longs(const uint8_t* track_data, size_t track_bits,
                                           size_t encoded_offset, size_t long_count) {
    uint32_t checksum = 0;
    for (size_t index = 0; index < long_count; ++index) {
        checksum ^= mfm_read_long(track_data, track_bits, encoded_offset + index * 32U);
    }
    return checksum & MFM_AMIGA_MASK;
}

static bool mfm_decode_amiga_data(const uint8_t* track_data, size_t track_bits, size_t encoded_offset, uint8_t* decoded_data, size_t decoded_size) {
    if (track_bits == 0 || track_bits < decoded_size * 16 || decoded_size % sizeof(uint32_t) != 0) {
        return false;
    }

    for (size_t offset = 0; offset < decoded_size; offset += sizeof(uint32_t)) {
        size_t   long_index = offset / sizeof(uint32_t);
        size_t   encoded_odd_offset = encoded_offset + long_index * 32;
        size_t   encoded_even_offset = encoded_offset + (decoded_size / sizeof(uint32_t)) * 32 + long_index * 32;
        uint32_t odd_bits = mfm_read_long(track_data, track_bits, encoded_odd_offset);
        uint32_t even_bits = mfm_read_long(track_data, track_bits, encoded_even_offset);
        mfm_write_be_long(decoded_data + offset, ((odd_bits & MFM_AMIGA_MASK) << 1) | (even_bits & MFM_AMIGA_MASK));
    }

    return true;
}

size_t mfm_decode_amiga_track_bits(
    const uint8_t*    track_data,
    size_t            track_bits,
    uint32_t          cylinder,
    uint32_t          head,
    uint8_t*          image_data,
    size_t            image_sector_count,
    bool*             sectors_decoded,
    MFM_Decode_Stats* stats) {
    uint8_t  sector_header[MFM_AMIGA_HEADER_SIZE];
    uint8_t  sector_data[SECTOR_SIZE];
    size_t   decoded_count = 0;
    uint8_t  expected_track = (uint8_t)(cylinder * HEADS_PER_CYLINDER + head);
    uint16_t sync_value = 0;

    if (stats) {
        memset(stats, 0, sizeof(*stats));
    }

    if (!track_data || !image_data || !sectors_decoded || track_bits < MFM_AMIGA_SECTOR_SIZE * 8U) {
        return 0;
    }

    for (size_t bit_offset = 0; bit_offset < track_bits + 15; ++bit_offset) {
        sync_value = (uint16_t)((sync_value << 1) | mfm_read_track_bit(track_data, track_bits, bit_offset));
        if (bit_offset < 15 || sync_value != MFM_AMIGA_SYNC_WORD_VALUE) {
            continue;
        }
        if (stats) stats->syncs_found++;

        size_t sync_offset = bit_offset - 15;
        size_t encoded_sector_offset = sync_offset + 16U;
        if ((mfm_read_long(track_data, track_bits, sync_offset) >> 16) == MFM_AMIGA_SYNC_WORD_VALUE &&
            (mfm_read_long(track_data, track_bits, sync_offset) & 0xffffU) == MFM_AMIGA_SYNC_WORD_VALUE) {
            encoded_sector_offset += 16U;
        }
        if (!mfm_decode_amiga_data(track_data, track_bits, encoded_sector_offset, sector_header, sizeof(sector_header))) {
            continue;
        }

        if (sector_header[0] != 0xff) {
            if (stats) stats->wrong_format_headers++;
            continue;
        }
        if (sector_header[1] != expected_track) {
            if (stats) stats->wrong_track_headers++;
        }
        if (sector_header[2] >= SECTORS_PER_TRACK) {
            if (stats) stats->invalid_sector_headers++;
            continue;
        }
        if (stats) stats->valid_headers++;

        size_t encoded_header_checksum_offset = encoded_sector_offset +
                                                (MFM_AMIGA_HEADER_SIZE + MFM_AMIGA_LABEL_SIZE) * 16U;
        uint32_t header_checksum = mfm_checksum_encoded_longs(
            track_data, track_bits, encoded_sector_offset,
            (MFM_AMIGA_HEADER_SIZE + MFM_AMIGA_LABEL_SIZE) * 2U / sizeof(uint32_t));
        header_checksum ^= mfm_checksum_encoded_longs(
            track_data, track_bits, encoded_header_checksum_offset,
            MFM_AMIGA_CHECKSUM_SIZE * 2U / sizeof(uint32_t));
        if (header_checksum != 0) {
            if (stats) stats->header_checksum_failures++;
            continue;
        }

        size_t sector_index = (cylinder * HEADS_PER_CYLINDER + head) * SECTORS_PER_TRACK + sector_header[2];
        if (sector_index >= image_sector_count || sectors_decoded[sector_index]) {
            if (stats) stats->duplicate_sectors++;
            continue;
        }

        size_t   encoded_data_offset = encoded_sector_offset + (MFM_AMIGA_HEADER_SIZE + MFM_AMIGA_LABEL_SIZE + (2U * MFM_AMIGA_CHECKSUM_SIZE)) * 16U;
        size_t   encoded_data_checksum_offset = encoded_header_checksum_offset + MFM_AMIGA_CHECKSUM_SIZE * 16U;
        uint32_t data_checksum = mfm_checksum_encoded_longs(
            track_data, track_bits, encoded_data_checksum_offset,
            MFM_AMIGA_CHECKSUM_SIZE * 2U / sizeof(uint32_t));
        data_checksum ^= mfm_checksum_encoded_longs(
            track_data, track_bits, encoded_data_offset, SECTOR_SIZE * 2U / sizeof(uint32_t));
        if (data_checksum != 0) {
            if (stats) stats->data_checksum_failures++;
            continue;
        }
        if (!mfm_decode_amiga_data(track_data, track_bits, encoded_data_offset, sector_data, sizeof(sector_data))) {
            continue;
        }

        memcpy(image_data + sector_index * SECTOR_SIZE, sector_data, SECTOR_SIZE);
        sectors_decoded[sector_index] = true;
        decoded_count++;
    }

    return decoded_count;
}

size_t mfm_decode_amiga_track(
    const uint8_t* track_data,
    size_t         track_size,
    uint32_t       cylinder,
    uint32_t       head,
    uint8_t*       image_data,
    size_t         image_sector_count,
    bool*          sectors_decoded) {
    if (track_size > SIZE_MAX / 8U) {
        return 0;
    }
    return mfm_decode_amiga_track_bits(track_data, track_size * 8U, cylinder, head,
                                       image_data, image_sector_count, sectors_decoded, NULL);
}
