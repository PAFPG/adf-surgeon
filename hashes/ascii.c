#include "../utils/common.h"
#include "ascii.h"
#include <ctype.h>  // For isprint function

// Returns a value between 0 (completely binary) and 1 (completely printable ASCII).
double calculate_ascii(mem_buffer_t buffer) {
    if (buffer.data == NULL || buffer.size == 0) {
        return 0.0;  // Handle empty buffer or null pointer
    }

    size_t printable_count = 0;

    for (size_t i = 0; i < buffer.size; ++i) {
        if (isprint(buffer.data[i]) || buffer.data[i] == '\n' || buffer.data[i] == '\r' || buffer.data[i] == '\t') {
            printable_count++;
        }
    }

    // Returns a value between 0 (completely binary) and 1 (completely printable ASCII).
    return (double)printable_count / buffer.size;
}
