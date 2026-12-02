#ifndef IPF_H
#define IPF_H

#include "../entities/mem_buffer.h"

struct ADF_File;

struct ADF_File* ipf_read(const char* ipf_path);
struct ADF_File* ipf_read_with_progress(const char* ipf_path);
struct ADF_File* ipf_read_buffer(mem_buffer_t ipf_data, const char* display_name);
struct ADF_File* ipf_read_buffer_with_progress(mem_buffer_t ipf_data, const char* display_name);
int              ipf_show_info(const char* ipf_path);

#endif