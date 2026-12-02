/*
 *     xDMS  v1.3  -  Portable DMS archive unpacker  -  Public Domain
 *     Written by     Andre Rodrigues de la Rocha  <adlroc@usa.net>
 *
 *     Run Length Encoding decompression function used in most
 *     modes after decompression by other algorithm
 *
 */

#include <string.h>
#include "cdata.h"
#include "u_rle.h"

uint16_t Unpack_RLE_Bounded(const uint8_t *input, uint16_t input_size,
                            uint8_t *output, uint16_t output_size) {
    size_t input_pos = 0;
    size_t output_pos = 0;
    while (output_pos < output_size) {
        uint16_t count = 1;
        uint8_t  value;
        if (input_pos >= input_size) return 1;
        value = input[input_pos++];
        if (value == 0x90) {
            if (input_pos >= input_size) return 1;
            count = input[input_pos++];
            if (count == 0) {
                count = 1;
            } else {
                if (input_pos >= input_size) return 1;
                value = input[input_pos++];
                if (count == 0xff) {
                    if (input_size - input_pos < 2) return 1;
                    count = (uint16_t)((input[input_pos] << 8) | input[input_pos + 1]);
                    input_pos += 2;
                }
            }
        }
        if (count > output_size - output_pos) return 1;
        memset(output + output_pos, value, count);
        output_pos += count;
    }
    return 0;
}
