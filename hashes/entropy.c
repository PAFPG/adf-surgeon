#include "../utils/common.h"
#include "entropy.h"
#include <stdlib.h>
#include <math.h>
#include <stdint.h>

#define BYTE_RANGE 256

// Define a function to calculate log base 2
double log2(double x) {
    return log(x) / log(2);
}

double calculate_entropy(mem_buffer_t buffer) {
    unsigned long long byte_count[BYTE_RANGE] = {0};
    unsigned long long total_bytes = buffer.size;

    // Count the occurrences of each byte in the buffer
    for (size_t i = 0; i < buffer.size; i++) {
        byte_count[buffer.data[i]]++;
    }

    if (total_bytes == 0) {
        return 0.0;  // Empty buffer
    }

    // Calculate the entropy
    double entropy = 0.0;
    for (int i = 0; i < BYTE_RANGE; i++) {
        if (byte_count[i] > 0) {
            double probability = (double)byte_count[i] / total_bytes;
            entropy -= probability * log2(probability);
        }
    }

    return entropy;
}