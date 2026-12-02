/* LZX Extract adapted for memory buffers */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "lzx.h"
#include "../../utils/constants.h"
#include "../../utils/adf_operations.h"
#include "../../utils/color.h"
#include "../../utils/print.h"
#include "../../utils/utils.h"
#include "../../utils/common.h"

/* ---------------------------------------------------------------------- */
/* Global I/O buffer variables (matching user's implementation) */
static const uint8_t *inbuf = NULL;
static size_t         insize = 0;
static size_t         inpos = 0;

static uint8_t *outbuf = NULL;
static size_t   outpos = 0;
#ifdef __linux__
static const int lax_mode = 0;
#else
static const int lax_mode = 1; /* Windows recovery mode accepts damaged archives. */
#endif

/* ---------------------------------------------------------------------- */
/* I/O functions matching user's implementation */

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

/* ---------------------------------------------------------------------- */
/* Original global variables (keeping only what's needed) */

unsigned char info_header[10];
unsigned char archive_header[31];
unsigned char header_filename[256];
unsigned char header_comment[256];

unsigned int  pack_size;
unsigned int  unpack_size;
unsigned int  crc;
unsigned char pack_mode;

struct filename_node
{
    struct filename_node *next;
    unsigned int          length;
    unsigned int          crc;
    char                  filename[256];
};

unsigned char read_buffer[16384];
unsigned char decrunch_buffer[258 + 65536 + 258];

unsigned char *source;
unsigned char *destination;
unsigned char *source_end;
unsigned char *destination_end;

unsigned int decrunch_method;
unsigned int decrunch_length;
unsigned int last_offset;
unsigned int global_control;
int          global_shift;

unsigned char  offset_len[8];
unsigned short offset_table[128];
unsigned char  huffman20_len[20];
unsigned short huffman20_table[96];
unsigned char  literal_len[768];
unsigned short literal_table[5120];

unsigned int sum;

typedef struct
{
    LzxEntryInfo info;
    size_t       block_index;
    uint32_t     block_offset;
} LzxParsedEntry;

typedef struct
{
    size_t   data_offset;
    size_t   first_entry;
    size_t   entry_count;
    uint32_t packed_size;
    uint32_t unpacked_size;
    uint8_t  pack_mode;
} LzxParsedBlock;

typedef struct
{
    const uint8_t  *data;
    size_t          size;
    LzxParsedEntry *entries;
    size_t          entry_count;
    size_t          entry_capacity;
    LzxParsedBlock *blocks;
    size_t          block_count;
    size_t          block_capacity;
} LzxParsedArchive;

static const char *lzx_month_str[16] =
    {
      "jan", "feb", "mar", "apr", "may", "jun", "jul", "aug",
      "sep", "oct", "nov", "dec", "?13", "?14", "?15", "?16"};

/* ---------------------------------------------------------------------- */
/* CRC table and calculation (unchanged) */

static const unsigned int crc_table[256] = {
  0x00000000, 0x77073096, 0xEE0E612C, 0x990951BA, 0x076DC419, 0x706AF48F,
  0xE963A535, 0x9E6495A3, 0x0EDB8832, 0x79DCB8A4, 0xE0D5E91E, 0x97D2D988,
  0x09B64C2B, 0x7EB17CBD, 0xE7B82D07, 0x90BF1D91, 0x1DB71064, 0x6AB020F2,
  0xF3B97148, 0x84BE41DE, 0x1ADAD47D, 0x6DDDE4EB, 0xF4D4B551, 0x83D385C7,
  0x136C9856, 0x646BA8C0, 0xFD62F97A, 0x8A65C9EC, 0x14015C4F, 0x63066CD9,
  0xFA0F3D63, 0x8D080DF5, 0x3B6E20C8, 0x4C69105E, 0xD56041E4, 0xA2677172,
  0x3C03E4D1, 0x4B04D447, 0xD20D85FD, 0xA50AB56B, 0x35B5A8FA, 0x42B2986C,
  0xDBBBC9D6, 0xACBCF940, 0x32D86CE3, 0x45DF5C75, 0xDCD60DCF, 0xABD13D59,
  0x26D930AC, 0x51DE003A, 0xC8D75180, 0xBFD06116, 0x21B4F4B5, 0x56B3C423,
  0xCFBA9599, 0xB8BDA50F, 0x2802B89E, 0x5F058808, 0xC60CD9B2, 0xB10BE924,
  0x2F6F7C87, 0x58684C11, 0xC1611DAB, 0xB6662D3D, 0x76DC4190, 0x01DB7106,
  0x98D220BC, 0xEFD5102A, 0x71B18589, 0x06B6B51F, 0x9FBFE4A5, 0xE8B8D433,
  0x7807C9A2, 0x0F00F934, 0x9609A88E, 0xE10E9818, 0x7F6A0DBB, 0x086D3D2D,
  0x91646C97, 0xE6635C01, 0x6B6B51F4, 0x1C6C6162, 0x856530D8, 0xF262004E,
  0x6C0695ED, 0x1B01A57B, 0x8208F4C1, 0xF50FC457, 0x65B0D9C6, 0x12B7E950,
  0x8BBEB8EA, 0xFCB9887C, 0x62DD1DDF, 0x15DA2D49, 0x8CD37CF3, 0xFBD44C65,
  0x4DB26158, 0x3AB551CE, 0xA3BC0074, 0xD4BB30E2, 0x4ADFA541, 0x3DD895D7,
  0xA4D1C46D, 0xD3D6F4FB, 0x4369E96A, 0x346ED9FC, 0xAD678846, 0xDA60B8D0,
  0x44042D73, 0x33031DE5, 0xAA0A4C5F, 0xDD0D7CC9, 0x5005713C, 0x270241AA,
  0xBE0B1010, 0xC90C2086, 0x5768B525, 0x206F85B3, 0xB966D409, 0xCE61E49F,
  0x5EDEF90E, 0x29D9C998, 0xB0D09822, 0xC7D7A8B4, 0x59B33D17, 0x2EB40D81,
  0xB7BD5C3B, 0xC0BA6CAD, 0xEDB88320, 0x9ABFB3B6, 0x03B6E20C, 0x74B1D29A,
  0xEAD54739, 0x9DD277AF, 0x04DB2615, 0x73DC1683, 0xE3630B12, 0x94643B84,
  0x0D6D6A3E, 0x7A6A5AA8, 0xE40ECF0B, 0x9309FF9D, 0x0A00AE27, 0x7D079EB1,
  0xF00F9344, 0x8708A3D2, 0x1E01F268, 0x6906C2FE, 0xF762575D, 0x806567CB,
  0x196C3671, 0x6E6B06E7, 0xFED41B76, 0x89D32BE0, 0x10DA7A5A, 0x67DD4ACC,
  0xF9B9DF6F, 0x8EBEEFF9, 0x17B7BE43, 0x60B08ED5, 0xD6D6A3E8, 0xA1D1937E,
  0x38D8C2C4, 0x4FDFF252, 0xD1BB67F1, 0xA6BC5767, 0x3FB506DD, 0x48B2364B,
  0xD80D2BDA, 0xAF0A1B4C, 0x36034AF6, 0x41047A60, 0xDF60EFC3, 0xA867DF55,
  0x316E8EEF, 0x4669BE79, 0xCB61B38C, 0xBC66831A, 0x256FD2A0, 0x5268E236,
  0xCC0C7795, 0xBB0B4703, 0x220216B9, 0x5505262F, 0xC5BA3BBE, 0xB2BD0B28,
  0x2BB45A92, 0x5CB36A04, 0xC2D7FFA7, 0xB5D0CF31, 0x2CD99E8B, 0x5BDEAE1D,
  0x9B64C2B0, 0xEC63F226, 0x756AA39C, 0x026D930A, 0x9C0906A9, 0xEB0E363F,
  0x72076785, 0x05005713, 0x95BF4A82, 0xE2B87A14, 0x7BB12BAE, 0x0CB61B38,
  0x92D28E9B, 0xE5D5BE0D, 0x7CDCEFB7, 0x0BDBDF21, 0x86D3D2D4, 0xF1D4E242,
  0x68DDB3F8, 0x1FDA836E, 0x81BE16CD, 0xF6B9265B, 0x6FB077E1, 0x18B74777,
  0x88085AE6, 0xFF0F6A70, 0x66063BCA, 0x11010B5C, 0x8F659EFF, 0xF862AE69,
  0x616BFFD3, 0x166CCF45, 0xA00AE278, 0xD70DD2EE, 0x4E048354, 0x3903B3C2,
  0xA7672661, 0xD06016F7, 0x4969474D, 0x3E6E77DB, 0xAED16A4A, 0xD9D65ADC,
  0x40DF0B66, 0x37D83BF0, 0xA9BCAE53, 0xDEBB9EC5, 0x47B2CF7F, 0x30B5FFE9,
  0xBDBDF21C, 0xCABAC28A, 0x53B39330, 0x24B4A3A6, 0xBAD03605, 0xCDD70693,
  0x54DE5729, 0x23D967BF, 0xB3667A2E, 0xC4614AB8, 0x5D681B02, 0x2A6F2B94,
  0xB40BBE37, 0xC30C8EA1, 0x5A05DF1B, 0x2D02EF8D};

