#include "pp.h"

#define PP_HEADER_SIZE 8u
#define PP_TRAILER_SIZE 4u

typedef struct
{
    const uint8_t* begin;
    const uint8_t* cursor;
    uint8_t        value;
    uint8_t        available_bits;
} PpBitReader;

static uint32_t read_u24_be(const uint8_t* value) {
    return ((uint32_t)value[0] << 16) | ((uint32_t)value[1] << 8) | value[2];
}

static bool pp_read_bits(PpBitReader* reader, uint32_t count, uint32_t* result) {
    uint32_t value = 0;

    while (count-- > 0) {
        if (reader->available_bits == 0) {
            if (reader->cursor == reader->begin) return false;
            reader->value = *--reader->cursor;
            reader->available_bits = 8;
        }
        value = (value << 1) | (reader->value & 1u);
        reader->value >>= 1;
        reader->available_bits--;
    }

    *result = value;
    return true;
}

uint32_t pp_depackedlen(const mem_buffer_t* packed) {
    if (!packed || !packed->data || packed->size < PP_HEADER_SIZE + PP_TRAILER_SIZE ||
        packed->data[0] != 'P' || packed->data[1] != 'P' ||
        packed->data[2] != '2' || packed->data[3] != '0') {
        return 0;
    }

    return read_u24_be(packed->data + packed->size - PP_TRAILER_SIZE);
}

bool pp_depack(const mem_buffer_t* packed, mem_buffer_t* output) {
    PpBitReader    reader;
    const uint8_t* offset_bit_counts;
    uint8_t*       destination;
    size_t         remaining;
    uint32_t       value;

    if (!packed || !packed->data || !output || !output->data || output->size == 0 ||
        pp_depackedlen(packed) != output->size) {
        return false;
    }

    offset_bit_counts = packed->data + 4;
    for (size_t index = 0; index < 4; index++) {
        if (offset_bit_counts[index] > 32) return false;
    }

    reader.begin = packed->data + PP_HEADER_SIZE;
    reader.cursor = packed->data + packed->size - PP_TRAILER_SIZE;
    reader.value = 0;
    reader.available_bits = 0;
    if (!pp_read_bits(&reader, packed->data[packed->size - 1], &value)) return false;

    destination = output->data + output->size;
    remaining = output->size;

    while (remaining > 0) {
        if (!pp_read_bits(&reader, 1, &value)) return false;

        if (value == 0) {
            size_t literal_count = 0;
            do {
                if (!pp_read_bits(&reader, 2, &value) || literal_count >= remaining || value > remaining - 1 - literal_count) {
                    return false;
                }
                literal_count += value;
            } while (value == 3);

            do {
                if (!pp_read_bits(&reader, 8, &value)) return false;
                *--destination = (uint8_t)value;
                remaining--;
            } while (literal_count-- > 0);

            if (remaining == 0) return true;
        }

        uint32_t match_class;
        uint32_t offset;
        size_t   match_length;

        if (!pp_read_bits(&reader, 2, &match_class)) return false;
        match_length = (size_t)match_class + 1;

        if (match_class == 3) {
            if (!pp_read_bits(&reader, 1, &value)) return false;
            if (!pp_read_bits(&reader, value == 0 ? 7 : offset_bit_counts[match_class], &offset)) return false;

            do {
                if (!pp_read_bits(&reader, 3, &value) || match_length >= remaining || value > remaining - 1 - match_length) {
                    return false;
                }
                match_length += value;
            } while (value == 7);
        } else if (!pp_read_bits(&reader, offset_bit_counts[match_class], &offset)) {
            return false;
        }

        if (match_length >= remaining || (size_t)offset >= output->size - remaining) return false;

        do {
            destination--;
            destination[0] = destination[(size_t)offset + 1];
            remaining--;
        } while (match_length-- > 0);
    }

    return true;
}
