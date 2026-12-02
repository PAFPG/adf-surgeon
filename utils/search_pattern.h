#ifndef SEARCH_PATTERN_H
#define SEARCH_PATTERN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "entities/mem_buffer.h"
#include "../third_party/tiny-regex-c/re.h"

#define SEARCH_PATTERN_REGEX_STORAGE_SIZE 4096u

typedef struct
{
    const char*   pattern;
    bool          is_regex;
    bool          case_sensitive;
    re_t          regex;
    unsigned char regex_storage[SEARCH_PATTERN_REGEX_STORAGE_SIZE];
} SearchPattern;

bool search_pattern_init(SearchPattern* matcher,
                         const char*    pattern,
                         bool           is_regex,
                         bool           case_sensitive);
bool search_pattern_matches(const SearchPattern* matcher, const char* value);
bool search_pattern_matches_buffer(const SearchPattern* matcher,
                                   const mem_buffer_t*  buffer);
bool search_pattern_matches_buffer_at(const SearchPattern* matcher,
                                      const mem_buffer_t*  buffer,
                                      size_t               offset);

#endif  // SEARCH_PATTERN_H