static void crc_calc(unsigned char *memory, unsigned int length) {
    register unsigned int temp;
    if (length) {
        temp = ~sum;
        do {
            temp = crc_table[(*memory++ ^ temp) & 255] ^ (temp >> 8);
        } while (--length);
        sum = ~temp;
    }
}

static uint32_t lzx_read_u32(const uint8_t *value) {
    return ((uint32_t)value[3] << 24) |
           ((uint32_t)value[2] << 16) |
           ((uint32_t)value[1] << 8) |
           (uint32_t)value[0];
}

static void lzx_parsed_archive_free(LzxParsedArchive *archive) {
    if (!archive) return;
    free(archive->entries);
    free(archive->blocks);
    memset(archive, 0, sizeof(*archive));
}

static int lzx_append_entry(LzxParsedArchive *archive, const LzxParsedEntry *entry) {
    if (archive->entry_count == archive->entry_capacity) {
        size_t new_capacity = archive->entry_capacity ? archive->entry_capacity * 2 : 16;
        if (new_capacity < archive->entry_capacity ||
            new_capacity > (size_t)-1 / sizeof(*archive->entries)) return 1;

        LzxParsedEntry *grown = realloc(archive->entries, new_capacity * sizeof(*archive->entries));
        if (!grown) return 1;
        archive->entries = grown;
        archive->entry_capacity = new_capacity;
    }

    archive->entries[archive->entry_count++] = *entry;
    return 0;
}

static int lzx_append_block(LzxParsedArchive *archive, const LzxParsedBlock *block) {
    if (archive->block_count == archive->block_capacity) {
        size_t new_capacity = archive->block_capacity ? archive->block_capacity * 2 : 8;
        if (new_capacity < archive->block_capacity ||
            new_capacity > (size_t)-1 / sizeof(*archive->blocks)) return 1;

        LzxParsedBlock *grown = realloc(archive->blocks, new_capacity * sizeof(*archive->blocks));
        if (!grown) return 1;
        archive->blocks = grown;
        archive->block_capacity = new_capacity;
    }

    archive->blocks[archive->block_count++] = *block;
    return 0;
}

