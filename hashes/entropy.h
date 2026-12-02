#ifndef ENTROPY_H
#define ENTROPY_H

#include <stdint.h>
#include "../entities/mem_buffer.h"

double calculate_entropy(mem_buffer_t buffer);

#endif  // ENTROPY_H