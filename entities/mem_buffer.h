#ifndef MEM_BUFFER_H
#define MEM_BUFFER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * mem_buffer_t - a standardised owner/view for a raw byte buffer + its size.
 *
 * Replaces the ad-hoc `uint8_t* buffer, size_t size` parameter pairs scattered
 * across the code. Two usage modes:
 *
 *   - OWNING:   the buffer was allocated by us and mem_buffer_free() releases it.
 *               Create with mem_buffer_alloc()/mem_buffer_own(), grow with
 *               mem_buffer_append().
 *   - BORROWED: the buffer is owned by someone else (e.g. adf->data, a stack
 *               array, an mmap). Create with mem_buffer_borrow(); mem_buffer_free()
 *               is then a no-op on the data. Read-only helpers (hashing, search,
 *               hex-dump) accept a borrowed buffer without copying.
 *
 * `size`     = number of valid bytes.
 * `capacity` = allocated bytes (>= size for owning buffers; == size for borrows).
 * `owns_data`= whether mem_buffer_free() should free(data).
 */
typedef struct
{
    uint8_t* data;
    size_t   size;
    size_t   capacity;
    bool     owns_data;
} mem_buffer_t;

/* Empty, owning buffer (data == NULL). */
mem_buffer_t mem_buffer_init(void);

/* Owning buffer with `capacity` bytes allocated (size = 0). Returns a buffer with
 * data == NULL on allocation failure. */
mem_buffer_t mem_buffer_alloc(size_t capacity);

/* Take ownership of an already-allocated `data`/`size` block (capacity = size).
 * The block must have come from malloc/calloc/realloc. */
mem_buffer_t mem_buffer_own(uint8_t* data, size_t size);

/* Wrap an externally-owned `data`/`size` block as a read-only view. */
mem_buffer_t mem_buffer_borrow(uint8_t* data, size_t size);

/* Ensure capacity >= min_capacity (owning buffers only). Returns 0 on success. */
int mem_buffer_reserve(mem_buffer_t* buf, size_t min_capacity);

/* Append `len` bytes from `src` to an owning buffer, growing as needed.
 * Returns 0 on success, -1 on failure (or if the buffer is a borrow). */
int mem_buffer_append(mem_buffer_t* buf, const void* src, size_t len);

/* Free the data if owned, then reset the buffer to an empty state. Safe on
 * borrowed buffers (leaves the borrowed memory untouched). */
void mem_buffer_free(mem_buffer_t* buf);

#endif  // MEM_BUFFER_H