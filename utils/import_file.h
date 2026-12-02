#ifndef IMPORT_FILE_H
#define IMPORT_FILE_H

#include <stdint.h>
#include <stdio.h>

#include "adf_operations.h"

FILE* open_import_file(const char* path, const ADF_File* adf, LocalFileMetadata* metadata);
#ifdef __linux__
int import_directory_fd(ADF_File* adf, int directory_fd, const char* amiga_directory, uint32_t parent,
                        size_t* directories, size_t* files);
#endif

int import_stream_to_adf(ADF_File* adf, FILE* file, const char* amiga_file_path, const LocalFileMetadata* metadata, uint32_t parent);
int import_file_to_adf(ADF_File* adf, const char* source_file, const char* amiga_file_path, uint32_t parent);

#endif  // IMPORT_FILE_H
