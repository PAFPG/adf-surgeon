#ifndef PLENC_H
#define PLENC_H

#include "entities/mem_buffer.h"

void        initialize_lookup(const char *from_enc);
void        translate_buffer_to_pl(mem_buffer_t *buffer);
const char *get_pl_string(const char *input);

#endif
