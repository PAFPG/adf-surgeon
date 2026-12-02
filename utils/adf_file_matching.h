#ifndef ADF_FILE_MATCHING_H
#define ADF_FILE_MATCHING_H

#include <stddef.h>

#include "adf_operations.h"

typedef int (*adf_matching_file_callback_t)(const ADF_File*       adf,
                                            const DirectoryEntry* entry,
                                            const mem_buffer_t*   data,
                                            size_t                match_index,
                                            size_t                match_count,
                                            void*                 context);

typedef int (*adf_matching_entry_callback_t)(const ADF_File*       adf,
                                             const DirectoryEntry* entry,
                                             size_t                match_index,
                                             size_t                match_count,
                                             void*                 context);

/* Expand one AmigaDOS path pattern inside an already opened image and provide
 * each matching regular file or directory entry to the callback. */
int adf_for_each_matching_entry(const ADF_File* adf, const char* path_pattern,
                                const DirFlags*               dir_flags,
                                adf_matching_entry_callback_t callback, void* context,
                                size_t* matched_entries);

/* Expand one AmigaDOS path pattern inside an already opened image and provide
 * each regular file as a temporary, callback-owned read-only buffer. */
int adf_for_each_matching_file(const ADF_File* adf, const char* path_pattern,
                               adf_matching_file_callback_t callback, void* context,
                               size_t* matched_files);

#endif
