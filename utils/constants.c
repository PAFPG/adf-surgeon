#include "constants.h"

// 0x00..0x00
uint8_t sector_zeroes[SECTOR_SIZE] = {0};

// (W)XCOPY
uint8_t sector_xcopy[8] = {
  0x28, 0x57, 0x29, 0x58, 0x43, 0x4F, 0x50, 0x59};

// DO..DO..DO..
uint8_t sector_formatted_dos[2] = {
  0x44, 0x4F};

// Do..Do..Do..
uint8_t sector_formatted_dos2[2] = {
  0x44, 0x6F};