static int lzx_parse_archive(const uint8_t *data, size_t data_size, LzxParsedArchive *archive) {
    size_t         position = 10;
    LzxParsedBlock current_block = {0};

    memset(archive, 0, sizeof(*archive));
    if (!data || data_size < 10 || data[0] != 'L' || data[1] != 'Z' || data[2] != 'X') {
        return 1;
    }
    archive->data = data;
    archive->size = data_size;
    current_block.first_entry = 0;

    while (position < data_size) {
        const uint8_t *header;
        uint8_t        header_copy[31];
        LzxEntryInfo   info = {0};
        LzxParsedEntry parsed_entry = {0};
        size_t         filename_length;
        size_t         comment_length;

        if (data_size - position < 31) goto fail;
        header = data + position;
        position += 31;

        memcpy(header_copy, header, sizeof(header_copy));
        info.attributes = header[0];
        info.reserved_1 = header[1];
        info.unpacked_size = lzx_read_u32(header + 2);
        info.packed_size = lzx_read_u32(header + 6);
        info.machine_type = header[10];
        info.pack_mode = header[11];
        info.flags = header[12];
        info.reserved_2 = header[13];
        info.comment_length = header[14];
        info.extract_version = header[15];
        info.reserved_3 = header[16];
        info.reserved_4 = header[17];
        info.date = ((uint32_t)header[18] << 24) |
                    ((uint32_t)header[19] << 16) |
                    ((uint32_t)header[20] << 8) |
                    (uint32_t)header[21];
        info.data_crc = lzx_read_u32(header + 22);
        info.header_crc = lzx_read_u32(header + 26);
        info.filename_length = header[30];

        header_copy[26] = 0;
        header_copy[27] = 0;
        header_copy[28] = 0;
        header_copy[29] = 0;
        sum = 0;
        crc_calc(header_copy, sizeof(header_copy));

        filename_length = info.filename_length;
        if (data_size - position < filename_length) goto fail;
        crc_calc((unsigned char *)(data + position), (unsigned int)filename_length);
        memcpy(info.filename, data + position, filename_length);
        info.filename[filename_length] = '\0';
        position += filename_length;

        comment_length = info.comment_length;
        if (data_size - position < comment_length) goto fail;
        crc_calc((unsigned char *)(data + position), (unsigned int)comment_length);
        memcpy(info.comment, data + position, comment_length);
        info.comment[comment_length] = '\0';
        position += comment_length;

        if (!lax_mode && sum != info.header_crc) goto fail;

        if (current_block.entry_count == 0) {
            current_block.first_entry = archive->entry_count;
            current_block.pack_mode = info.pack_mode;
        }
        if (UINT32_MAX - current_block.unpacked_size < info.unpacked_size) goto fail;

        parsed_entry.info = info;
        parsed_entry.block_index = archive->block_count;
        parsed_entry.block_offset = current_block.unpacked_size;
        if (lzx_append_entry(archive, &parsed_entry) != 0) goto fail;
        current_block.entry_count++;
        current_block.unpacked_size += info.unpacked_size;

        if (info.packed_size > 0) {
            if ((size_t)info.packed_size > data_size - position) goto fail;
            current_block.data_offset = position;
            current_block.packed_size = info.packed_size;
            current_block.pack_mode = info.pack_mode;
            position += info.packed_size;
            if (lzx_append_block(archive, &current_block) != 0) goto fail;
            memset(&current_block, 0, sizeof(current_block));
            current_block.first_entry = archive->entry_count;
        }
    }

    if (current_block.entry_count > 0 && lzx_append_block(archive, &current_block) != 0) goto fail;
    return 0;

fail:
    lzx_parsed_archive_free(archive);
    return 1;
}

/* ---------------------------------------------------------------------- */
/* Lookup tables (unchanged) */

static const unsigned char table_one[32] = {
  0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13, 14, 14};

static const unsigned int table_two[32] = {
  0, 1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128, 192, 256, 384, 512, 768, 1024,
  1536, 2048, 3072, 4096, 6144, 8192, 12288, 16384, 24576, 32768, 49152};

static const unsigned int table_three[16] = {
  0, 1, 3, 7, 15, 31, 63, 127, 255, 511, 1023, 2047, 4095, 8191, 16383, 32767};

static const unsigned char table_four[34] = {
  0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
  0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};

/* ---------------------------------------------------------------------- */
/* Memory buffer I/O functions */

static size_t mem_read(void *buffer, size_t size, size_t count) {
    return In_Read(buffer, size, count);
}

static size_t mem_write(const void *buffer, size_t size, size_t count) {
    return Out_Write((void *)buffer, size, count);
}

/* ---------------------------------------------------------------------- */
/* Huffman table creation (unchanged) */

static int make_decode_table(int number_symbols, int table_size,
                             unsigned char *length, unsigned short *table) {
    register unsigned char bit_num = 0;
    register int           symbol;
    unsigned int           leaf;
    unsigned int           table_mask, bit_mask, pos, fill, next_symbol, reverse;
    int                    abort = 0;

    pos = 0;
    bit_mask = table_mask = 1 << table_size;
    bit_mask >>= 1;
    bit_num++;

    while ((!abort) && (bit_num <= table_size)) {
        for (symbol = 0; symbol < number_symbols; symbol++) {
            if (length[symbol] == bit_num) {
                reverse = pos;
                leaf = 0;
                fill = table_size;
                do {
                    leaf = (leaf << 1) + (reverse & 1);
                    reverse >>= 1;
                } while (--fill);
                if ((pos += bit_mask) > table_mask) {
                    abort = 1;
                    break;
                }
                fill = bit_mask;
                next_symbol = 1 << bit_num;
                do {
                    table[leaf] = symbol;
                    leaf += next_symbol;
                } while (--fill);
            }
        }
        bit_mask >>= 1;
        bit_num++;
    }

    if ((!abort) && (pos != table_mask)) {
        for (symbol = pos; symbol < table_mask; symbol++) {
            reverse = symbol;
            leaf = 0;
            fill = table_size;
            do {
                leaf = (leaf << 1) + (reverse & 1);
                reverse >>= 1;
            } while (--fill);
            table[leaf] = 0;
        }
        next_symbol = table_mask >> 1;
        pos <<= 16;
        table_mask <<= 16;
        bit_mask = 32768;

        while ((!abort) && (bit_num <= 16)) {
            for (symbol = 0; symbol < number_symbols; symbol++) {
                if (length[symbol] == bit_num) {
                    reverse = pos >> 16;
                    leaf = 0;
                    fill = table_size;
                    do {
                        leaf = (leaf << 1) + (reverse & 1);
                        reverse >>= 1;
                    } while (--fill);
                    for (fill = 0; fill < bit_num - table_size; fill++) {
                        if (table[leaf] == 0) {
                            table[(next_symbol << 1)] = 0;
                            table[(next_symbol << 1) + 1] = 0;
                            table[leaf] = next_symbol++;
                        }
                        leaf = table[leaf] << 1;
                        leaf += (pos >> (15 - fill)) & 1;
                    }
                    table[leaf] = symbol;
                    if ((pos += bit_mask) > table_mask) {
                        abort = 1;
                        break;
                    }
                }
            }
            bit_mask >>= 1;
            bit_num++;
        }
    }
    if (pos != table_mask) abort = 1;
    return (abort);
}

