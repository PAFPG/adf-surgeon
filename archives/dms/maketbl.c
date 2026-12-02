/*
 *     xDMS  v1.3  -  Portable DMS archive unpacker  -  Public Domain
 *     Written by     Andre Rodrigues de la Rocha  <adlroc@usa.net>
 *
 *     Makes decoding table for Heavy LZH decompression
 *     From  UNIX LHA made by Masaru Oki
 *
 */

#include "cdata.h"
#include "maketbl.h"

static int16_t  c;
static uint16_t n, tblsiz, len, depth, maxdepth, avail;
static uint16_t codeword, bit, *tbl, TabErr;
static uint8_t *blen;

static uint16_t mktbl(void);

uint16_t make_table(uint16_t nchar, uint8_t bitlen[], uint16_t tablebits, uint16_t table[]) {
    n = avail = nchar;
    blen = bitlen;
    tbl = table;
    tblsiz = (uint16_t)(1U << tablebits);
    bit = (uint16_t)(tblsiz / 2);
    maxdepth = (uint16_t)(tablebits + 1);
    depth = len = 1;
    c = -1;
    codeword = 0;
    TabErr = 0;
    mktbl(); /* left subtree */
    if (TabErr) return TabErr;
    mktbl(); /* right subtree */
    if (TabErr) return TabErr;
    if (codeword != tblsiz) return 5;
    return 0;
}

static uint16_t mktbl(void) {
    uint16_t i = 0;

    if (TabErr) return 0;

    if (len == depth) {
        while (++c < n)
            if (blen[c] == len) {
                i = codeword;
                codeword += bit;
                if (codeword > tblsiz) {
                    TabErr = 1;
                    return 0;
                }
                while (i < codeword) tbl[i++] = (uint16_t)c;
                return (uint16_t)c;
            }
        c = -1;
        len++;
        bit >>= 1;
    }
    depth++;
    if (depth < maxdepth) {
        mktbl();
        mktbl();
    } else if (depth > 32) {
        TabErr = 2;
        return 0;
    } else {
        if ((i = avail++) >= 2 * n - 1) {
            TabErr = 3;
            return 0;
        }
        left[i] = mktbl();
        right[i] = mktbl();
        if (codeword >= tblsiz) {
            TabErr = 4;
            return 0;
        }
        if (depth == maxdepth) tbl[codeword++] = i;
    }
    depth--;
    return i;
}
