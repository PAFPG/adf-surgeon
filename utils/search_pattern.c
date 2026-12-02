#include "search_pattern.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "utils.h"

static char* search_pattern_lowercase_copy(const char* value) {
    size_t length = strlen(value);
    char*  copy = (char*)malloc(length + 1);
    if (!copy) return NULL;

    for (size_t i = 0; i < length; i++) {
        copy[i] = (char)tolower((unsigned char)value[i]);
    }
    copy[length] = '\0';
    return copy;
}

static bool search_pattern_has_valid_syntax(const char* pattern) {
    bool in_class = false;
    int  group_depth = 0;
    bool has_atom = false;

    for (size_t i = 0; pattern[i] != '\0'; i++) {
        char character = pattern[i];

        if (character == '\\') {
            if (pattern[i + 1] == '\0') return false;
            i++;
            has_atom = true;
            continue;
        }
        if (in_class) {
            if (character == ']') in_class = false;
            continue;
        }
        if (character == '[') {
            if (pattern[i + 1] == ']' || pattern[i + 1] == '\0') return false;
            in_class = true;
            has_atom = true;
            continue;
        }
        if (character == ']') return false;
        if (character == '(') {
            group_depth++;
            has_atom = false;
            continue;
        }
        if (character == ')') {
            if (group_depth == 0 || !has_atom) return false;
            group_depth--;
            has_atom = true;
            continue;
        }
        if (character == '*' || character == '+' || character == '?') {
            if (!has_atom) return false;
            continue;
        }
        has_atom = true;
    }

    return !in_class && group_depth == 0;
}

bool search_pattern_init(SearchPattern* matcher,
                         const char*    pattern,
                         bool           is_regex,
                         bool           case_sensitive) {
    if (!matcher || !pattern || pattern[0] == '\0') return false;

    memset(matcher, 0, sizeof(*matcher));
    matcher->pattern = pattern;
    matcher->is_regex = is_regex;
    matcher->case_sensitive = case_sensitive;

    if (!is_regex) return true;
    if (!search_pattern_has_valid_syntax(pattern)) return false;

    char* compile_pattern = case_sensitive ? NULL : search_pattern_lowercase_copy(pattern);
    if (!case_sensitive && !compile_pattern) return false;
    const char* pattern_to_compile = compile_pattern ? compile_pattern : pattern;
    unsigned    storage_size = sizeof(matcher->regex_storage);
    matcher->regex = re_compile_to(pattern_to_compile, matcher->regex_storage, &storage_size);
    if (compile_pattern) free(compile_pattern);
    return matcher->regex != NULL;
}

bool search_pattern_matches(const SearchPattern* matcher, const char* value) {
    if (!matcher || !matcher->pattern || !value) return false;

    if (!matcher->is_regex) {
        return match_cs(value, matcher->pattern, matcher->case_sensitive);
    }

    char* match_value = matcher->case_sensitive ? NULL : search_pattern_lowercase_copy(value);
    if (!matcher->case_sensitive && !match_value) return false;
    const char* value_to_match = match_value ? match_value : value;
    int         match_length = 0;
    bool        matched = re_matchp(matcher->regex, value_to_match, &match_length) >= 0;
    if (match_value) free(match_value);
    return matched;
}

static bool search_pattern_matches_text_at(const SearchPattern* matcher,
                                           const char*          value) {
    if (!matcher || !matcher->pattern || !value) return false;
    if (!matcher->is_regex) return search_pattern_matches(matcher, value);

    int match_length = 0;
    return re_matchp(matcher->regex, value, &match_length) == 0;
}

static size_t search_pattern_max_buffer_segment(const uint8_t* value,
                                                size_t         value_length) {
    size_t max_segment_length = 0;
    size_t segment_start = 0;

    while (segment_start < value_length) {
        size_t segment_end = segment_start;
        while (segment_end < value_length && value[segment_end] != '\0') segment_end++;
        if (segment_end - segment_start > max_segment_length) {
            max_segment_length = segment_end - segment_start;
        }
        segment_start = segment_end < value_length ? segment_end + 1 : value_length;
    }
    return max_segment_length;
}

bool search_pattern_matches_buffer(const SearchPattern* matcher,
                                   const mem_buffer_t*  buffer) {
    const uint8_t* value = buffer ? buffer->data : NULL;
    size_t         value_length = buffer ? buffer->size : 0;

    if (!matcher || !matcher->pattern || !value || value_length == 0) return false;

    size_t max_segment_length = search_pattern_max_buffer_segment(value, value_length);
    if (max_segment_length == 0) return false;

    char* segment = (char*)malloc(max_segment_length + 1);
    if (!segment) return false;

    bool   matched = false;
    size_t segment_start = 0;
    while (segment_start < value_length) {
        size_t segment_end = segment_start;
        while (segment_end < value_length && value[segment_end] != '\0') segment_end++;
        size_t segment_length = segment_end - segment_start;

        if (segment_length > 0) {
            memcpy(segment, value + segment_start, segment_length);
            segment[segment_length] = '\0';
            if (search_pattern_matches(matcher, segment)) {
                matched = true;
                break;
            }
        }

        segment_start = segment_end < value_length ? segment_end + 1 : value_length;
    }

    free(segment);
    return matched;
}

bool search_pattern_matches_buffer_at(const SearchPattern* matcher,
                                      const mem_buffer_t*  buffer,
                                      size_t               offset) {
    const uint8_t* value = buffer ? buffer->data : NULL;
    size_t         value_length = buffer ? buffer->size : 0;

    if (!matcher || !matcher->pattern || !value || offset >= value_length || value[offset] == '\0') {
        return false;
    }

    size_t segment_end = offset;
    while (segment_end < value_length && value[segment_end] != '\0') segment_end++;
    size_t segment_length = segment_end - offset;
    char*  segment = (char*)malloc(segment_length + 1);
    if (!segment) return false;

    memcpy(segment, value + offset, segment_length);
    segment[segment_length] = '\0';
    bool matched = search_pattern_matches_text_at(matcher, segment);
    free(segment);
    return matched;
}