/* ---------------------------------------------------------------------- */
/* Read literal table (adapted for memory I/O) */

static int read_literal_table() {
    register unsigned int control;
    register int          shift;
    unsigned int          temp;
    unsigned int          symbol, pos, count, fix, max_symbol;
    int                   abort = 0;

    control = global_control;
    shift = global_shift;

    if (shift < 0) {
        shift += 16;
        control += *source++ << (8 + shift);
        control += *source++ << shift;
    }

    decrunch_method = control & 7;
    control >>= 3;
    if ((shift -= 3) < 0) {
        shift += 16;
        control += *source++ << (8 + shift);
        control += *source++ << shift;
    }

    if ((!abort) && (decrunch_method == 3)) {
        for (temp = 0; temp < 8; temp++) {
            offset_len[temp] = control & 7;
            control >>= 3;
            if ((shift -= 3) < 0) {
                shift += 16;
                control += *source++ << (8 + shift);
                control += *source++ << shift;
            }
        }
        abort = make_decode_table(8, 7, offset_len, offset_table);
    }

    if (!abort) {
        decrunch_length = (control & 255) << 16;
        control >>= 8;
        if ((shift -= 8) < 0) {
            shift += 16;
            control += *source++ << (8 + shift);
            control += *source++ << shift;
        }
        decrunch_length += (control & 255) << 8;
        control >>= 8;
        if ((shift -= 8) < 0) {
            shift += 16;
            control += *source++ << (8 + shift);
            control += *source++ << shift;
        }
        decrunch_length += (control & 255);
        control >>= 8;
        if ((shift -= 8) < 0) {
            shift += 16;
            control += *source++ << (8 + shift);
            control += *source++ << shift;
        }
    }

    if ((!abort) && (decrunch_method != 1)) {
        pos = 0;
        fix = 1;
        max_symbol = 256;

        do {
            for (temp = 0; temp < 20; temp++) {
                huffman20_len[temp] = control & 15;
                control >>= 4;
                if ((shift -= 4) < 0) {
                    shift += 16;
                    control += *source++ << (8 + shift);
                    control += *source++ << shift;
                }
            }
            abort = make_decode_table(20, 6, huffman20_len, huffman20_table);

            if (abort) break;

            do {
                if ((symbol = huffman20_table[control & 63]) >= 20) {
                    do {
                        symbol = huffman20_table[((control >> 6) & 1) + (symbol << 1)];
                        if (!shift--) {
                            shift += 16;
                            control += *source++ << 24;
                            control += *source++ << 16;
                        }
                        control >>= 1;
                    } while (symbol >= 20);
                    temp = 6;
                } else {
                    temp = huffman20_len[symbol];
                }
                control >>= temp;
                if ((shift -= temp) < 0) {
                    shift += 16;
                    control += *source++ << (8 + shift);
                    control += *source++ << shift;
                }
                switch (symbol) {
                    case 17:
                    case 18: {
                        if (symbol == 17) {
                            temp = 4;
                            count = 3;
                        } else {
                            temp = 6 - fix;
                            count = 19;
                        }
                        count += (control & table_three[temp]) + fix;
                        control >>= temp;
                        if ((shift -= temp) < 0) {
                            shift += 16;
                            control += *source++ << (8 + shift);
                            control += *source++ << shift;
                        }
                        while ((pos < max_symbol) && (count--))
                            literal_len[pos++] = 0;
                        break;
                    }
                    case 19: {
                        count = (control & 1) + 3 + fix;
                        if (!shift--) {
                            shift += 16;
                            control += *source++ << 24;
                            control += *source++ << 16;
                        }
                        control >>= 1;
                        if ((symbol = huffman20_table[control & 63]) >= 20) {
                            do {
                                symbol = huffman20_table[((control >> 6) & 1) + (symbol << 1)];
                                if (!shift--) {
                                    shift += 16;
                                    control += *source++ << 24;
                                    control += *source++ << 16;
                                }
                                control >>= 1;
                            } while (symbol >= 20);
                            temp = 6;
                        } else {
                            temp = huffman20_len[symbol];
                        }
                        control >>= temp;
                        if ((shift -= temp) < 0) {
                            shift += 16;
                            control += *source++ << (8 + shift);
                            control += *source++ << shift;
                        }
                        symbol = table_four[literal_len[pos] + 17 - symbol];
                        while ((pos < max_symbol) && (count--))
                            literal_len[pos++] = symbol;
                        break;
                    }
                    default: {
                        symbol = table_four[literal_len[pos] + 17 - symbol];
                        literal_len[pos++] = symbol;
                        break;
                    }
                }
            } while (pos < max_symbol);
            fix--;
            max_symbol += 512;
        } while (max_symbol == 768);

        if (!abort)
            abort = make_decode_table(768, 12, literal_len, literal_table);
    }

    global_control = control;
    global_shift = shift;

    return (abort);
}

/* ---------------------------------------------------------------------- */
/* Decrunch function (unchanged core logic) */

