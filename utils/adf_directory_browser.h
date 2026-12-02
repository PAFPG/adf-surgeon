#ifndef ADF_DIRECTORY_BROWSER_H
#define ADF_DIRECTORY_BROWSER_H

#include <stddef.h>
#include <stdint.h>

#include "constants.h"

struct ADF_File;

typedef struct
{
    char     name[31];
    char     date[DATE_LENGTH + 1];
    char     protection[PROTECTION_FLAGS_STRING_LENGTH + 1];
    uint32_t size;
    int      is_directory;
} AdfDirectoryBrowserItem;

typedef struct
{
    AdfDirectoryBrowserItem* items;
    size_t                   count;
} AdfDirectoryBrowserListing;

/*
 * Lists only direct children of internal_path. The filesystem walk itself is
 * delegated to adf_get_dir_light(), shared with the CLI `dir --from-rootblock`
 * implementation.
 */
int  adf_directory_browser_list(const struct ADF_File* adf, const char* internal_path,
                                AdfDirectoryBrowserListing* listing);
void adf_directory_browser_listing_free(AdfDirectoryBrowserListing* listing);

#endif
