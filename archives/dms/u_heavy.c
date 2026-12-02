/*
 *     xDMS  v1.3  -  Portable DMS archive unpacker  -  Public Domain
 *     Written by     Andre Rodrigues de la Rocha  <adlroc@usa.net>
 *
 *     Lempel-Ziv-Huffman decompression functions used in Heavy 1 & 2
 *     compression modes. Based on LZH decompression functions from
 *     UNIX LHA made by Masaru Oki
 *
 */

#include "cdata.h"
#include "u_heavy.h"
#include "getbits.h"
#include "maketbl.h"

#define NC 510
#define NPT 20
#define N1 510
#define OFFSET 253

uint16_t        left[2 * NC - 1], right[2 * NC - 1 + 9];
static uint8_t  c_len[NC], pt_len[NPT];
static uint16_t c_table[4096], pt_table[256];
static uint16_t np;
static uint16_t tree_np;
uint16_t        heavy_text_loc, heavy_lastlen;

static uint16_t read_tree_c(void);
static uint16_t read_tree_p(void);
INLINE uint16_t decode_c(void);
INLINE uint16_t decode_p(void);

void Reset_HEAVY(void) {
    tree_np = 0;
}

uint16_t Unpack_HEAVY(uint8_t *in, uint8_t *out, uint8_t flags, uint16_t origsize) {
    uint16_t j, i, c, bitmask;
    uint8_t *outend;

    /*  Heavy 1 uses a 4Kb dictionary,  Heavy 2 uses 8Kb  */

    if (flags & 8) {
        np = 15;
        bitmask = 0x1fff;
    } else {
        np = 14;
        bitmask = 0x0fff;
    }

    initbitbuf(in);

    if (flags & 2) {
        tree_np = 0;
        if (read_tree_c()) return 1;
        if (read_tree_p()) return 2;
        tree_np = np;
    }
    if (tree_np != np) return 1;

    outend = out + origsize;

    while (out < outend) {
        c = decode_c();
        if (dms_bit_error) return 1;
        if (c < 256) {
            *out++ = text[heavy_text_loc++ & bitmask] = (uint8_t)c;
        } else {
            j = (uint16_t)(c - OFFSET);
            i = (uint16_t)(heavy_text_loc - decode_p() - 1);
            if (dms_bit_error || j > outend - out) return 1;
            while (j--) *out++ = text[heavy_text_loc++ & bitmask] = text[i++ & bitmask];
        }
    }

    return dms_bit_error ? 1 : 0;
}

INLINE uint16_t decode_c(void) {
    uint16_t i, j, m;

    j = c_table[GETBITS(12)];
    if (j < N1) {
        DROPBITS(c_len[j]);
    } else {
        DROPBITS(12);
        i = GETBITS(16);
        m = 0x8000;
        do {
            if (j >= 2 * NC - 1 || !m) {
                dms_bit_error = 1;
                return 0;
            }
            if (i & m)
                j = right[j];
            else
                j = left[j];
            m >>= 1;
        } while (j >= N1);
        DROPBITS(c_len[j] - 12);
    }
    return j;
}

INLINE uint16_t decode_p(void) {
    uint16_t i, j, m;

    j = pt_table[GETBITS(8)];
    if (j < np) {
        DROPBITS(pt_len[j]);
    } else {
        DROPBITS(8);
        i = GETBITS(16);
        m = 0x8000;
        do {
            if (j >= 2 * np - 1 || !m) {
                dms_bit_error = 1;
                return 0;
            }
            if (i & m)
                j = right[j];
            else
                j = left[j];
            m >>= 1;
        } while (j >= np);
        DROPBITS(pt_len[j] - 8);
    }

    if (j != np - 1) {
        if (j > 0) {
            j = (uint16_t)(GETBITS(i = (uint16_t)(j - 1)) | (1U << (j - 1)));
            DROPBITS(i);
        }
        heavy_lastlen = j;
    }

    return heavy_lastlen;
}

static uint16_t read_tree_c(void) {
    uint16_t i, n;

    n = GETBITS(9);
    DROPBITS(9);
    if (n > NC) return 1;
    if (n > 0) {
        for (i = 0; i < n; i++) {
            c_len[i] = (uint8_t)GETBITS(5);
            DROPBITS(5);
        }
        for (i = n; i < 510; i++) c_len[i] = 0;
        if (make_table(510, c_len, 12, c_table)) return 1;
    } else {
        n = GETBITS(9);
        DROPBITS(9);
        if (n >= NC) return 1;
        for (i = 0; i < 510; i++) c_len[i] = 0;
        for (i = 0; i < 4096; i++) c_table[i] = n;
    }
    return 0;
}

static uint16_t read_tree_p(void) {
    uint16_t i, n;

    n = GETBITS(5);
    DROPBITS(5);
    if (n > np) return 1;
    if (n > 0) {
        for (i = 0; i < n; i++) {
            pt_len[i] = (uint8_t)GETBITS(4);
            DROPBITS(4);
        }
        for (i = n; i < np; i++) pt_len[i] = 0;
        if (make_table(np, pt_len, 8, pt_table)) return 1;
    } else {
        n = GETBITS(5);
        DROPBITS(5);
        if (n >= np) return 1;
        for (i = 0; i < np; i++) pt_len[i] = 0;
        for (i = 0; i < 256; i++) pt_table[i] = n;
    }
    return 0;
}
