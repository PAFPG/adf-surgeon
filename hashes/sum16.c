#include "../utils/common.h"
#include "sum16.h"
#include <stdint.h>

// SUM16 calculation
uint16_t calculate_sum16(mem_buffer_t buffer) {
    uint16_t sum = 0;
    for (size_t i = 0; i < buffer.size; i++) {
        sum += buffer.data[i];
    }
    return sum & 0xFFFF;  // Truncate to 16 bits
}