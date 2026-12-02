#ifndef ADF_ROOT_DATES_H
#define ADF_ROOT_DATES_H

#include "adf_operations.h"

/* Advance root dates to the entry date, preserving later root dates. */
int adf_update_rootblock_dates(ADF_File* adf, uint32_t entry_sector);

#endif
