#ifndef CRC32_H
#define CRC32_H

#include <stdint.h>
#include "../entities/mem_buffer.h"

uint32_t calculate_crc32(mem_buffer_t buffer);
uint32_t calculate_crc32_with_mask(const uint8_t* buf, size_t len, const char* mask_hex);

#endif