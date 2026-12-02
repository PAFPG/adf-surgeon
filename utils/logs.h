#ifndef LOGS_H
#define LOGS_H

#include <stdio.h>
#include <stdarg.h>
#include <stdbool.h>
#include <time.h>

typedef enum
{
    LOG_INFO,
    LOG_WARNING,
    LOG_ERROR,
    LOG_DEBUG
} LogLevel;

void set_logging_mode(bool save_log_to_file);
void log_message(LogLevel level, const char *fmt, ...);
void close_logging(void);

#endif  // LOGS_H