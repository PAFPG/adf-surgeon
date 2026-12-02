/*
 *     xDMS  v1.3  -  Portable DMS archive unpacker  -  Public Domain
 *     Written by     Andre Rodrigues de la Rocha  <adlroc@usa.net>
 *     Functions/macros to get a variable number of bits
 *
 */

#include "cdata.h"
#include "getbits.h"

uint32_t mask_bits[] = {
  0x000000L, 0x000001L, 0x000003L, 0x000007L, 0x00000fL, 0x00001fL,
  0x00003fL, 0x00007fL, 0x0000ffL, 0x0001ffL, 0x0003ffL, 0x0007ffL,
  0x000fffL, 0x001fffL, 0x003fffL, 0x007fffL, 0x00ffffL, 0x01ffffL,
  0x03ffffL, 0x07ffffL, 0x0fffffL, 0x1fffffL, 0x3fffffL, 0x7fffffL,
  0xffffffL};

uint8_t        *indata, bitcount;
uint32_t        bitbuf;
const uint8_t  *dms_input_end;
int             dms_bit_error;
static uint32_t bits_remaining;

void dms_drop_bits(uint16_t count) {
    if (count > bitcount) {
        dms_bit_error = 1;
        return;
    }
    if (dms_input_end) {
        if (count > bits_remaining) {
            dms_bit_error = 1;
            bits_remaining = 0;
        } else {
            bits_remaining -= count;
        }
    }
    bitcount -= count;
    bitbuf &= mask_bits[bitcount];
    while (bitcount < 16) {
        bitbuf <<= 8;
        if (!dms_input_end || indata < dms_input_end) bitbuf |= *indata++;
        bitcount += 8;
    }
}

void initbitbuf(uint8_t *in) {
    bitbuf = 0;
    bitcount = 0;
    indata = in;
    dms_bit_error = 0;
    bits_remaining = dms_input_end ? (uint32_t)(dms_input_end - in) * 8 : 0;
    DROPBITS(0);
}