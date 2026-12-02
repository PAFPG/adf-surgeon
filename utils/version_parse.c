#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "color.h"
#include "constants.h"
#include "version_parse.h"

#define TYPE_TEXT 1
#define TYPE_ROMTAG 2
#define TYPE_VER 3

#define PARSE_NO_MATCH 0
#define PARSE_MATCH 1
#define PARSE_IGNORED 2

typedef struct
{
    const char *name;
    uint16_t    name_len;

    const char *version;
    uint16_t    version_len;

    const char *date;
    uint16_t    date_len;

    const char *desc;
    uint16_t    desc_len;

    uint32_t offset;
    uint8_t  type;

} amiga_version_t;

static inline int is_digit(unsigned char c) {
    return c >= '0' && c <= '9';
}

static inline int is_alpha(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

static inline int is_space(unsigned char c) {
    return c == ' ' || c == '\t';
}

static inline int is_printable(unsigned char c) {
    return c >= 32 && c <= 126;
}

static inline unsigned char ascii_lower(unsigned char c) {
    if (c >= 'A' && c <= 'Z')
        return (unsigned char)(c + ('a' - 'A'));

    return c;
}

static int contains_case_insensitive(
    const uint8_t *text,
    uint16_t       text_len,
    const char    *needle) {
    size_t needle_len = strlen(needle);
    size_t i;
    size_t j;

    if (needle_len == 0 || needle_len > text_len)
        return 0;

    for (i = 0; i + needle_len <= text_len; ++i) {
        for (j = 0; j < needle_len; ++j) {
            if (ascii_lower(text[i + j]) !=
                ascii_lower((unsigned char)needle[j]))
                break;
        }

        if (j == needle_len)
            return 1;
    }

    return 0;
}

static int is_ignored_custom_name(
    const uint8_t *name,
    uint16_t       name_len) {
    return contains_case_insensitive(name, name_len, "requires version") ||
           contains_case_insensitive(name, name_len, "raw:") ||
           contains_case_insensitive(name, name_len, "con:") ||
           contains_case_insensitive(name, name_len, "program requires") ||
           contains_case_insensitive(name, name_len, "requires kickstart");
}

static int is_copyright_marker(
    const uint8_t *text,
    uint16_t       text_len) {
    return text_len == 1 &&
           (ascii_lower(text[0]) == 'c' || ascii_lower(text[0]) == 'r');
}

static inline int is_name_char(unsigned char c) {
    return is_alpha(c) || is_digit(c) || c == '.' || c == '_' || c == '-';
}

static int has_identifier_occurrence_elsewhere(
    const uint8_t *buf,
    size_t         len,
    const uint8_t *original_name,
    uint16_t       original_name_len,
    const uint8_t *name,
    uint16_t       name_len) {
    size_t original_start = (size_t)(original_name - buf);
    size_t original_end = original_start + original_name_len;
    size_t i;

    if (!name_len || name_len > len)
        return 0;

    for (i = 0; i + name_len <= len; ++i) {
        unsigned char before;
        unsigned char after;

        if (i >= original_start && i < original_end)
            continue;

        if (memcmp(buf + i, name, name_len) != 0)
            continue;

        before = i == 0 ? 0 : buf[i - 1];
        after = i + name_len == len ? 0 : buf[i + name_len];

        if ((i == 0 || !is_name_char(before) || after == '.') &&
            (i + name_len == len || !is_name_char(after) || after == '.'))
            return 1;
    }

    return 0;
}

static void trim_m68k_epilogue_prefix(
    const uint8_t  *buf,
    size_t          len,
    const uint8_t **name,
    uint16_t       *name_len) {
    const uint8_t *start = *name;
    uint16_t       prefix_len = 0;
    uint16_t       remaining;

    if (((size_t)(start - buf) & 1) != 0 || *name_len < 3)
        return;

    remaining = *name_len;

    while (remaining >= 2 &&
           start[prefix_len] == 0x4e &&
           start[prefix_len + 1] >= 0x58 &&
           start[prefix_len + 1] <= 0x5f) {
        prefix_len += 2;
        remaining -= 2;
    }

    if (remaining < 3 ||
        start[prefix_len] != 0x4e ||
        start[prefix_len + 1] != 0x75)
        return;

    prefix_len += 2;
    remaining -= 2;

    if (prefix_len == 2 &&
        !has_identifier_occurrence_elsewhere(
            buf,
            len,
            start,
            *name_len,
            start + prefix_len,
            remaining))
        return;

    *name = start + prefix_len;
    *name_len = remaining;
}

static bool has_amiga_executable_magic(const uint8_t *buffer, size_t size) {
    return (size >= 4 && buffer[0] == 0x00 && buffer[1] == 0x00 &&
            buffer[2] == 0x03 && buffer[3] == 0xf3) ||
           (size >= 2 && buffer[0] == 0x4a && buffer[1] == 0xfc);
}

static const uint8_t *
skip_spaces(const uint8_t *p, const uint8_t *end) {
    while (p < end && is_space(*p))
        ++p;

    return p;
}

static int looks_like_inline_date(
    const uint8_t *p,
    const uint8_t *end) {
    size_t n = (size_t)(end - p);

    if (n < 6)
        return 0;

    if (is_digit(p[0])) {
        if (n > 4 &&
            (p[1] == '.' ||
             p[1] == '/' ||
             p[1] == '-'))
            return 1;

        if (n > 8 &&
            is_digit(p[1]) &&
            p[2] == '-')
            return 1;
    }

    if (is_alpha(p[0]) &&
        is_alpha(p[1]) &&
        is_alpha(p[2])) {
        return 1;
    }

    return 0;
}

static const uint8_t *
parse_version(
    const uint8_t  *p,
    const uint8_t  *end,
    const uint8_t **start_out,
    uint16_t       *len_out) {
    const uint8_t *start;

    if (p < end &&
        (*p == 'V' || *p == 'v')) {
        ++p;
    }

    start = p;

    if (p >= end || !is_digit(*p))
        return NULL;

    while (p < end && is_digit(*p))
        ++p;

    if (p >= end || *p != '.')
        return NULL;

    ++p;

    if (p >= end || !is_digit(*p))
        return NULL;

    while (p < end && is_digit(*p))
        ++p;

    while (p < end &&
           *p == '.' &&
           (p + 1) < end &&
           is_digit(p[1])) {
        ++p;

        while (p < end && is_digit(*p))
            ++p;
    }

    *start_out = start;
    *len_out = (uint16_t)(p - start);

    return p;
}

static const uint8_t *
parse_paren_date(
    const uint8_t  *p,
    const uint8_t  *end,
    const uint8_t **date_start,
    uint16_t       *date_len) {
    const uint8_t *start;

    if (p >= end || *p != '(')
        return NULL;

    ++p;

    start = p;

    while (p < end) {
        if (*p == ')')
            break;

        if (*p == 0)
            return NULL;

        ++p;
    }

    if (p >= end)
        return NULL;

    *date_start = start;
    *date_len = (uint16_t)(p - start);

    return p + 1;
}

static int parse_candidate(
    const uint8_t   *buf,
    size_t           len,
    size_t           start_off,
    size_t          *end_off,
    amiga_version_t *out) {
    const uint8_t *p;
    const uint8_t *end;

    const uint8_t *name_start;
    const uint8_t *version_start;
    const uint8_t *date_start;

    uint16_t name_len;
    uint16_t version_len;
    uint16_t date_len;

    int type = TYPE_TEXT;

    p = buf + start_off;
    end = buf + len;

    if ((size_t)(end - p) >= 5 &&
        memcmp(p, "$VER:", 5) == 0) {
        type = TYPE_VER;
        p += 5;
    }

    p = skip_spaces(p, end);

    if (p >= end || !is_alpha(*p))
        return 0;

    name_start = p;

    while (p < end) {
        const uint8_t *tmp;
        const uint8_t *vs;
        uint16_t       vl;

        if (!is_printable(*p))
            break;

        if (is_space(*p)) {
            tmp = skip_spaces(p, end);

            if (tmp < end) {
                vs = NULL;

                if ((tmp[0] == 'V' ||
                     tmp[0] == 'v' ||
                     is_digit(tmp[0]))) {
                    if (parse_version(
                            tmp,
                            end,
                            &vs,
                            &vl)) {
                        name_len = (uint16_t)(p - name_start);
                        goto found_name;
                    }
                }
            }
        }

        ++p;
    }

    return 0;

found_name:

    if (!name_len)
        return 0;

    if (name_len > 48)
        return 0;

    if (type != TYPE_VER)
        trim_m68k_epilogue_prefix(buf, len, &name_start, &name_len);

    version_start = NULL;

    p = skip_spaces(p, end);

    p = parse_version(
        p,
        end,
        &version_start,
        &version_len);

    if (!p)
        return 0;

    p = skip_spaces(p, end);

    date_start = NULL;
    date_len = 0;

    if (p < end && *p == '(') {
        const uint8_t *np;
        const uint8_t *paren_start = p;

        np = parse_paren_date(
            p,
            end,
            &date_start,
            &date_len);

        if (np) {
            type = (type == TYPE_VER)
                       ? TYPE_VER
                       : TYPE_ROMTAG;

            if (is_copyright_marker(date_start, date_len)) {
                date_start = NULL;
                date_len = 0;
                p = paren_start;
            } else {
                p = np;
            }
        }
    } else if (looks_like_inline_date(p, end)) {
        const uint8_t *d = p;

        while (p < end &&
               is_printable(*p) &&
               *p != '\r' &&
               *p != '\n') {
            if (*p == ' ') {
                const uint8_t *t = skip_spaces(p, end);

                if ((end - t) > 4 &&
                    !looks_like_inline_date(t, end))
                    break;
            }

            ++p;
        }

        date_start = d;
        date_len = (uint16_t)(p - d);
    }

    p = skip_spaces(p, end);

    out->name = (const char *)name_start;
    out->name_len = name_len;

    out->version = (const char *)version_start;
    out->version_len = version_len;

    out->date = (const char *)date_start;
    out->date_len = date_len;

    out->desc = (const char *)p;
    out->desc_len = 0;

    while (p + out->desc_len < end) {
        unsigned char c =
            (unsigned char)p[out->desc_len];

        if (!is_printable(c))
            break;

        ++out->desc_len;
    }

    out->offset = (uint32_t)start_off;
    out->type = (uint8_t)type;
    *end_off = (size_t)(p - buf) + out->desc_len;

    if (type == TYPE_TEXT &&
        is_ignored_custom_name(name_start, name_len))
        return PARSE_IGNORED;

    return PARSE_MATCH;
}

static void print_field(
    const char *p,
    uint16_t    len) {
    if (!p || !len)
        return;

    fwrite(
        p,
        1,
        len,
        stdout);
}

static void dump_match(
    const amiga_version_t *v) {
    const char *label = "Custom";

    if (v->type == TYPE_VER) {
        label = "$VER";
    } else if (v->type == TYPE_ROMTAG) {
        label = "ROMTAG";
    }

    printf("%s%s:%s ", C_HEADER, label, C_RST);
    printf("%s", C_FIL);
    print_field(v->name, v->name_len);
    printf("%s", C_RST);

    if (v->version_len) {
        printf("%s%s%s%sversion%s ", C_UN, DIR_SEPARATOR, C_RST, C_LBL, C_RST);
        printf("%s", C_GOOD);
        print_field(v->version, v->version_len);
        printf("%s", C_RST);
    }

    if (v->date_len) {
        printf("%s%s%s%sdate%s ", C_UN, DIR_SEPARATOR, C_RST, C_LBL, C_RST);
        printf("%s", C_ENTRY1);
        print_field(v->date, v->date_len);
        printf("%s", C_RST);
    }

    if (v->desc_len) {
        printf("%s%s%s%sdescription:%s ", C_UN, DIR_SEPARATOR, C_RST, C_LBL, C_RST);
        printf("%s", C_DEF);
        print_field(v->desc, v->desc_len);
        printf("%s", C_RST);
    }

    printf("\n");
}

static void copy_field(char *destination, size_t destination_size, const char *source, uint16_t source_size) {
    size_t copied = source_size;

    if (copied >= destination_size) copied = destination_size - 1;
    memcpy(destination, source, copied);
    destination[copied] = '\0';
}

bool find_amiga_version(const mem_buffer_t *buffer, amiga_version_info_t *result) {
    const uint8_t  *buf = buffer ? buffer->data : NULL;
    size_t          size = buffer ? buffer->size : 0;
    amiga_version_t best_match;
    int             best_type = 0;

    if (!buf || !result || !has_amiga_executable_magic(buf, size)) return false;

    for (size_t i = 0; i < size; ++i) {
        amiga_version_t version;
        size_t          match_end;
        int             parse_result;

        if (!is_alpha(buf[i]) && buf[i] != '$') {
            continue;
        }

        parse_result = parse_candidate(buf, size, i, &match_end, &version);
        if (parse_result == PARSE_NO_MATCH) continue;
        if (parse_result == PARSE_IGNORED) {
            i = match_end - 1;
            continue;
        }
        if (version.type <= best_type) continue;

        best_match = version;
        best_type = version.type;
        if (best_type == TYPE_VER) break;
    }

    if (best_type == 0) return false;

    copy_field(result->name, sizeof(result->name), best_match.name, best_match.name_len);
    copy_field(result->version, sizeof(result->version), best_match.version, best_match.version_len);
    copy_field(result->date, sizeof(result->date), best_match.date, best_match.date_len);
    copy_field(result->description, sizeof(result->description), best_match.desc, best_match.desc_len);
    return true;
}

void scan_buffer(const mem_buffer_t *buffer) {
    const uint8_t *buf = buffer ? buffer->data : NULL;
    size_t         size = buffer ? buffer->size : 0;

    amiga_version_t v;

    if (!buf || size == 0)
        return;

    for (size_t i = 0; i < size; ++i) {
        unsigned char c = buf[i];
        size_t        match_end;
        int           parse_result;

        if (!is_alpha(c) &&
            c != '$')
            continue;

        parse_result = parse_candidate(
            buf,
            size,
            i,
            &match_end,
            &v);

        if (parse_result == PARSE_IGNORED) {
            i = match_end - 1;
        } else if (parse_result == PARSE_MATCH) {
            dump_match(&v);
            i = match_end - 1;
        }
    }
}
