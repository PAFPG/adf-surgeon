#ifndef COLOR_H
#define COLOR_H

#include <stdbool.h>

// Externally accessible color variables
extern const char* C_DEF;
extern const char* C_LBL;
extern const char* C_LBL_C;
extern const char* C_SEC;
extern const char* C_FIL;
extern const char* C_FOUND_FILE;
extern const char* C_DIR;
extern const char* C_DIFF;
extern const char* C_UN;
extern const char* C_BLK;
extern const char* C_RST;
extern const char* C_GOOD;
extern const char* C_BAD;
extern const char* C_TBL_HDR;
extern const char* C_DEL;
extern const char* C_LINK;
extern const char* C_ENTRY1;
extern const char* C_ENTRY2;
extern const char* C_ADF;
extern const char* C_HEADER;
extern const char* C_SUBHEADER;
extern const char* C_BAM_R;
extern const char* C_BAM_B;
extern const char* C_BAM_b;
extern const char* C_BAM_G;
extern const char* C_BAM_d;
extern const char* C_BAM_F;
extern const char* C_BAM_E;
extern const char* C_BAM_D;
extern const char* C_BAM_C;
extern const char* C_BAM_H;
extern const char* C_BAM_h;
extern const char* C_BAM_S;
extern const char* C_INFO;
extern const char* C_WARNING;
extern const char* C_ERROR;

// Function to set the color output based on the flag
void set_color_output(bool enable_color);

#endif  // COLOR_H