/*
 *     xDMS  v1.3  -  Portable DMS archive unpacker  -  Public Domain
 *     Written by     Andre Rodrigues de la Rocha  <adlroc@usa.net>
 *
 *     Handles the processing of a single DMS archive
 *
 */

#define HEADLEN 56
#define THLEN 20
#define TRACK_BUFFER_LEN 32000
#define TEMP_BUFFER_LEN 32000
#define VERSION "1.3.3"
#define FNAME_MAXC 512
#define DMS_CMD_VERIFY 5

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <assert.h>

#include "../../utils/common.h"
#include "cdata.h"
#include "u_init.h"
#include "u_rle.h"
#include "u_quick.h"
#include "u_medium.h"
#include "u_deep.h"
#include "u_heavy.h"
#include "getbits.h"
#include "crc_csum.h"
#include "../../utils/adf_operations.h"
#include "../../utils/print.h"
#include "../../utils/color.h"
#include "dms.h"

static uint16_t Process_Track(uint8_t *, uint8_t *, uint16_t, uint16_t);
static uint16_t Unpack_Track(uint8_t *, uint8_t *, uint16_t, uint16_t, uint16_t, uint8_t, uint8_t);
static void     printbandiz(uint8_t *, uint16_t);
static void     dms_decrypt(uint8_t *, uint16_t);
static uint16_t dms_find_key(uint8_t *, uint8_t *, uint16_t *);

uint16_t extractDMS(const mem_buffer_t *input, mem_buffer_t *output);

static char     modes[7][7] = {"NOCOMP", "SIMPLE", "QUICK ", "MEDIUM", "DEEP  ", "HEAVY1", "HEAVY2"};
static uint16_t PWDCRC;

static const uint8_t *inbuf;
static size_t         insize;
static size_t         inpos;
static uint8_t       *outbuf;
static size_t         outpos;

static size_t In_Read(void *buf, size_t elem_size, size_t elem_count) {
    const size_t num_bytes = elem_size * elem_count;
    if (inpos + num_bytes > insize)
        return 0;
    memcpy(buf, inbuf + inpos, num_bytes);
    inpos += num_bytes;
    return num_bytes;
}

static size_t Out_Write(void *buf, size_t elem_size, size_t elem_count) {
    const size_t num_bytes = elem_size * elem_count;
#ifdef __linux__
    /* The native DMS adapter accepts at most one HD disk. */
    if (num_bytes > (size_t)NUM_SECTORS_HD * SECTOR_SIZE - outpos) return 0;
#endif
    uint8_t     *new_buf = realloc(outbuf, outpos + num_bytes);
    if (!new_buf) {
        free(outbuf);
        outbuf = NULL;
        return 0;
    }
    outbuf = new_buf;

    memcpy(outbuf + outpos, buf, num_bytes);
    outpos += num_bytes;

    return num_bytes;
}

uint8_t *text;

#ifdef __linux__
int OverrideErrors = 0;
#else
int OverrideErrors = 1;
#endif

