/*
 *     xDMS  v1.3  -  Portable DMS archive unpacker  -  Public Domain
 *     Written by     Andre Rodrigues de la Rocha  <adlroc@usa.net>
 *
 *     Main decompression functions used in MEDIUM mode
 *
 */

#include "cdata.h"
#include "u_medium.h"
#include "getbits.h"
#include "tables.h"

#define MBITMASK 0x3fff

uint16_t medium_text_loc;

uint16_t Unpack_MEDIUM(uint8_t *in, uint8_t *out, uint16_t origsize) {
    uint16_t i, j, c;
    uint8_t  u, *outend;

    initbitbuf(in);

    outend = out + origsize;
    while (out < outend) {
        if (GETBITS(1) != 0) {
            DROPBITS(1);
            *out++ = text[medium_text_loc++ & MBITMASK] = (uint8_t)GETBITS(8);
            DROPBITS(8);
        } else {
            DROPBITS(1);
            c = GETBITS(8);
            DROPBITS(8);
            j = (uint16_t)(d_code[c] + 3);
            u = d_len[c];
            c = (uint16_t)(((c << u) | GETBITS(u)) & 0xff);
            DROPBITS(u);
            u = d_len[c];
            c = (uint16_t)((d_code[c] << 8) | (((c << u) | GETBITS(u)) & 0xff));
            DROPBITS(u);
            i = (uint16_t)(medium_text_loc - c - 1);

            if (j > outend - out) return 1;
            while (j--) *out++ = text[medium_text_loc++ & MBITMASK] = text[i++ & MBITMASK];
        }
    }
    medium_text_loc = (uint16_t)((medium_text_loc + 66) & MBITMASK);

    return dms_bit_error ? 1 : 0;
}
