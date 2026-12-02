#ifndef VERSION_PARSE_H
#define VERSION_PARSE_H

#include <stddef.h>
#include <stdbool.h>

#include "../entities/mem_buffer.h"

#define AMIGA_VERSION_NAME_MAX 49
#define AMIGA_VERSION_VALUE_MAX 32
#define AMIGA_VERSION_DATE_MAX 64
#define AMIGA_VERSION_DESCRIPTION_MAX 128

typedef struct
{
    char name[AMIGA_VERSION_NAME_MAX];
    char version[AMIGA_VERSION_VALUE_MAX];
    char date[AMIGA_VERSION_DATE_MAX];
    char description[AMIGA_VERSION_DESCRIPTION_MAX];
} amiga_version_info_t;

void scan_buffer(const mem_buffer_t* buffer);
bool find_amiga_version(const mem_buffer_t* buffer, amiga_version_info_t* result);

#endif  // VERSION_PARSE_H