// New entry point for vAmiga (Dirk Hoffmann)
uint16_t extractDMS(const mem_buffer_t *input, mem_buffer_t *output) {
    const uint8_t *in;
    size_t         inSize;
    uint16_t       cmd = CMD_UNPACK;
    uint16_t       PCRC = 0;
    uint16_t       pwd = 0;

    uint16_t from, to, geninfo, c_version, cmode, hcrc, disktype, ret;
    uint32_t pkfsize, unpkfsize;
    uint8_t *b1, *b2;
    time_t   date;

    if (!output) return ERR_CANTOPENOUT;
    *output = mem_buffer_init();
    if (!input || !input->data || input->size == 0) return ERR_CANTOPENIN;

    in = input->data;
    inSize = input->size;

    assert(!outbuf);

    inbuf = in;
    insize = inSize;
    inpos = 0;
    outbuf = NULL;
    outpos = 0;

    b1 = (uint8_t *)calloc((size_t)TRACK_BUFFER_LEN, 1);
    if (!b1) return ERR_NOMEMORY;
    b2 = (uint8_t *)calloc((size_t)TRACK_BUFFER_LEN, 1);
    if (!b2) {
        ret = ERR_NOMEMORY;
        goto cleanup;
    }
    text = (uint8_t *)calloc((size_t)TEMP_BUFFER_LEN, 1);
    if (!text) {
        ret = ERR_NOMEMORY;
        goto cleanup;
    }

    if (In_Read(b1, 1, HEADLEN) != HEADLEN) {
        ret = ERR_SREAD;
        goto cleanup;
    }

    if ((b1[0] != 'D') || (b1[1] != 'M') || (b1[2] != 'S') || (b1[3] != '!')) {
        /*  Check the first 4 bytes of file to see if it is "DMS!"  */
        ret = ERR_NOTDMS;
        goto cleanup;
    }

    hcrc = (uint16_t)((b1[HEADLEN - 2] << 8) | b1[HEADLEN - 1]);
    /* Header CRC */

    if (hcrc != CreateCRC(b1 + 4, (uint32_t)(HEADLEN - 6))) {
        ret = ERR_HCRC;
        goto cleanup;
    }

    geninfo = (uint16_t)((b1[10] << 8) | b1[11]);                                                                            /* General info about archive */
    date = (time_t)((((uint32_t)b1[12]) << 24) | (((uint32_t)b1[13]) << 16) | (((uint32_t)b1[14]) << 8) | (uint32_t)b1[15]); /* date in standard UNIX/ANSI format */
    from = (uint16_t)((b1[16] << 8) | b1[17]);                                                                               /*  Lowest track in archive. May be incorrect if archive is "appended" */
    to = (uint16_t)((b1[18] << 8) | b1[19]);                                                                                 /*  Highest track in archive. May be incorrect if archive is "appended" */

    pkfsize = (uint32_t)((((uint32_t)b1[21]) << 16) | (((uint32_t)b1[22]) << 8) | (uint32_t)b1[23]);   /*  Length of total packed data as in archive   */
    unpkfsize = (uint32_t)((((uint32_t)b1[25]) << 16) | (((uint32_t)b1[26]) << 8) | (uint32_t)b1[27]); /*  Length of unpacked data. Usually 901120 bytes  */

    c_version = (uint16_t)((b1[46] << 8) | b1[47]); /*  version of DMS used to generate it  */
    disktype = (uint16_t)((b1[50] << 8) | b1[51]);  /*  Type of compressed disk  */
    cmode = (uint16_t)((b1[52] << 8) | b1[53]);     /*  Compression mode mostly used in this archive  */

    PWDCRC = PCRC;

    if (disktype == 7) {
        /*  It's not a DMS compressed disk image, but a FMS archive  */
        ret = ERR_FMS;
        goto cleanup;
    }

    if ((geninfo & 2) && (!pwd)) {
        ret = dms_find_key(b1, b2, &PCRC);
        if (ret != NO_PROBLEM) goto cleanup;
        PWDCRC = PCRC;
        pwd = 1;
    }

    ret = NO_PROBLEM;

    Reset_HEAVY();
    Init_Decrunchers();

    if (cmd != CMD_VIEW) {
        if (cmd == CMD_SHOWBANNER) /*  Banner is in the first track  */
            ret = Process_Track(b1, b2, cmd, (geninfo & 2) ? pwd : 0);
        else {
            while ((ret = Process_Track(b1, b2, cmd, (geninfo & 2) ? pwd : 0)) == NO_PROBLEM)
                ;
        }
    }

    if ((cmd == CMD_VIEWFULL) || (cmd == CMD_SHOWDIZ) || (cmd == CMD_SHOWBANNER)) printf("\n");

    if (ret == DMS_FILE_END) ret = NO_PROBLEM;

    /*  Used to give an error message, but I have seen some DMS  */
    /*  files with texts or zeros at the end of the valid data   */
    /*  So, when we find something that is not a track header,   */
    /*  we suppose that the valid data is over. And say it's ok. */
    if (ret == ERR_NOTTRACK) ret = NO_PROBLEM;

cleanup:
    dms_input_end = NULL;
    free(b1);
    free(b2);
    free(text);

    *output = mem_buffer_own(outbuf, outpos);
    outbuf = NULL;

    return ret;
}

