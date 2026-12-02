#ifndef PLATFORM_COMPAT_H
#define PLATFORM_COMPAT_H

#include <string.h>

#if defined(_WIN32)
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#else
#include <strings.h>
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#ifdef __linux__
#include <limits.h>
#include <wchar.h>
#define _MAX_PATH PATH_MAX
#define _wcsicmp wcscasecmp
#define strcmpi strcasecmp
#define __min(a, b) ((a) < (b) ? (a) : (b))
#define __max(a, b) ((a) > (b) ? (a) : (b))
#endif
#endif

#endif  // PLATFORM_COMPAT_H