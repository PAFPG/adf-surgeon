#ifndef SALVAGE_H
#define SALVAGE_H

#include "adf_operations.h"

typedef struct {
    const char* path;
#ifdef __linux__
    int fd;
#endif
} RecoveryOutput;

int  recovery_open_output(RecoveryOutput* output, const char* path);
void recovery_close_output(RecoveryOutput* output);
int  recovery_save_orphan(const RecoveryOutput* output, const ADF_File* adf, const FileOrphan* orphan,
                          uint8_t* buffer, char filename[MAX_PATH_LENGTH], char saved_path[MAX_PATH_LENGTH]);
int  adf_salvage(const ADF_File* adf, char* output_dir);

#endif  // SALVAGE_H