uint16_t infoDMS(const mem_buffer_t *input, uint16_t cmd, uint16_t PCRC, uint16_t pwd) {
    const uint8_t *in;
    size_t         inSize;
    uint16_t       from, to, geninfo, c_version, cmode, hcrc, disktype, pv, ret;
    uint32_t       pkfsize, unpkfsize;
    uint8_t       *b1, *b2;
    time_t         date;

    if (!input || !input->data || input->size == 0) return ERR_CANTOPENIN;

    in = input->data;
    inSize = input->size;
    inbuf = in;
    insize = inSize;
    inpos = 0;

    b1 = (uint8_t *)calloc((size_t)TRACK_BUFFER_LEN, 1);
    if (!b1) return ERR_NOMEMORY;
    b2 = (uint8_t *)calloc((size_t)TRACK_BUFFER_LEN, 1);
    if (!b2) {
        free(b1);
        return ERR_NOMEMORY;
    }
    text = (uint8_t *)calloc((size_t)TEMP_BUFFER_LEN, 1);
    if (!text) {
        free(b1);
        free(b2);
        return ERR_NOMEMORY;
    }

    if (In_Read(b1, 1, HEADLEN) != HEADLEN) {
        free(b1);
        free(b2);
        free(text);
        return ERR_SREAD;
    }

    if ((b1[0] != 'D') || (b1[1] != 'M') || (b1[2] != 'S') || (b1[3] != '!')) {
        /*  Check the first 4 bytes of file to see if it is "DMS!"  */
        free(b1);
        free(b2);
        free(text);
        return ERR_NOTDMS;
    }

    hcrc = (uint16_t)((b1[HEADLEN - 2] << 8) | b1[HEADLEN - 1]);
    /* Header CRC */

    if (hcrc != CreateCRC(b1 + 4, (uint32_t)(HEADLEN - 6))) {
        free(b1);
        free(b2);
        free(text);
        return ERR_HCRC;
    }

    geninfo = (uint16_t)((b1[10] << 8) | b1[11]);                                                                            /* General info about archive */
    date = (time_t)((((uint32_t)b1[12]) << 24) | (((uint32_t)b1[13]) << 16) | (((uint32_t)b1[14]) << 8) | (uint32_t)b1[15]); /* date in standard UNIX/ANSI format */
    from = (uint16_t)((b1[16] << 8) | b1[17]);                                                                               /*  Lowest track in archive. May be incorrect if archive is "appended" */
    to = (uint16_t)((b1[18] << 8) | b1[19]);                                                                                 /*  Highest track in archive. May be incorrect if archive is "appended" */

    pkfsize = (uint32_t)((((uint32_t)b1[21]) << 16) | (((uint32_t)b1[22]) << 8) | (uint32_t)b1[23]);   /*  Length of total packed data as in archive   */
    unpkfsize = (uint32_t)((((uint32_t)b1[25]) << 16) | (((uint32_t)b1[26]) << 8) | (uint32_t)b1[27]); /*  Length of unpacked data. Usually 901120 bytes  */

    c_version = (uint16_t)((b1[46] << 8) | b1[47]); /*  version of DMS used to generate it  */
    disktype = (uint16_t)((b1[50] << 8) | b1[51]);  /*  Type of compressed disk  */
    cmode = (uint16_t)((b1[52] << 8) | b1[53]);     /*  Compression mode mostly used in this archive  */

    PWDCRC = PCRC;

    if ((cmd == CMD_VIEW) || (cmd == CMD_VIEWFULL)) {
        pv = (uint16_t)(c_version / 100);

        char dms_version[32] = {};
        snprintf(dms_version, 32, "%d.%02d", pv, c_version - pv * 100);
        if (geninfo & 0x80) {
            strcat(dms_version, " (registered)");
        } else {
            strcat(dms_version, " (evaluation)");
        }

        print_field_label("DMS version");
        print_field_string(dms_version, FIELD_LEN, C_DEF, SD_NL);

        print_field_label("Created");
        print_field_string(ctime(&date), FIELD_LEN, C_DEF, SD_NOTHING);

        print_field_label("Lowest track");
        print_field_number(from, FIELD_LEN, C_DEF, SD_NL);

        print_field_label("Highest track");
        print_field_number(to, FIELD_LEN, C_DEF, SD_NL);

        print_field_label("Packed size");
        print_field_number(pkfsize, FIELD_LEN, C_DEF, SD_NL);

        print_field_label("Unpacked size");
        print_field_number(unpkfsize, FIELD_LEN, C_DEF, SD_NL);

        print_field_label("Disk type of archive");

        switch (disktype) {
            case 0:
            case 1:
                printf("AmigaOS 1.0 OFS\n");
                break;
            case 2:
                printf("AmigaOS 2.0 FFS\n");
                break;
            case 3:
                printf("AmigaOS 3.0 OFS / International\n");
                break;
            case 4:
                printf("AmigaOS 3.0 FFS / International\n");
                break;
            case 5:
                printf("AmigaOS 3.0 OFS / Dir Cache\n");
                break;
            case 6:
                printf("AmigaOS 3.0 FFS / Dir Cache\n");
                break;
            case 7:
                printf("FMS Amiga System File\n");
                break;
            default:
                printf("Unknown\n");
        }

        print_field_label("Compression mode");
        if (cmode > 6)
            printf("Unknown !\n");
        else
            printf("%s\n", modes[cmode]);

        print_field_label("General info");

        static const char *const flag_names[] = {
          "NoZero", "Encrypted", "Appends", "Banner", "HD",
          "MS-DOS", "DMS_DEV_Fixed", NULL, "FILEID.DIZ"};
        const char *separator = "";
        if ((geninfo == 0) || (geninfo == 0x80)) printf("None");
        for (size_t index = 0; index < sizeof(flag_names) / sizeof(flag_names[0]); index++) {
            if (flag_names[index] && (geninfo & (1u << index))) {
                printf("%s%s", separator, flag_names[index]);
                separator = ", ";
            }
        }
        printf("\n");

        print_field_label("Info Header CRC");
        printf("%04X\n\n", hcrc);
    }

    if (disktype == 7) {
        /*  It's not a DMS compressed disk image, but a FMS archive  */
        free(b1);
        free(b2);
        free(text);
        return ERR_FMS;
    }

    if (cmd == CMD_VIEWFULL) {
        printf(" Track   Plength  Ulength  Cmode   USUM  HCRC  DCRC Cflag\n");
        printf(" ------  -------  -------  ------  ----  ----  ---- -----\n");
    }

    if (((cmd == CMD_UNPACK) || (cmd == CMD_SHOWBANNER)) && (geninfo & 2) && (!pwd)) {
        ret = dms_find_key(b1, b2, &PCRC);
        if (ret != NO_PROBLEM) goto cleanup;
        PWDCRC = PCRC;
        pwd = 1;
    }

    ret = NO_PROBLEM;

    Reset_HEAVY();
    Init_Decrunchers();

    if (cmd != CMD_VIEW) {
        if (cmd == CMD_SHOWBANNER)
            ret = Process_Track(b1, b2, cmd, (geninfo & 2) ? pwd : 0);
        else {
            while ((ret = Process_Track(b1, b2, cmd, (geninfo & 2) ? pwd : 0)) == NO_PROBLEM)
                ;
        }
    }

    if ((cmd == CMD_VIEWFULL) || (cmd == CMD_SHOWDIZ) || (cmd == CMD_SHOWBANNER)) printf("\n");

    if (ret == DMS_FILE_END) ret = NO_PROBLEM;

    if (ret == ERR_NOTTRACK) ret = NO_PROBLEM;

cleanup:
    dms_input_end = NULL;
    free(b1);
    free(b2);
    free(text);

    return ret;
}

