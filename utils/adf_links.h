#ifndef ADF_LINKS_H
#define ADF_LINKS_H

#include <stddef.h>
#include <stdint.h>

#include "../entities/directory_entry.h"

typedef struct ADF_File ADF_File;

int      adf_entry_is_link(const DirectoryEntry* entry);
uint32_t adf_entry_target_sector(const DirectoryEntry* entry);
int      adf_get_link_alias_path(const ADF_File* adf, uint32_t sector, char* path);
int      adf_resolve_link_target(const ADF_File* adf, uint32_t sector, uint32_t* target_sector);
int      adf_populate_link_entry(const ADF_File* adf, uint32_t sector, int collect_data, DirectoryEntry* entry);

#endif