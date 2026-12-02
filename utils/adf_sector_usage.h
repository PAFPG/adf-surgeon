#ifndef ADF_SECTOR_USAGE_H
#define ADF_SECTOR_USAGE_H

#include "../entities/directory_entry.h"
#include "../entities/vector.h"

typedef struct ADF_File ADF_File;

void adf_collect_active_blocks(const ADF_File* adf, const vector_t* active_headers, DirectoryEntries* entries);

#endif