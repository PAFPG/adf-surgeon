#include "mem_buffer.h"

#include <stdlib.h>
#include <string.h>

// Pull in the memwatch malloc/free macros (via common.h) so allocations here
// use the SAME allocator as the rest of the codebase. Without this, a buffer
// allocated with mwCalloc/mwMalloc in a common.h-including unit (e.g.
// adf_operations.c) and freed here with the raw CRT free() corrupts the heap in
// MEMWATCH builds. Must come after <stdlib.h> so the macros win.
#include "../utils/common.h"

mem_buffer_t mem_buffer_init(void) {
    mem_buffer_t buf = {NULL, 0, 0, true};
    return buf;
}

mem_buffer_t mem_buffer_alloc(size_t capacity) {
    mem_buffer_t buf = {NULL, 0, 0, true};
    if (capacity == 0) return buf;
    buf.data = (uint8_t*)malloc(capacity);
    if (buf.data) {
        buf.capacity = capacity;
    }
    return buf;
}

mem_buffer_t mem_buffer_own(uint8_t* data, size_t size) {
    mem_buffer_t buf = {data, size, size, true};
    return buf;
}

mem_buffer_t mem_buffer_borrow(uint8_t* data, size_t size) {
    mem_buffer_t buf = {data, size, size, false};
    return buf;
}

int mem_buffer_reserve(mem_buffer_t* buf, size_t min_capacity) {
    if (!buf || !buf->owns_data) return -1;
    if (min_capacity <= buf->capacity) return 0;

    size_t new_cap = buf->capacity ? buf->capacity : 1;
    while (new_cap < min_capacity) {
        new_cap *= 2;
    }
    uint8_t* new_data = (uint8_t*)realloc(buf->data, new_cap);
    if (!new_data) return -1;
    buf->data = new_data;
    buf->capacity = new_cap;
    return 0;
}

int mem_buffer_append(mem_buffer_t* buf, const void* src, size_t len) {
    if (!buf || !buf->owns_data) return -1;
    if (len == 0) return 0;
    if (!src) return -1;
    if (mem_buffer_reserve(buf, buf->size + len) != 0) return -1;
    memcpy(buf->data + buf->size, src, len);
    buf->size += len;
    return 0;
}

void mem_buffer_free(mem_buffer_t* buf) {
    if (!buf) return;
    if (buf->owns_data && buf->data) {
        free(buf->data);
    }
    buf->data = NULL;
    buf->size = 0;
    buf->capacity = 0;
    buf->owns_data = true;
}