static uint16_t Process_Track(uint8_t *b1, uint8_t *b2, uint16_t cmd, uint16_t pwd) {
    uint16_t hcrc, dcrc, usum, number, pklen1, pklen2, unpklen, l, r;
    uint8_t  cmode, flags;

    if (pwd && inpos < insize && insize - inpos < THLEN) return ERR_SREAD;
    l = (uint16_t)In_Read(b1, 1, THLEN);

    if (l != THLEN) {
        if (l == 0)
            return DMS_FILE_END;
        else
            return ERR_SREAD;
    }

    /*  "TR" identifies a Track Header  */
    if ((b1[0] != 'T') || (b1[1] != 'R')) return ERR_NOTTRACK;

    /*  Track Header CRC  */
    hcrc = (uint16_t)((b1[THLEN - 2] << 8) | b1[THLEN - 1]);

    if (CreateCRC(b1, (uint32_t)(THLEN - 2)) != hcrc)
        return ERR_THCRC;

    number = (uint16_t)((b1[2] << 8) | b1[3]);    /*  Number of track  */
    pklen1 = (uint16_t)((b1[6] << 8) | b1[7]);    /*  Length of packed track data as in archive  */
    pklen2 = (uint16_t)((b1[8] << 8) | b1[9]);    /*  Length of data after first unpacking  */
    unpklen = (uint16_t)((b1[10] << 8) | b1[11]); /*  Length of data after subsequent rle unpacking */
    flags = b1[12];                               /*  control flags  */
    cmode = b1[13];                               /*  compression mode used  */
    usum = (uint16_t)((b1[14] << 8) | b1[15]);    /*  Track Data CheckSum AFTER unpacking  */
    dcrc = (uint16_t)((b1[16] << 8) | b1[17]);    /*  Track Data CRC BEFORE unpacking  */

    if (cmode > 6) return ERR_UNKNMODE;
    if (cmd == CMD_VIEWFULL) {
        if (number == 80)
            printf(" FileID   ");
        else if (number == 0xffff)
            printf(" Banner   ");
        else if ((number == 0) && (unpklen == 1024))
            printf(" FakeBB   ");
        else
            printf("   %2d     ", (int16_t)number);

        printf("%5d    %5d   %s  %04X  %04X  %04X    %0d\n", pklen1, unpklen, modes[cmode], usum, hcrc, dcrc, flags);
    }

    if ((pklen1 > TRACK_BUFFER_LEN) || (pklen2 > TRACK_BUFFER_LEN) || (unpklen > TRACK_BUFFER_LEN)) return ERR_BIGTRACK;

    if (In_Read(b1, 1, (size_t)pklen1) != pklen1) return ERR_SREAD;

    if (CreateCRC(b1, (uint32_t)pklen1) != dcrc) {
        if (OverrideErrors && !pwd) {
            fprintf(stderr,
                    "Detected a CRC error on "
                    "track %d, but overriding.\n",
                    number);
        } else {
            return ERR_TDCRC;
        }
    }

    /*  track 80 is FILEID.DIZ, track 0xffff (-1) is Banner  */
    /*  and track 0 with 1024 bytes only is a fake boot block with more advertising */
    /*  FILE_ID.DIZ is never encrypted  */

    if (pwd && (number != 80))
        dms_decrypt(b1, pklen1);

    if ((cmd == CMD_UNPACK && ((number < 80 && unpklen > 2048) || pwd)) || cmd == DMS_CMD_VERIFY) {
        memset(b2, 0, unpklen);

        r = Unpack_Track(b1, b2, pklen1, pklen2, unpklen, cmode, flags);
        if (r != NO_PROBLEM) {
            if (OverrideErrors && !pwd) {
                fprintf(stderr,
                        "Detected an error while "
                        "unpacking track %d, but "
                        "overriding.\n",
                        number);
            } else {
                if (pwd)
                    return ERR_BADPASSWD;
                else
                    return r;
            }
        }
        if (usum != Calc_CheckSum(b2, (uint32_t)unpklen)) {
            if (OverrideErrors && !pwd) {
                fprintf(stderr,
                        "Detected an error after "
                        "unpacking track %d, but "
                        "overriding.\n",
                        number);
            } else {
                if (pwd)
                    return ERR_BADPASSWD;
                else
                    return ERR_CSUM;
            }
        }

        if (cmd == CMD_UNPACK && number < 80 && unpklen > 2048 &&
            Out_Write(b2, 1, (size_t)unpklen) != unpklen)
            return ERR_CANTWRITE;
    }

    if ((cmd == CMD_SHOWBANNER) && (number == 0xffff)) {
        r = Unpack_Track(b1, b2, pklen1, pklen2, unpklen, cmode, flags);
        if (r != NO_PROBLEM) {
            if (OverrideErrors && !pwd) {
                fprintf(stderr,
                        "Detected an error while "
                        "unpacking bannder, but overriding.\n");
            } else {
                if (pwd)
                    return ERR_BADPASSWD;
                else
                    return r;
            }
        }
        if (usum != Calc_CheckSum(b2, (uint32_t)unpklen)) {
            if (OverrideErrors && !pwd) {
                fprintf(stderr,
                        "Detected an error after "
                        "unpacking banner, but overriding.\n");
            } else {
                if (pwd)
                    return ERR_BADPASSWD;
                else
                    return ERR_CSUM;
            }
        }
        printbandiz(b2, unpklen);
    }

    if ((cmd == CMD_SHOWDIZ) && (number == 80)) {
        r = Unpack_Track(b1, b2, pklen1, pklen2, unpklen, cmode, flags);
        if (r != NO_PROBLEM) {
            if (OverrideErrors) {
                fprintf(stderr,
                        "Detected an error while "
                        "unpacking showdiz, but overriding.\n");
            } else {
                return r;
            }
        }
        if (usum != Calc_CheckSum(b2, (uint32_t)unpklen)) {
            if (OverrideErrors) {
                fprintf(stderr,
                        "Detected an error after "
                        "unpacking showdiz, but overriding.\n");
            } else {
                return ERR_CSUM;
            }
        }
        printbandiz(b2, unpklen);
    }

    return NO_PROBLEM;
}