static void decrunch() {
    register unsigned int control;
    register int          shift;
    unsigned int          temp;
    unsigned int          symbol, count;
    unsigned char        *string;

    control = global_control;
    shift = global_shift;

    do {
        if ((symbol = literal_table[control & 4095]) >= 768) {
            control >>= 12;
            if ((shift -= 12) < 0) {
                shift += 16;
                control += *source++ << (8 + shift);
                control += *source++ << shift;
            }
            do {
                symbol = literal_table[(control & 1) + (symbol << 1)];
                if (!shift--) {
                    shift += 16;
                    control += *source++ << 24;
                    control += *source++ << 16;
                }
                control >>= 1;
            } while (symbol >= 768);
        } else {
            temp = literal_len[symbol];
            control >>= temp;
            if ((shift -= temp) < 0) {
                shift += 16;
                control += *source++ << (8 + shift);
                control += *source++ << shift;
            }
        }
        if (symbol < 256) {
            *destination++ = symbol;
        } else {
            symbol -= 256;
            count = table_two[temp = symbol & 31];
            temp = table_one[temp];
            if ((temp >= 3) && (decrunch_method == 3)) {
                temp -= 3;
                count += ((control & table_three[temp]) << 3);
                control >>= temp;
                if ((shift -= temp) < 0) {
                    shift += 16;
                    control += *source++ << (8 + shift);
                    control += *source++ << shift;
                }
                count += (temp = offset_table[control & 127]);
                temp = offset_len[temp];
            } else {
                count += control & table_three[temp];
                if (!count) count = last_offset;
            }
            control >>= temp;
            if ((shift -= temp) < 0) {
                shift += 16;
                control += *source++ << (8 + shift);
                control += *source++ << shift;
            }
            last_offset = count;

            count = table_two[temp = (symbol >> 5) & 15] + 3;
            temp = table_one[temp];
            count += (control & table_three[temp]);
            control >>= temp;
            if ((shift -= temp) < 0) {
                shift += 16;
                control += *source++ << (8 + shift);
                control += *source++ << shift;
            }
            string = (decrunch_buffer + last_offset < destination) ? destination - last_offset : destination + 65536 - last_offset;
            do {
                *destination++ = *string++;
            } while (--count);
        }
    } while ((destination < destination_end) && (source < source_end));

    global_control = control;
    global_shift = shift;
}

/* ---------------------------------------------------------------------- */
/* Extract normal files (adapted for memory I/O) */

static int extract_normal_mem(struct filename_node *filename_list) {
    struct filename_node *node;
    unsigned char        *pos;
    unsigned char        *temp;
    unsigned int          count;
    int                   abort = 0;

    global_control = 0;
    global_shift = -16;
    last_offset = 1;
    unpack_size = 0;
    decrunch_length = 0;

    for (count = 0; count < 8; count++)
        offset_len[count] = 0;
    for (count = 0; count < 768; count++)
        literal_len[count] = 0;

    source_end = (source = read_buffer + 16384) - 1024;
    pos = destination_end = destination = decrunch_buffer + 258 + 65536;

    for (node = filename_list; (!abort) && node; node = node->next) {
        sum = 0;
        unpack_size = node->length;

        while (unpack_size > 0) {
            if (pos == destination) {
                if (source >= source_end) {
                    temp = read_buffer;
                    if ((count = temp - source + 16384)) {
                        do {
                            *temp++ = *source++;
                        } while (--count);
                    }
                    source = read_buffer;
                    count = source - temp + 16384;

                    if (pack_size < count) count = pack_size;

                    if (mem_read(temp, 1, count) != count) {
                        abort = 1;
                        break;
                    }
                    pack_size -= count;

                    temp += count;
                    if (source >= temp) break;
                }

                if (decrunch_length <= 0) {
                    if (read_literal_table()) break;
                }

                if (destination >= decrunch_buffer + 258 + 65536) {
                    if ((count = destination - decrunch_buffer - 65536)) {
                        temp = (destination = decrunch_buffer) + 65536;
                        do {
                            *destination++ = *temp++;
                        } while (--count);
                    }
                    pos = destination;
                }
                destination_end = destination + decrunch_length;
                if (destination_end > decrunch_buffer + 258 + 65536)
                    destination_end = decrunch_buffer + 258 + 65536;
                temp = destination;

                decrunch();

                decrunch_length -= (destination - temp);
            }

            count = destination - pos;
            if (count > unpack_size) count = unpack_size;

            crc_calc(pos, count);

            if (mem_write(pos, 1, count) != count) {
                abort = 1;
                break;
            }

            unpack_size -= count;
            pos += count;
        }

        if (!lax_mode && (unpack_size || sum != node->crc)) abort = 1;
        if (abort) break;
    }

    return (abort);
}

/* ---------------------------------------------------------------------- */
/* Extract stored files (adapted for memory I/O) */

static int extract_store_mem(struct filename_node *filename_list) {
    struct filename_node *node;
    unsigned int          count;
    int                   abort = 0;

    for (node = filename_list; (!abort) && node; node = node->next) {
        sum = 0;
        unpack_size = node->length;
        if (unpack_size > pack_size) unpack_size = pack_size;

        while (unpack_size > 0) {
            count = (unpack_size > 16384) ? 16384 : unpack_size;

            if (mem_read(read_buffer, 1, count) != count) {
                abort = 1;
                break;
            }
            pack_size -= count;

            crc_calc(read_buffer, count);

            if (mem_write(read_buffer, 1, count) != count) {
                abort = 1;
                break;
            }
            unpack_size -= count;
        }

        if (!lax_mode && sum != node->crc) abort = 1;
        if (abort) break;
    }

    return (abort);
}

/* ---------------------------------------------------------------------- */
/* Read archive header and build filename list */

static struct filename_node *read_archive_headers() {
    unsigned int           temp;
    struct filename_node  *filename_list = NULL;
    struct filename_node **filename_next = &filename_list;
    struct filename_node  *node;
    int                    actual;
    int                    abort;

