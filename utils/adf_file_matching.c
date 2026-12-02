#include "adf_file_matching.h"

#include "constants.h"

int adf_for_each_matching_entry(const ADF_File* adf, const char* path_pattern,
                                const DirFlags*               requested_flags,
                                adf_matching_entry_callback_t callback, void* context,
                                size_t* matched_entries) {
    DirectoryEntries entries;
    DirFlags         dir_flags = {0};
    int              result = FN_OK;

    if (matched_entries) *matched_entries = 0;
    if (!adf || !path_pattern || !callback) return FN_FAIL;
    if (requested_flags) dir_flags = *requested_flags;

    DirectoryEntries_init(&entries);
    adf_get_dir(adf, (char*)path_pattern, &entries, NULL, NULL, &dir_flags);
    if (matched_entries) *matched_entries = entries.size;

    for (size_t index = 0; index < entries.size; ++index) {
        result = callback(adf, &entries.array[index], index, entries.size, context);
        if (result != FN_OK) break;
    }

    DirectoryEntries_free(&entries);
    return result;
}

int adf_for_each_matching_file(const ADF_File* adf, const char* path_pattern,
                               adf_matching_file_callback_t callback, void* context,
                               size_t* matched_files) {
    DirectoryEntries entries;
    DirFlags         dir_flags = {0};
    size_t           match_count = 0;
    size_t           match_index = 0;
    int              result = FN_OK;

    if (matched_files) *matched_files = 0;
    if (!adf || !path_pattern || !callback) return FN_FAIL;

    DirectoryEntries_init(&entries);
    adf_get_dir(adf, (char*)path_pattern, &entries, NULL, NULL, &dir_flags);

    for (size_t index = 0; index < entries.size; ++index) {
        if (!entries.array[index].is_dir) ++match_count;
    }
    if (matched_files) *matched_files = match_count;

    for (size_t index = 0; index < entries.size; ++index) {
        DirectoryEntry* entry = &entries.array[index];
        mem_buffer_t    data = mem_buffer_init();

        if (entry->is_dir) continue;
        if (get_file_to_mem_buffer(adf, entry->path, &data) != FN_OK || !data.data) {
            mem_buffer_free(&data);
            result = FN_FAIL;
            ++match_index;
            continue;
        }

        {
            int callback_result = callback(adf, entry, &data, match_index, match_count, context);
            if (callback_result != FN_OK) {
                result = callback_result;
                mem_buffer_free(&data);
                ++match_index;
                break;
            }
        }
        mem_buffer_free(&data);
        ++match_index;
    }

    DirectoryEntries_free(&entries);
    return result;
}