static uint16_t Unpack_Track(uint8_t *b1, uint8_t *b2, uint16_t pklen1, uint16_t pklen2, uint16_t unpklen,
                             uint8_t cmode, uint8_t flags) {
    dms_input_end = b1 + pklen1;
    switch (cmode) {
        case 0:
            /*   No Compression   */
            if (pklen1 != unpklen) return ERR_BADDECR;
            memcpy(b2, b1, (size_t)unpklen);
            break;
        case 1:
            /*   Simple Compression   */
            if (Unpack_RLE_Bounded(b1, pklen1, b2, unpklen)) return ERR_BADDECR;
            break;
        case 2:
            /*   Quick Compression   */
            if (Unpack_QUICK(b1, b2, pklen2)) return ERR_BADDECR;
            if (Unpack_RLE_Bounded(b2, pklen2, b1, unpklen)) return ERR_BADDECR;
            memcpy(b2, b1, (size_t)unpklen);
            break;
        case 3:
            /*   Medium Compression   */
            if (Unpack_MEDIUM(b1, b2, pklen2)) return ERR_BADDECR;
            if (Unpack_RLE_Bounded(b2, pklen2, b1, unpklen)) return ERR_BADDECR;
            memcpy(b2, b1, (size_t)unpklen);
            break;
        case 4:
            /*   Deep Compression   */
            if (Unpack_DEEP(b1, b2, pklen2)) return ERR_BADDECR;
            if (Unpack_RLE_Bounded(b2, pklen2, b1, unpklen)) return ERR_BADDECR;
            memcpy(b2, b1, (size_t)unpklen);
            break;
        case 5:
        case 6:
            /*   Heavy Compression   */
            if (!(flags & 4) && pklen2 != unpklen) return ERR_BADDECR;
            if (cmode == 5) {
                /*   Heavy 1   */
                if (Unpack_HEAVY(b1, b2, flags & 7, pklen2)) return ERR_BADDECR;
            } else {
                /*   Heavy 2   */
                if (Unpack_HEAVY(b1, b2, flags | 8, pklen2)) return ERR_BADDECR;
            }
            if (flags & 4) {
                /*  Unpack with RLE only if this flag is set  */
                if (Unpack_RLE_Bounded(b2, pklen2, b1, unpklen)) return ERR_BADDECR;
                memcpy(b2, b1, (size_t)unpklen);
            }
            break;
        default:
            return ERR_UNKNMODE;
    }

    if (!(flags & 1)) Init_Decrunchers();

    return NO_PROBLEM;
}