    do {
        abort = 1;
        actual = mem_read(archive_header, 1, 31);
        if (actual == 31) {
            sum = 0;
            crc = (archive_header[29] << 24) + (archive_header[28] << 16) +
                  (archive_header[27] << 8) + archive_header[26];
            archive_header[29] = 0;
            archive_header[28] = 0;
            archive_header[27] = 0;
            archive_header[26] = 0;
            crc_calc(archive_header, 31);

            temp = archive_header[30];
            actual = mem_read(header_filename, 1, temp);
            if (actual == temp) {
                header_filename[temp] = 0;
                crc_calc(header_filename, temp);

                temp = archive_header[14];
                actual = mem_read(header_comment, 1, temp);
                if (actual == temp) {
                    header_comment[temp] = 0;
                    crc_calc(header_comment, temp);

                    if (lax_mode || sum == crc) {
                        unpack_size = (archive_header[5] << 24) + (archive_header[4] << 16) +
                                      (archive_header[3] << 8) + archive_header[2];
                        pack_size = (archive_header[9] << 24) + (archive_header[8] << 16) +
                                    (archive_header[7] << 8) + archive_header[6];
                        pack_mode = archive_header[11];
                        crc = (archive_header[25] << 24) + (archive_header[24] << 16) +
                              (archive_header[23] << 8) + archive_header[22];

                        if ((node = (struct filename_node *)malloc(sizeof(struct filename_node)))) {
                            *filename_next = node;
                            filename_next = &(node->next);
                            node->next = 0;
                            node->length = unpack_size;
                            node->crc = crc;
                            for (temp = 0; (node->filename[temp] = header_filename[temp]); temp++)
                                ;

                            abort = 0;
                            if (pack_size) return filename_list;
                        }
                    }
                }
            }
        } else if (actual == 0) {
            abort = 0;  // EOF reached normally
            break;
        }
    } while (!abort);

    return filename_list;
}

/* ---------------------------------------------------------------------- */
/* Free filename list */

static void free_filename_list(struct filename_node *list) {
    struct filename_node *temp_node;
    struct filename_node *node = list;

    while (node) {
        temp_node = node->next;
        free(node);
        node = temp_node;
    }
}

static struct filename_node *lzx_make_block_filename_list(const LzxParsedArchive *archive,
                                                          const LzxParsedBlock   *block) {
    struct filename_node  *list = NULL;
    struct filename_node **next = &list;

    for (size_t index = 0; index < block->entry_count; index++) {
        const LzxParsedEntry *entry = &archive->entries[block->first_entry + index];
        struct filename_node *node = malloc(sizeof(*node));
        if (!node) {
            free_filename_list(list);
            return NULL;
        }

        node->next = NULL;
        node->length = entry->info.unpacked_size;
        node->crc = entry->info.data_crc;
        memcpy(node->filename, entry->info.filename, sizeof(node->filename));
        *next = node;
        next = &node->next;
    }

    return list;
}

static uint16_t lzx_decode_block(const LzxParsedArchive *archive, size_t block_index,
                                 uint8_t **out, size_t *out_size) {
    const LzxParsedBlock *block;
    struct filename_node *filename_list;
    int                   result;

    *out = NULL;
    *out_size = 0;
    if (block_index >= archive->block_count) return 1;
    block = &archive->blocks[block_index];

#ifdef __linux__
    /* Even a single selected file requires decoding its whole merged block. */
    if (block->unpacked_size > 128u * 1024u * 1024u) return 1;
#endif
    if (block->packed_size == 0) return block->unpacked_size == 0 ? 0 : 1;
    filename_list = lzx_make_block_filename_list(archive, block);
    if (!filename_list) return 1;

    inbuf = archive->data;
    insize = archive->size;
    inpos = block->data_offset;
    outbuf = NULL;
    outpos = 0;
    pack_size = block->packed_size;

    switch (block->pack_mode) {
        case 0:
            result = extract_store_mem(filename_list);
            break;
        case 2:
            result = extract_normal_mem(filename_list);
            break;
        default:
            result = 1;
            break;
    }
    free_filename_list(filename_list);

    if (result != 0 || (size_t)pack_size > insize - inpos || outpos != block->unpacked_size) {
        free(outbuf);
        outbuf = NULL;
        outpos = 0;
        return 1;
    }

    *out = outbuf;
    *out_size = outpos;
    outbuf = NULL;
    outpos = 0;
    return 0;
}

static uint16_t lzx_extract_all(const uint8_t *in, size_t in_size,
                                uint8_t **out, size_t *out_size) {
    LzxParsedArchive archive;
    size_t           total_size = 0;
    size_t           output_offset = 0;
    uint8_t         *output = NULL;

    if (!out || !out_size) return 1;
    *out = NULL;
    *out_size = 0;
    if (lzx_parse_archive(in, in_size, &archive) != 0) return 1;

    for (size_t index = 0; index < archive.entry_count; index++) {
        uint32_t entry_size = archive.entries[index].info.unpacked_size;
        if (total_size > (size_t)-1 - entry_size) {
            lzx_parsed_archive_free(&archive);
            return 1;
        }
        total_size += entry_size;
    }

    if (total_size > 0) {
        output = malloc(total_size);
        if (!output) {
            lzx_parsed_archive_free(&archive);
            return 1;
        }
    }

    for (size_t index = 0; index < archive.block_count; index++) {
        uint8_t *block_output = NULL;
        size_t   block_size = 0;
        if (lzx_decode_block(&archive, index, &block_output, &block_size) != 0) {
            free(output);
            lzx_parsed_archive_free(&archive);
            return 1;
        }
        if (block_size > total_size - output_offset) {
            free(block_output);
            free(output);
            lzx_parsed_archive_free(&archive);
            return 1;
        }
        if (block_size > 0) memcpy(output + output_offset, block_output, block_size);
        output_offset += block_size;
        free(block_output);
    }

    lzx_parsed_archive_free(&archive);
    if (output_offset != total_size) {
        free(output);
        return 1;
    }
    *out = output;
    *out_size = total_size;
    return 0;
}

uint16_t lzx_list_entries(const mem_buffer_t *input,
                          LzxEntryInfo **entries, size_t *entry_count) {
    LzxParsedArchive archive;
    LzxEntryInfo    *result;

    if (!input || !input->data || input->size == 0 || !entries || !entry_count) return 1;
    *entries = NULL;
    *entry_count = 0;
    if (lzx_parse_archive(input->data, input->size, &archive) != 0) return 1;
    if (archive.entry_count == 0) {
        lzx_parsed_archive_free(&archive);
        return 0;
    }

    result = malloc(archive.entry_count * sizeof(*result));
    if (!result) {
        lzx_parsed_archive_free(&archive);
        return 1;
    }
    for (size_t index = 0; index < archive.entry_count; index++) {
        result[index] = archive.entries[index].info;
    }
    *entries = result;
    *entry_count = archive.entry_count;
    lzx_parsed_archive_free(&archive);
    return 0;
}

