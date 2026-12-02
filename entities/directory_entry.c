#include "directory_entry.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../utils/common.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "vector.h"

// Function to initialize the DirectoryEntries array
void DirectoryEntries_init(DirectoryEntries* arr) {
    arr->array = NULL;
    vector_init(&arr->used_blocks);
    vector_init(&arr->data_blocks);
    arr->size = 0;
    arr->capacity = 0;
}

// Function to add an element to the DirectoryEntries array
void DirectoryEntries_add(DirectoryEntries* arr, DirectoryEntry* element) {
    if (arr->size == arr->capacity) {
        arr->capacity = arr->capacity == 0 ? 1 : arr->capacity * 2;
        arr->array = (DirectoryEntry*)realloc(arr->array, arr->capacity * sizeof(DirectoryEntry));
    }

    if (element->sector != element->header_key && debug) {
        log_message(LOG_WARNING, "Header key does not match self sector number !\n");
    }

    vector_push_distinct(&arr->used_blocks, element->header_key);
    if (element->link_type != DIRECTORY_ENTRY_LINK_NONE) {
        vector_push_distinct(&arr->used_blocks, element->link_target_sector);
    }

    // Add blocks from element.data_blocks and element.extension_blocks to arr->blocks
    for (size_t i = 0; i < element->data_blocks.size; ++i) {
        vector_push_distinct(&arr->used_blocks, element->data_blocks.data[i]);
    }
    for (size_t i = 0; i < element->extension_blocks.size; ++i) {
        vector_push_distinct(&arr->used_blocks, element->extension_blocks.data[i]);
    }

    // store max filename length
    // store max comment name

    arr->array[arr->size++] = *element;
}

DirectoryEntry* DirectoryEntries_find_by_path(DirectoryEntries* arr, char* path) {
    for (size_t i = 0; i < arr->size; ++i) {
        if (strcmpi(arr->array[i].path, path) == 0) {
            return &arr->array[i];
        }
    }
    return NULL;
}

DirectoryEntry* DirectoryEntries_find_by_sector(DirectoryEntries* arr, uint32_t sector) {
    for (size_t i = 0; i < arr->size; ++i) {
        if (
            arr->array[i].header_key == sector ||
            vector_find(&arr->array[i].extension_blocks, sector) != -1 ||
            vector_find(&arr->array[i].data_blocks, sector) != -1) {
            return &arr->array[i];
        }
    }
    return NULL;
}

// Function to find an element by hash in the DirectoryEntries array
// Returns 1 if found, otherwise 0
int DirectoryEntries_has_hash(DirectoryEntries* arr, uint32_t hash) {
    return vector_find(&arr->used_blocks, hash) != -1;
}

// Function to free the array memory
void DirectoryEntries_free(DirectoryEntries* arr) {
    for (size_t i = 0; i < arr->size; ++i) {
        vector_cleanup(&arr->array[i].data_blocks);
        vector_cleanup(&arr->array[i].extension_blocks);
    }
    if (arr->array) {
        free(arr->array);
    }
    vector_cleanup(&arr->used_blocks);  // Free the new blocks array
    vector_cleanup(&arr->data_blocks);
    arr->array = NULL;
    arr->size = 0;
    arr->capacity = 0;
}