/*  DMS uses a lame encryption  */
static void dms_decrypt(uint8_t *p, uint16_t len) {
    uint16_t t;

    while (len--) {
        t = (uint16_t)*p;
        *p++ ^= (uint8_t)PWDCRC;
        PWDCRC = (uint16_t)((PWDCRC >> 1) + t);
    }
}

static uint16_t dms_find_key(uint8_t *packed, uint8_t *unpacked, uint16_t *key) {
    const size_t start = inpos;
    uint16_t     result = ERR_BADPASSWD;

    for (uint32_t candidate = 0; candidate <= UINT16_MAX; candidate++) {
        int      has_disk_data = 0;
        uint16_t track_result;
        inpos = start;
        PWDCRC = (uint16_t)candidate;
        Reset_HEAVY();
        Init_Decrunchers();
        while (1) {
            size_t track_start = inpos;
            track_result = Process_Track(packed, unpacked, DMS_CMD_VERIFY, 1);
            if (track_result != NO_PROBLEM) break;
            if (swap_uint16_ptr_endian(inbuf + track_start + 2) < 80 &&
                swap_uint16_ptr_endian(inbuf + track_start + 10) > 2048) has_disk_data = 1;
        }
        if (has_disk_data && (track_result == DMS_FILE_END || track_result == ERR_NOTTRACK)) {
            *key = (uint16_t)candidate;
            result = NO_PROBLEM;
            break;
        }
        if (track_result != ERR_BADPASSWD) {
            result = track_result == DMS_FILE_END ? ERR_BADPASSWD : track_result;
            break;
        }
    }
    inpos = start;
    return result;
}