void lzx_free_entries(LzxEntryInfo *entries) {
    free(entries);
}

uint16_t lzx_extract_entry(const mem_buffer_t *input, size_t entry_index,
                           mem_buffer_t *output) {
    LzxParsedArchive      archive;
    const LzxParsedEntry *entry;
    uint8_t              *block_output = NULL;
    size_t                block_size = 0;
    mem_buffer_t          result = mem_buffer_init();

    if (!output) return 1;
    *output = result;
    if (!input || !input->data || input->size == 0 ||
        lzx_parse_archive(input->data, input->size, &archive) != 0 || entry_index >= archive.entry_count) {
        lzx_parsed_archive_free(&archive);
        return 1;
    }
    entry = &archive.entries[entry_index];

    if (lzx_decode_block(&archive, entry->block_index, &block_output, &block_size) != 0 ||
        (size_t)entry->block_offset > block_size ||
        entry->info.unpacked_size > block_size - entry->block_offset) {
        free(block_output);
        lzx_parsed_archive_free(&archive);
        return 1;
    }

    if (entry->info.unpacked_size > 0) {
        result = mem_buffer_alloc(entry->info.unpacked_size);
        if (!result.data) {
            free(block_output);
            lzx_parsed_archive_free(&archive);
            return 1;
        }
        memcpy(result.data, block_output + entry->block_offset, entry->info.unpacked_size);
        result.size = entry->info.unpacked_size;
    }
    *output = result;
    free(block_output);
    lzx_parsed_archive_free(&archive);
    return 0;
}

static const char *lzx_machine_type_name(uint8_t machine_type) {
    switch (machine_type) {
        case 0:
            return "MS-DOS";
        case 1:
            return "Windows";
        case 2:
            return "OS/2";
        case 10:
            return "Amiga";
        case 20:
            return "Unix";
        default:
            return "Unknown";
    }
}

static const char *lzx_pack_mode_name(uint8_t pack_mode) {
    switch (pack_mode) {
        case 0:
            return "Store";
        case 2:
            return "Normal";
        case 32:
            return "End of file";
        default:
            return "Unknown";
    }
}

uint16_t lzx_decode_year(uint32_t packed_date) {
    uint16_t year = (uint16_t)((packed_date >> 17) & 63);

    /* UnLZX 2.2, unlzx.cpp: default Y2K correction for the unpatched LZX packer.
     * Source: https://www.totalcmd.net/plugring/UnLZX.html
     * https://wincmd.ru/files/9924321/mirror/wcx_UnLZX_2.2_src.zip
     * Titov/Calusinski patches use different encodings; no auto-detection here.
     * Keep 1978/1979 intact: callers decide how to clamp dates for their own limits.
     */
    if (year < 8) return year + 2006;
    if (year < 58) return year + 1970;
    return year + 1942;
}

static void lzx_format_date(uint32_t packed_date, char *output) {
    DateTime date = {
      (int)((packed_date >> 27) & 31),
      (int)(((packed_date >> 23) & 15) + 1),
      (int)lzx_decode_year(packed_date),
      (int)((packed_date >> 12) & 31),
      (int)((packed_date >> 6) & 63),
      (int)(packed_date & 63),
      0,
    };
    datetime_struct_to_string(&date, output);
}

static void lzx_print_info(const LzxParsedArchive *archive) {
    char date[DATE_LENGTH];
    char header[64];
    char value[64];

    print_field_label("Info header");
    print_field_string("LZX", FIELD_LEN, C_DEF, SD_NL);
    print_field_label("Info flags");
    printf("%02X\n", archive->data[3]);
    print_field_label("Archive headers");
    print_field_number((uint32_t)archive->entry_count, FIELD_LEN, C_DEF, SD_NL);

    for (size_t index = 0; index < archive->entry_count; index++) {
        const LzxEntryInfo *entry = &archive->entries[index].info;
        lzx_format_date(entry->date, date);

        snprintf(header, sizeof(header), "Archive_Header %zu", index + 1);
        print_header(header, C_SUBHEADER, NULL, HDR_STYLE_SINGLE);
        print_field_label("Filename");
        print_field_string(entry->filename, FIELD_LEN, C_DEF, SD_NL);
        print_field_label("Unpacked size");
        print_field_number(entry->unpacked_size, FIELD_LEN, C_DEF, SD_NL);
        print_field_label("Packed size");
        if (entry->flags & 1)
            print_field_string("n/a (merged)", FIELD_LEN, C_DEF, SD_NL);
        else
            print_field_number(entry->packed_size, FIELD_LEN, C_DEF, SD_NL);
        print_field_label("Date");
        print_field_string(date, FIELD_LEN, C_DEF, SD_NL);
        print_field_label("Attributes");
        snprintf(value, sizeof(value), "0x%02X", entry->attributes);
        print_field_string(value, FIELD_LEN, C_DEF, SD_NL);
        print_field_label("Platform");
        snprintf(value, sizeof(value), "%s (%u)",
                 lzx_machine_type_name(entry->machine_type), entry->machine_type);
        print_field_string(value, FIELD_LEN, C_DEF, SD_NL);
        print_field_label("Pack mode");
        snprintf(value, sizeof(value), "%s (%u)",
                 lzx_pack_mode_name(entry->pack_mode), entry->pack_mode);
        print_field_string(value, FIELD_LEN, C_DEF, SD_NL);
        print_field_label("Flags");
        snprintf(value, sizeof(value), "0x%02X%s", entry->flags,
                 (entry->flags & 1) ? " (merged)" : "");
        print_field_string(value, FIELD_LEN, C_DEF, SD_NL);
        print_field_label("Extractor version");
        print_field_number(entry->extract_version, FIELD_LEN, C_DEF, SD_NL);
        print_field_label("Comment length");
        print_field_number(entry->comment_length, FIELD_LEN, C_DEF, SD_NL);
        print_field_label("Data CRC");
        printf("%08X\n", entry->data_crc);
        print_field_label("Header CRC");
        printf("%08X\n", entry->header_crc);
        if (entry->comment[0]) {
            print_field_label("Comment");
            print_field_string(entry->comment, FIELD_LEN, C_DEF, SD_NL);
        }
    }
}

