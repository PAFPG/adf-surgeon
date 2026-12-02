#ifndef PP_H
#define PP_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#include "../../entities/mem_buffer.h"

/* Get decompressed size from PowerPacker file header.
   Returns 0 if not a valid PP file. */
uint32_t pp_depackedlen(const mem_buffer_t* packed);

/* Decompress a PP20 stream. Returns false for malformed or truncated input. */
bool pp_depack(const mem_buffer_t* packed, mem_buffer_t* output);

#endif