static void printbandiz(uint8_t *m, uint16_t len) {
    uint8_t *i, *j;

    i = j = m;
    while (i < m + len) {
        if (*i == 10) {
            *i = 0;
            printf("%s\n", j);
            j = i + 1;
        }
        i++;
    }
}

void errMsg(uint16_t err, char *i, char *o) {
    if (!i) i = "stdin";
    if (!o) o = "stdout";

    switch (err) {
        case NO_PROBLEM:
        case DMS_FILE_END:
            return;
        case ERR_NOMEMORY:
            fprintf(stderr, "Not enough memory for buffers !\n");
            break;
        case ERR_CANTOPENIN:
            fprintf(stderr, "Can't open %s for reading !\n", i);
            break;
        case ERR_CANTOPENOUT:
            fprintf(stderr, "Can't open %s for writing !\n", o);
            break;
        case ERR_NOTDMS:
            fprintf(stderr, "File %s is not a DMS archive !\n", i);
            break;
        case ERR_SREAD:
            fprintf(stderr, "Error reading file %s : unexpected end of file !\n", i);
            break;
        case ERR_HCRC:
            fprintf(stderr, "Error in file %s : header CRC error !\n", i);
            break;
        case ERR_NOTTRACK:
            fprintf(stderr, "Error in file %s : track header not found !\n", i);
            break;
        case ERR_BIGTRACK:
            fprintf(stderr, "Error in file %s : track too big !\n", i);
            break;
        case ERR_THCRC:
            fprintf(stderr, "Error in file %s : track header CRC error !\n", i);
            break;
        case ERR_TDCRC:
            fprintf(stderr, "Error in file %s : track data CRC error !\n", i);
            break;
        case ERR_CSUM:
            fprintf(stderr, "Error in file %s : checksum error after unpacking !\n", i);
            fprintf(stderr, "This file seems ok, but the unpacking failed.\n");
            fprintf(stderr, "This can be caused by a bug in xDMS. Please contact the author\n");
            break;
        case ERR_CANTWRITE:
            fprintf(stderr, "Error : can't write to file %s  !\n", o);
            break;
        case ERR_BADDECR:
            fprintf(stderr, "Error in file %s : error unpacking !\n", i);
            fprintf(stderr, "This file seems ok, but the unpacking failed.\n");
            fprintf(stderr, "This can be caused by a bug in xDMS. Please contact the author\n");
            break;
        case ERR_UNKNMODE:
            fprintf(stderr, "Error in file %s : unknown compression mode used !\n", i);
            break;
        case ERR_NOPASSWD:
            fprintf(stderr, "Can't process file %s : file is encrypted !\n", i);
            break;
        case ERR_BADPASSWD:
            fprintf(stderr, "Error unpacking file %s . The password is probably wrong.\n", i);
            break;
        case ERR_FMS:
            fprintf(stderr, "Error in file %s : this file is not really a compressed disk image, but an FMS archive !\n", i);
            break;
        case ERR_GZIP:
            fprintf(stderr, "Can't convert file %s : gzip failed !\n", i);
            break;
        case ERR_READDISK:
            fprintf(stderr, "Can't extract files from %s : readdisk failed !\n", i);
            break;
        default:
            fprintf(stderr, "Error while processing file  %s : internal error !\n", i);
            break;
    }
}