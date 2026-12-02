#include "eadf.h"

#include <string.h>

#include "common.h"
#include "constants.h"
#include "globals.h"
#include "logs.h"
#include "mfm.h"
#include "utils.h"

#define EADF_HEADER_SIZE 12U
#define EADF_TRACK_HEADER_SIZE 12U
#define EADF_STANDARD_TRACK_TYPE 0U
#define EADF_RAW_TRACK_TYPE 1U

mem_buffer_t eadf_decode_to_adf(mem_buffer_t source) {
    static const uint8_t magic[] = {'U', 'A', 'E', '-', '1', 'A', 'D', 'F'};
    const size_t         standard_image_size = NUM_SECTORS * SECTOR_SIZE;
    const size_t         standard_track_size = SECTORS_PER_TRACK * SECTOR_SIZE;
    uint16_t             track_count;
    size_t               table_size;
    size_t               data_offset;
    size_t               decoded_sector_count = 0;
    size_t               incomplete_track_count = 0;
    size_t               unformatted_track_count = 0;
    bool                 sectors_decoded[NUM_SECTORS] = {false};
    mem_buffer_t         output = mem_buffer_init();

    if (!source.data || source.size < EADF_HEADER_SIZE || memcmp(source.data, magic, sizeof(magic)) != 0) {
        log_message(LOG_ERROR, "Invalid or truncated Extended ADF header.\n");
        return output;
    }

    track_count = swap_uint16_ptr_endian(source.data + 10);
    if (track_count < CYLINDERS * HEADS_PER_CYLINDER ||
        track_count > (source.size - EADF_HEADER_SIZE) / EADF_TRACK_HEADER_SIZE) {
        log_message(LOG_ERROR, "Extended ADF declares an invalid track count: %u.\n", track_count);
        return output;
    }

    table_size = (size_t)track_count * EADF_TRACK_HEADER_SIZE;
    data_offset = EADF_HEADER_SIZE + table_size;
    output = mem_buffer_alloc(standard_image_size);
    if (!output.data) {
        log_message(LOG_ERROR, ERROR_MEMORY_ALLOCATION_FAILED);
        return mem_buffer_init();
    }
    memset(output.data, 0, standard_image_size);

    for (uint16_t track = 0; track < track_count; ++track) {
        const uint8_t* entry = source.data + EADF_HEADER_SIZE + (size_t)track * EADF_TRACK_HEADER_SIZE;
        const uint8_t* track_data;
        uint32_t       byte_length = swap_uint32_ptr_endian(entry + 4);
        uint32_t       bit_length = swap_uint32_ptr_endian(entry + 8);
        uint8_t        track_type = entry[3];
        uint8_t        revolutions = entry[2] + 1;
        bool           required_track = track < CYLINDERS * HEADS_PER_CYLINDER;

        if (byte_length > source.size - data_offset) {
            log_message(LOG_ERROR, "Extended ADF track %u data exceeds the image size.\n", track);
            goto invalid;
        }
        track_data = source.data + data_offset;
        data_offset += byte_length;

        if (!required_track && byte_length == 0 && bit_length == 0) {
            continue;
        }
        if (revolutions != 1) {
            log_message(LOG_ERROR, "Extended ADF track %u uses %u revolutions; only one revolution is supported.\n", track, revolutions);
            goto invalid;
        }
        if (bit_length > (uint64_t)byte_length * 8U) {
            log_message(LOG_ERROR, "Extended ADF track %u declares %u bits in a %u-byte record.\n", track, bit_length, byte_length);
            goto invalid;
        }
        if (track_type > EADF_RAW_TRACK_TYPE) {
            log_message(LOG_ERROR, "Extended ADF track %u uses unsupported type %u.\n", track, track_type);
            goto invalid;
        }
        if (!required_track) {
            continue;
        }

        if (bit_length == 0) {
            unformatted_track_count++;
            incomplete_track_count++;
            if (show_verbose_messages) {
                log_message(LOG_WARNING, "Extended ADF track %u (T%02u.%u) is unformatted; its sectors will be zero-filled.\n",
                            track, track / HEADS_PER_CYLINDER, track % HEADS_PER_CYLINDER);
            }
            continue;
        }

        if (track_type == EADF_STANDARD_TRACK_TYPE) {
            if (byte_length < standard_track_size || bit_length != standard_track_size * 8U) {
                incomplete_track_count++;
                if (show_verbose_messages) {
                    log_message(LOG_WARNING,
                                "Extended ADF standard track %u (T%02u.%u) has %u bytes/%u bits instead of a decoded %zu-byte track; its sectors will be zero-filled.\n",
                                track, track / HEADS_PER_CYLINDER, track % HEADS_PER_CYLINDER,
                                byte_length, bit_length, standard_track_size);
                }
                continue;
            }
            memcpy(output.data + (size_t)track * standard_track_size, track_data, standard_track_size);
            for (uint32_t sector = 0; sector < SECTORS_PER_TRACK; ++sector) {
                sectors_decoded[(size_t)track * SECTORS_PER_TRACK + sector] = true;
            }
            decoded_sector_count += SECTORS_PER_TRACK;
        } else {
            MFM_Decode_Stats stats;
            size_t           decoded = mfm_decode_amiga_track_bits(
                track_data, bit_length, track / HEADS_PER_CYLINDER, track % HEADS_PER_CYLINDER,
                output.data, NUM_SECTORS, sectors_decoded, &stats);
            decoded_sector_count += decoded;
            if (decoded != SECTORS_PER_TRACK) {
                incomplete_track_count++;
                if (show_verbose_messages) {
                    log_message(LOG_WARNING,
                                "Extended ADF raw track %u (T%02u.%u) decoded %zu/%u sectors: syncs=%zu, valid headers=%zu, alternate track headers=%zu, wrong format=%zu, invalid sector=%zu, bad header checksum=%zu, bad data checksum=%zu, duplicates=%zu; missing sectors will be zero-filled.\n",
                                track, track / HEADS_PER_CYLINDER, track % HEADS_PER_CYLINDER,
                                decoded, SECTORS_PER_TRACK, stats.syncs_found, stats.valid_headers,
                                stats.wrong_track_headers, stats.wrong_format_headers,
                                stats.invalid_sector_headers, stats.header_checksum_failures,
                                stats.data_checksum_failures, stats.duplicate_sectors);
                }
            }
        }
    }

    if (data_offset != source.size) {
        log_message(LOG_ERROR, "Extended ADF has %zu trailing bytes after its track records.\n", source.size - data_offset);
        goto invalid;
    }
    if (decoded_sector_count != NUM_SECTORS) {
        log_message(LOG_WARNING,
                    "Extended ADF recovery decoded %zu/%u standard sectors; %zu track(s) were incomplete and %zu unformatted. Missing or nonstandard sectors were zero-filled.\n",
                    decoded_sector_count, NUM_SECTORS, incomplete_track_count, unformatted_track_count);
    }
    output.size = standard_image_size;
    return output;

invalid:
    mem_buffer_free(&output);
    return mem_buffer_init();
}
