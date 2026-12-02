#include <stdint.h>

extern uint32_t       mask_bits[], bitbuf;
extern uint8_t       *indata, bitcount;
extern const uint8_t *dms_input_end;
extern int            dms_bit_error;

#define GETBITS(n) ((uint16_t)(bitbuf >> (bitcount - (n))))
#define DROPBITS(n) dms_drop_bits(n)

void dms_drop_bits(uint16_t count);

void initbitbuf(uint8_t *);