/* ---------------------------------------------------------------------- */
/* Main extraction function - matching user's API */

uint16_t extract_lzx(const mem_buffer_t *input, mem_buffer_t *output) {
    uint8_t *data = NULL;
    size_t   size = 0;
    uint16_t result;

    if (!output) return 1;
    *output = mem_buffer_init();
    if (!input || !input->data || input->size == 0) return 1;

    result = lzx_extract_all(input->data, input->size, &data, &size);
    if (result != 0) {
        free(data);
        return result;
    }

    *output = mem_buffer_own(data, size);
    return 0;
}

/* ---------------------------------------------------------------------- */
/* Info function - matching user's API */

static uint16_t info_lzx_legacy(const uint8_t *in, size_t in_size) {
    unsigned int temp;
    int          actual;
    int          abort;
    uint16_t     result = 1;  // assume error
    unsigned int total_pack = 0;
    unsigned int total_unpack = 0;
    unsigned int total_files = 0;
    unsigned int merge_size = 0;

    // Initialize global I/O state
    inbuf = in;
    insize = in_size;
    inpos = 0;
    outbuf = NULL;
    outpos = 0;

    // Validate parameters
    if (!in || in_size == 0) {
        return 1;
    }

    // Read LZX header
    actual = mem_read(info_header, 1, 10);
    if (actual != 10) {
        return 1;
    }

    // Check LZX signature
    if ((info_header[0] != 76) || (info_header[1] != 90) || (info_header[2] != 88)) {
        return 1;
    }

    printf("Unpacked   Packed Time     Date        Attrib   Name\n");
    printf("-------- -------- -------- ----------- -------- ----\n");

    do {
        abort = 1;
        actual = mem_read(archive_header, 1, 31);
        if (actual == 31) {
            sum = 0;
            crc = (archive_header[29] << 24) + (archive_header[28] << 16) +
                  (archive_header[27] << 8) + archive_header[26];
            archive_header[29] = 0;
            archive_header[28] = 0;
            archive_header[27] = 0;
            archive_header[26] = 0;
            crc_calc(archive_header, 31);

            temp = archive_header[30];  // filename length
            actual = mem_read(header_filename, 1, temp);
            if (actual == temp) {
                header_filename[temp] = 0;
                crc_calc(header_filename, temp);

                temp = archive_header[14];  // comment length
                actual = mem_read(header_comment, 1, temp);
                if (actual == temp) {
                    header_comment[temp] = 0;
                    crc_calc(header_comment, temp);

                    if (sum == crc) {
                        unsigned char attributes = archive_header[0];
                        unpack_size = (archive_header[5] << 24) + (archive_header[4] << 16) +
                                      (archive_header[3] << 8) + archive_header[2];
                        pack_size = (archive_header[9] << 24) + (archive_header[8] << 16) +
                                    (archive_header[7] << 8) + archive_header[6];

                        // Extract date/time
                        temp = (archive_header[18] << 24) + (archive_header[19] << 16) +
                               (archive_header[20] << 8) + archive_header[21];
                        unsigned int year = lzx_decode_year(temp);
                        unsigned int month = (temp >> 23) & 15;
                        unsigned int day = (temp >> 27) & 31;
                        unsigned int hour = (temp >> 12) & 31;
                        unsigned int minute = (temp >> 6) & 63;
                        unsigned int second = temp & 63;

                        total_pack += pack_size;
                        total_unpack += unpack_size;
                        total_files++;
                        merge_size += unpack_size;

                        printf("%8u ", unpack_size);
                        if (archive_header[12] & 1)
                            printf("     n/a ");
                        else
                            printf("%8u ", pack_size);
                        printf("%02u:%02u:%02u ", hour, minute, second);
                        printf("%2u-%s-%4u ", day,
                               (month < 12) ? (const char *[]){"jan", "feb", "mar", "apr", "may", "jun",
                                                               "jul", "aug", "sep", "oct", "nov", "dec"}[month]
                                            : "???",
                               year);
                        printf("%c%c%c%c%c%c%c%c ",
                               (attributes & 32) ? 'h' : '-',
                               (attributes & 64) ? 's' : '-',
                               (attributes & 128) ? 'p' : '-',
                               (attributes & 16) ? 'a' : '-',
                               (attributes & 1) ? 'r' : '-',
                               (attributes & 2) ? 'w' : '-',
                               (attributes & 8) ? 'e' : '-',
                               (attributes & 4) ? 'd' : '-');
                        printf("\"%s\"\n", header_filename);
                        if (header_comment[0])
                            printf(": \"%s\"\n", header_comment);
                        if ((archive_header[12] & 1) && pack_size) {
                            printf("%8u %8u Merged\n", merge_size, pack_size);
                        }

                        abort = 0;
                        if (pack_size > 0) {
                            merge_size = 0;
                            unsigned char skip_buffer[1024];
                            unsigned int  remaining = pack_size;
                            while (remaining > 0) {
                                unsigned int to_skip = (remaining > 1024) ? 1024 : remaining;
                                if (mem_read(skip_buffer, 1, to_skip) != to_skip) {
                                    abort = 1;
                                    break;
                                }
                                remaining -= to_skip;
                            }
                        }
                    }
                }
            }
        } else if (actual == 0) {
            printf("-------- -------- -------- ----------- -------- ----\n");
            printf("%8u %8u ", total_unpack, total_pack);
            printf("%u file%s\n", total_files, ((total_files == 1) ? "" : "s"));
            result = 0;  // Normal EOF
            break;
        }
    } while (!abort);

    return result;
}

uint16_t info_lzx(const mem_buffer_t *input) {
    LzxParsedArchive archive;

    if (!input || !input->data || input->size == 0 ||
        lzx_parse_archive(input->data, input->size, &archive) != 0) return 1;
    lzx_print_info(&archive);
    lzx_parsed_archive_free(&archive);
    return 0;
}