/*
 *     xDMS  v1.3  -  Portable DMS archive unpacker  -  Public Domain
 *     Written by     Andre Rodrigues de la Rocha  <adlroc@usa.net>
 *
 *
 */

#include "cdata.h"
#include "u_quick.h"
#include "getbits.h"

#define QBITMASK 0xff

uint16_t quick_text_loc;

uint16_t Unpack_QUICK(uint8_t *in, uint8_t *out, uint16_t origsize) {
    uint16_t i, j;
    uint8_t *outend;

    initbitbuf(in);

    outend = out + origsize;
    while (out < outend) {
        if (GETBITS(1) != 0) {
            DROPBITS(1);
            *out++ = text[quick_text_loc++ & QBITMASK] = (uint8_t)GETBITS(8);
            DROPBITS(8);
        } else {
            DROPBITS(1);
            j = (uint16_t)(GETBITS(2) + 2);
            DROPBITS(2);
            i = (uint16_t)(quick_text_loc - GETBITS(8) - 1);
            DROPBITS(8);
            if (j > outend - out) return 1;
            while (j--) {
                *out++ = text[quick_text_loc++ & QBITMASK] = text[i++ & QBITMASK];
            }
        }
    }
    quick_text_loc = (uint16_t)((quick_text_loc + 5) & QBITMASK);

    return dms_bit_error ? 1 : 0;
}
