#ifndef ADF_EXTRACT_H
#define ADF_EXTRACT_H

#include "adf_operations.h"

/* Enumerate the live hash tree parent-first. Reject ambiguous names, links,
 * cycles and inconsistent parentage rather than constructing host aliases. */
int adf_extract_entries(const ADF_File* adf, DirectoryEntries* entries);

/* Read a complete file, or follow its OFS next-data chain. An explicit first
 * sector permits recovery without a file header. Caller owns the result. */
int adf_read_extract_data(const ADF_File* adf, int header, bool use_seq, int first_data,
                          mem_buffer_t* output, size_t* block_count);

#endif
