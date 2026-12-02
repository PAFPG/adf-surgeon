#ifndef LFN_H
#define LFN_H

#include <stddef.h>
#include <stdint.h>

typedef struct ADF_File ADF_File;

void   lfn_parse_nac(const char* nac, size_t nac_size, char* name, size_t name_size, char* comment, size_t comment_size);
size_t lfn_get_nac_comment_capacity(const char* nac, size_t nac_size);
int    lfn_set_nac_name(char* nac, size_t nac_size, const char* name);
int    lfn_set_nac_comment(char* nac, size_t nac_size, const char* comment);
int    lfn_read_entry_strings(const ADF_File* adf, uint32_t sector, int is_directory, char* name, size_t name_size, char* comment,
                              size_t comment_size);

#endif
