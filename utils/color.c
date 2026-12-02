#include "color.h"

#include <stdbool.h>

// Define color codes
/*
 * This is free and unencumbered software released into the public domain.
 *
 * For more information, please refer to <https://unlicense.org>
 */

// Regular text
#define BLK "\e[0;30m"
#define RED "\e[0;31m"
#define GRN "\e[0;32m"
#define YEL "\e[0;33m"
#define BLU "\e[0;34m"
#define MAG "\e[0;35m"
#define CYN "\e[0;36m"
#define WHT "\e[0;37m"

// Regular bold text
#define BBLK "\e[1;30m"
#define BRED "\e[1;31m"
#define BGRN "\e[1;32m"
#define BYEL "\e[1;33m"
#define BBLU "\e[1;34m"
#define BMAG "\e[1;35m"
#define BCYN "\e[1;36m"
#define BWHT "\e[1;37m"

// Regular underline text
#define UBLK "\e[4;30m"
#define URED "\e[4;31m"
#define UGRN "\e[4;32m"
#define UYEL "\e[4;33m"
#define UBLU "\e[4;34m"
#define UMAG "\e[4;35m"
#define UCYN "\e[4;36m"
#define UWHT "\e[4;37m"

// Regular background
#define BLKB "\e[40m"
#define REDB "\e[41m"
#define GRNB "\e[42m"
#define GRNB_BLK "\e[30;42m"
#define YELB "\e[43m"
#define BLUB "\e[44m"
#define MAGB "\e[45m"
#define CYNB "\e[46m"
#define WHTB "\e[47m"

// High intensty background
#define BLKHB "\e[0;100m"
#define REDHB "\e[0;101m"
#define GRNHB "\e[0;102m"
#define YELHB "\e[0;103m"
#define BLUHB "\e[0;104m"
#define MAGHB "\e[0;105m"
#define CYNHB "\e[0;106m"
#define WHTHB "\e[0;107m"

// High intensty text
#define HBLK "\e[0;90m"
#define HRED "\e[0;91m"
#define HGRN "\e[0;92m"
#define HYEL "\e[0;93m"
#define HBLU "\e[0;94m"
#define HMAG "\e[0;95m"
#define HCYN "\e[0;96m"
#define HWHT "\e[0;97m"

// Bold high intensity text
#define BHBLK "\e[1;90m"
#define BHRED "\e[1;91m"
#define BHGRN "\e[1;92m"
#define BHYEL "\e[1;93m"
#define BHBLU "\e[1;94m"
#define BHMAG "\e[1;95m"
#define BHCYN "\e[1;96m"
#define BHWHT "\e[1;97m"

#define CRED "\e[9;31m"

// Reset
#define CRESET "\e[0m"

// Define empty strings for no color
#define C_OFF ""

// Declare and define the global variables for color

const char* C_DEF = C_OFF;         // Default text (White)
const char* C_LBL = C_OFF;         // Labels (block fields) (Checksum)
const char* C_LBL_C = C_OFF;       // Labels (calculated values) (Checksum (calc))
const char* C_SEC = C_OFF;         // Sectors (880, 881, 1342)
const char* C_FIL = C_OFF;         // File names (test.adf)
const char* C_FOUND_FILE = C_OFF;  // Matched file names
const char* C_DIR = C_OFF;         // Directory names
const char* C_DIFF = C_OFF;        // Differences
const char* C_UN = C_OFF;          // Unimportant value (unchanged in diff)
const char* C_BLK = C_OFF;         // Block names (File Header Block, Rootblock, etc.)
const char* C_RST = C_OFF;         // Reset to default
const char* C_GOOD = C_OFF;        // Good/positive value/result
const char* C_BAD = C_OFF;         // Bad/negative value/result
const char* C_TBL_HDR = C_OFF;     // Table header
const char* C_DEL = C_OFF;         // Deleted
const char* C_LINK = C_OFF;        // Link names
const char* C_ENTRY1 = C_OFF;      // Entry 1
const char* C_ENTRY2 = C_OFF;      // Entry 2
const char* C_ADF = C_OFF;         // Processed ADF file (wildcard)
const char* C_HEADER = C_OFF;      // Header
const char* C_SUBHEADER = C_OFF;   // Subheader

// logs
const char* C_INFO = C_OFF;     // Info
const char* C_WARNING = C_OFF;  // Warning
const char* C_ERROR = C_OFF;    // Error

// BAM block types colors
const char* C_BAM_b = C_OFF;
const char* C_BAM_R = C_OFF;
const char* C_BAM_B = C_OFF;
const char* C_BAM_G = C_OFF;
const char* C_BAM_d = C_OFF;
const char* C_BAM_F = C_OFF;
const char* C_BAM_E = C_OFF;
const char* C_BAM_D = C_OFF;
const char* C_BAM_C = C_OFF;
const char* C_BAM_H = C_OFF;
const char* C_BAM_h = C_OFF;
const char* C_BAM_S = C_OFF;

void set_color_output(bool enable_color) {
    if (enable_color) {
        C_DEF = WHT;
        C_LBL = HBLK;
        C_LBL_C = HYEL;
        C_SEC = HMAG;
        C_FIL = HWHT;
        C_FOUND_FILE = HYEL;
        C_DIR = HWHT;
        C_DIFF = HRED;
        C_UN = HBLK;
        C_BLK = HBLU;
        C_RST = CRESET;
        C_GOOD = HGRN;
        C_BAD = HRED;
        C_TBL_HDR = UCYN;
        C_DEL = CRED;
        C_LINK = HYEL;
        C_ENTRY1 = HBLU;
        C_ENTRY2 = HYEL;
        C_ADF = GRNB_BLK;

        C_BAM_b = WHT;
        C_BAM_R = HWHT;
        C_BAM_B = HBLU;
        C_BAM_G = HBLU;
        C_BAM_d = GRN;
        C_BAM_F = HGRN;
        C_BAM_E = YEL;
        C_BAM_D = HCYN;
        C_BAM_C = HWHT;
        C_BAM_H = HYEL;
        C_BAM_h = HYEL;
        C_BAM_S = HYEL;

        C_HEADER = HYEL;
        C_SUBHEADER = YEL;

        C_INFO = BLU;
        C_WARNING = YEL;
        C_ERROR = RED;
    }
}
