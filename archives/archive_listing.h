#ifndef ARCHIVE_LISTING_H
#define ARCHIVE_LISTING_H

#include "archive_adapter.h"

/* Print a VFS archive listing using the same name/size table layout as dir. */
void archive_print_entry_table(const VfsEntryList* entries);

#endif