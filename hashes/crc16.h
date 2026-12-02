#ifndef CRC16_H
#define CRC16_H

#include <stdint.h>
#include "../entities/mem_buffer.h"

extern uint16_t calculate_crc16(mem_buffer_t buffer, int extra_checksum_finalization);

#endif