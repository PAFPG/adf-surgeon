#ifndef ADF_FILE_RECOVERY_H
#define ADF_FILE_RECOVERY_H

#include "adf_operations.h"

typedef enum
{
    ADF_FILE_NOT_RECOVERABLE,
    ADF_FILE_RECOVERABLE,
    ADF_FILE_RECOVERY_UNCERTAIN
} ADFFileRecoveryStatus;

ADFFileRecoveryStatus adf_file_recovery_status(const ADF_File* adf, uint32_t sector);

#endif