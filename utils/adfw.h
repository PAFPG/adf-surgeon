#ifndef ADFW_H
#define ADFW_H
#include "adf_operations.h"
#include "globals.h"

/* False if the input or database is unavailable; a completed lookup may find no match. */
extern bool   identify_adf_in_adfw(ADF_File* adf, int should_rename, int use_cache, int rebuild_cache);
extern size_t adfw_database_entry_count(void);
extern void   free_adfw_database(void);

#endif  // ADFW_H