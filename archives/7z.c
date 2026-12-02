#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <wchar.h>
#include <initguid.h>
#include <propidl.h>
#include <objbase.h>
#ifdef __TINYC__
#include <winnls.h>
#endif
#include <fcntl.h>
#include <sys/stat.h>
#include <io.h>  // For _get_osfhandle and _fileno
#include "../utils/common.h"
#include "../utils/utils.h"
#include "../utils/utils-file.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/color.h"
#include "../utils/print.h"
#include "../commands/command.h"
#include "7z.h"

// Add callback function type for processing extracted files
// typedef void (*ExtractedFileCallback)(const char* file_path, const char* extracted_file_name, uint8_t* buffer, size_t size, int depth);
// typedef ArchiveFileExtractionMode (*ArchiveFileExtractionModeCallback)(char* filePath, char* fileName, size_t fileSize);

DEFINE_GUID(IID_IInArchive, 0x23170F69, 0x40C1, 0x278A, 0x00, 0x00, 0x00, 0x06, 0x00, 0x60, 0x00, 0x00);
DEFINE_GUID(IID_IArchiveExtractCallback, 0x23170F69, 0x40C1, 0x278A, 0x00, 0x00, 0x00, 0x20, 0x00, 0x60, 0x00, 0x00);
DEFINE_GUID(IID_ISequentialOutStream, 0x23170F69, 0x40C1, 0x278A, 0x00, 0x00, 0x00, 0x03, 0x00, 0x60, 0x00, 0x00);

// Forward declarations
static int process_large_archive_file(const char* archive_path, const char* archive_name, FILE* file, uint64_t file_size, ExtractedFileCallback ext_callback, void* callback_context, CommandStats* command_stats, ArchiveFileExtractionModeCallback archive_extraction_mode, int depth);

typedef struct IInStream               IInStream;
typedef struct IArchiveOpenCallback    IArchiveOpenCallback;
typedef struct ISequentialOutStream    ISequentialOutStream;
typedef struct IArchiveExtractCallback IArchiveExtractCallback;
typedef struct IInArchive              IInArchive;

// VTable definitions
typedef struct
{
    HRESULT(*QueryInterface)
    (void*, GUID*, void**);
    uint32_t (*AddRef)(void*);
    uint32_t (*Release)(void*);
    HRESULT(*Read)
    (void* self, uint8_t* data, uint32_t size, uint32_t* processedSize);
    HRESULT(*Seek)
    (void* self, int64_t offset, uint32_t seekOrigin, uint64_t* newPosition);
} IInStreamVTable;

typedef struct
{
    HRESULT(*QueryInterface)
    (void*, GUID*, void**);
    uint32_t (*AddRef)(void*);
    uint32_t (*Release)(void*);
    HRESULT(*SetTotal)
    (void* self, const uint64_t* files, const uint64_t* bytes);
    HRESULT(*SetCompleted)
    (void* self, const uint64_t* files, const uint64_t* bytes);
} IArchiveOpenCallbackVTable;

typedef struct
{
    HRESULT(*QueryInterface)
    (void*, GUID*, void**);
    uint32_t (*AddRef)(void*);
    uint32_t (*Release)(void*);
    HRESULT(*Write)
    (void* self, const uint8_t* data, uint32_t size, uint32_t* processedSize);
} ISequentialOutStreamVTable;

typedef struct
{
    HRESULT(*QueryInterface)
    (void*, GUID*, void**);
    uint32_t (*AddRef)(void*);
    uint32_t (*Release)(void*);
    HRESULT(*SetTotal)
    (void* self, uint64_t total);
    HRESULT(*SetCompleted)
    (void* self, const uint64_t* completeValue);
    HRESULT(*GetStream)
    (void* self, uint32_t index, ISequentialOutStream** outStream, uint32_t askExtractMode);
    HRESULT(*PrepareOperation)
    (void* self, uint32_t askExtractMode);
    HRESULT(*SetOperationResult)
    (void* self, uint32_t operationResult);
} IArchiveExtractCallbackVTable;

typedef struct
{
    HRESULT(*QueryInterface)
    (void*, GUID*, void**);
    uint32_t (*AddRef)(void*);
    uint32_t (*Release)(void*);
    HRESULT(*Open)
    (void* self, IInStream* stream, const uint64_t* maxCheckStartPosition, IArchiveOpenCallback* openArchiveCallback);
    HRESULT(*Close)
    (void* self);
    HRESULT(*GetNumberOfItems)
    (void* self, uint32_t* numItems);
    HRESULT(*GetProperty)
    (void* self, uint32_t index, PROPID propID, PROPVARIANT* value);
    HRESULT(*Extract)
    (void* self, const uint32_t* indices, uint32_t numItems, uint32_t testMode, IArchiveExtractCallback* extractCallback);
    HRESULT(*GetArchiveProperty)
    (void* self, PROPID propID, PROPVARIANT* value);
    HRESULT(*GetNumberOfProperties)
    (void* self, uint32_t* numProperties);
    HRESULT(*GetPropertyInfo)
    (void* self, uint32_t index, wchar_t** name, PROPID* propID, VARTYPE* varType);
    HRESULT(*GetNumberOfArchiveProperties)
    (void* self, uint32_t* numProperties);
    HRESULT(*GetArchivePropertyInfo)
    (void* self, uint32_t index, wchar_t** name, PROPID* propID, VARTYPE* varType);
} IInArchiveVTable;

// Structure definitions
struct IInStream
{
    IInStreamVTable* vtable;
    uint32_t         num_refs;
    union
    {
        struct
        {
            uint8_t* data;
            size_t   data_size;
        } memory;
        struct
        {
            FILE*    file;
            uint64_t file_size;
        } file;
    } source;
    size_t position;
    BOOL   is_file_stream;
};

struct IArchiveOpenCallback
{
    IArchiveOpenCallbackVTable* vtable;
    uint32_t                    num_refs;
};

// Structure for batch extraction
typedef struct
{
    uint8_t* buffer;
    size_t   size;
    size_t   capacity;
    size_t   current_pos;
} BatchFileBuffer;

// Batch stream for extracting multiple files at once
typedef struct
{
    ISequentialOutStreamVTable* vtable;
    uint32_t                    num_refs;
    BatchFileBuffer*            file_buffers;
    size_t                      num_files;
    uint32_t                    current_file_index;
} IBatchSequentialOutStream;

struct ISequentialOutStream
{
    ISequentialOutStreamVTable* vtable;
    uint32_t                    num_refs;
    uint8_t*                    buffer;
    size_t                      buffer_size;
    size_t                      buffer_capacity;
    size_t                      current_pos;
};

// Batch extract callback for handling multiple files at once
typedef struct
{
    IArchiveExtractCallbackVTable* vtable;
    uint32_t                       num_refs;
    IBatchSequentialOutStream*     batch_stream;
} IBatchArchiveExtractCallback;

struct IArchiveExtractCallback
{
    IArchiveExtractCallbackVTable* vtable;
    uint32_t                       num_refs;
    ISequentialOutStream*          out_stream;
};

struct IInArchive
{
    IInArchiveVTable* vtable;
};

typedef HRESULT(__cdecl* GetNumberOfFormatsCallback)(uint32_t*);
typedef HRESULT(__cdecl* GetHandlerProperty2Callback)(uint32_t, PROPID, PROPVARIANT*);
typedef HRESULT(__cdecl* CreateObjectCallback)(const GUID*, const GUID*, void**);

typedef struct
{
    HMODULE                     handle;
    GetNumberOfFormatsCallback  get_number_of_formats;
    GetHandlerProperty2Callback get_handler_property2;
    CreateObjectCallback        create_object;
    char                        filename[MAX_PATH];
} SevenZipPlugin;

typedef struct
{
    SevenZipPlugin* items;
    size_t          count;
    size_t          capacity;
} SevenZipPluginManager;

typedef struct
{
    GUID                 class_id;
    CreateObjectCallback create_object;
    char                 name[64];
    char                 extensions[128];
    char                 provider[MAX_PATH];
    BOOL                 is_plugin;
} SevenZipFormat;

// Global library handles, providers, and the dynamic format registry.
static HMODULE                     g_lib = NULL;
static GetNumberOfFormatsCallback  g_GetNumberOfFormats = NULL;
static GetHandlerProperty2Callback g_GetHandlerProperty2 = NULL;
static CreateObjectCallback        g_CreateObject = NULL;
static SevenZipPluginManager       g_plugin_manager = {0};
static SevenZipFormat*             g_formats = NULL;
static size_t                      g_format_count = 0;
static size_t                      g_format_capacity = 0;

// Property IDs
enum
{
    kpidNoProperty = 0,
    kpidPath = 3,
    kpidSize = 7,
    kpidCRC = 19,
    kpidSolid = 13
};

// Extract modes
#define NArchive_Extract_NAskMode_kExtract 0

// Operation results
#define NArchive_Extract_NOperationResult_kOK 0

// Helper functions
static BOOL initialize_library(void);
void        cleanup_library(void);
static BOOL is_archive_solid(IInArchive* archive);
static void cleanup_stream(IInStream* stream);

// IInStream implementations
static HRESULT WINAPI instream_query_interface(IInStream* self, GUID* iid, void** out_obj) {
    *out_obj = NULL;
    return E_NOINTERFACE;
}

static uint32_t WINAPI instream_add_ref(IInStream* self) {
    return ++self->num_refs;
}

static uint32_t WINAPI instream_release(IInStream* self) {
    uint32_t refs = --self->num_refs;
    if (refs == 0) {
        cleanup_stream(self);
    }
    return refs;
}

static HRESULT WINAPI instream_read(IInStream* self, uint8_t* data, uint32_t size, uint32_t* processedSize) {
    if (processedSize) *processedSize = 0;
    if (interrupt_requested()) return E_ABORT;

    if (self->is_file_stream) {
        if (!self->source.file.file) return E_FAIL;

        size_t read;
        if (self->source.file.file_size >= FILE_STREAMING_THRESHOLD_BYTES) {
            // For large files, use Windows API for better control
            HANDLE hFile = (HANDLE)_get_osfhandle(_fileno(self->source.file.file));
            DWORD  bytesRead = 0;
            if (!ReadFile(hFile, data, size, &bytesRead, NULL)) {
                return E_FAIL;
            }
            read = (size_t)bytesRead;
        } else {
            read = fread(data, 1, size, self->source.file.file);
        }

        self->position += read;
        if (processedSize) *processedSize = (uint32_t)read;
    } else {
        size_t available = self->source.memory.data_size - self->position;
        size_t to_read = (size < available) ? size : available;

        if (to_read > 0) {
            memcpy(data, self->source.memory.data + self->position, to_read);
            self->position += to_read;
        }
        if (processedSize) *processedSize = (uint32_t)to_read;
    }

    return S_OK;
}

static HRESULT WINAPI instream_seek(IInStream* self, int64_t offset, uint32_t seekOrigin, uint64_t* newPosition) {
    if (newPosition) *newPosition = 0;
    if (interrupt_requested()) return E_ABORT;

    if (self->is_file_stream) {
        int result = file_seek64(self->source.file.file, offset, seekOrigin);
        if (result == 0) {
            if (newPosition != NULL) {
                int64_t pos = file_tell64(self->source.file.file);
                if (pos >= 0) {
                    *newPosition = (uint64_t)pos;
                }
            }
            return S_OK;
        }
        return E_FAIL;
    } else {
        size_t new_pos = 0;

        switch (seekOrigin) {
            case SEEK_SET:
                new_pos = (size_t)offset;
                break;
            case SEEK_CUR:
                new_pos = self->position + (size_t)offset;
                break;
            case SEEK_END:
                new_pos = self->source.memory.data_size + (size_t)offset;
                break;
        }

        if (new_pos > self->source.memory.data_size) {
            new_pos = self->source.memory.data_size;
        }

        self->position = new_pos;
        if (newPosition) *newPosition = new_pos;
    }

    return S_OK;
}

// IArchiveOpenCallback implementation
static HRESULT WINAPI callback_query_interface(IArchiveOpenCallback* self, GUID* iid, void** out_obj) {
    *out_obj = NULL;
    return E_NOINTERFACE;
}

static uint32_t WINAPI callback_add_ref(IArchiveOpenCallback* self) {
    return ++self->num_refs;
}

static uint32_t WINAPI callback_release(IArchiveOpenCallback* self) {
    return --self->num_refs;
}

static HRESULT WINAPI callback_set_total(IArchiveOpenCallback* self, const uint64_t* files, const uint64_t* bytes) {
    return S_OK;
}

static HRESULT WINAPI callback_set_completed(IArchiveOpenCallback* self, const uint64_t* files, const uint64_t* bytes) {
    return S_OK;
}

// ISequentialOutStream implementation
static HRESULT WINAPI outstream_query_interface(ISequentialOutStream* self, GUID* iid, void** out_obj) {
    *out_obj = NULL;
    return E_NOINTERFACE;
}

static uint32_t WINAPI outstream_add_ref(ISequentialOutStream* self) {
    return ++self->num_refs;
}

static uint32_t WINAPI outstream_release(ISequentialOutStream* self) {
    return --self->num_refs;
}

static HRESULT WINAPI outstream_write(ISequentialOutStream* self, const uint8_t* data, uint32_t size, uint32_t* processedSize) {
    if (processedSize) *processedSize = 0;

    if (self->current_pos + size > self->buffer_capacity) {
        size_t required_capacity = self->current_pos + size;
        size_t new_capacity = self->buffer_capacity ? self->buffer_capacity : 1;
        while (new_capacity < required_capacity) {
            if (new_capacity > SIZE_MAX / 2) {
                new_capacity = required_capacity;
                break;
            }
            new_capacity *= 2;
        }
        uint8_t* buffer = realloc(self->buffer, new_capacity);
        if (!buffer) {
            return E_FAIL;
        }
        self->buffer = buffer;
        self->buffer_capacity = new_capacity;
    }

    memcpy(self->buffer + self->current_pos, data, size);
    self->current_pos += size;
    self->buffer_size = self->current_pos;

    if (processedSize) *processedSize = size;
    return S_OK;
}

// Batch sequential out stream implementation
static HRESULT WINAPI batch_outstream_query_interface(IBatchSequentialOutStream* self, GUID* iid, void** out_obj) {
    *out_obj = NULL;
    return E_NOINTERFACE;
}

static uint32_t WINAPI batch_outstream_add_ref(IBatchSequentialOutStream* self) {
    return ++self->num_refs;
}

static uint32_t WINAPI batch_outstream_release(IBatchSequentialOutStream* self) {
    return --self->num_refs;
}

static HRESULT WINAPI batch_outstream_write(IBatchSequentialOutStream* self, const uint8_t* data, uint32_t size, uint32_t* processedSize) {
    if (processedSize) *processedSize = 0;

    if (self->current_file_index >= self->num_files) {
        return E_FAIL;
    }

    BatchFileBuffer* current = &self->file_buffers[self->current_file_index];

    // Check if we have enough space
    if (current->current_pos + size > current->capacity) {
        if (search_debug) {
            printf("Buffer overflow in batch extraction: trying to write %u bytes, available %zu\n",
                   size, current->capacity - current->current_pos);
        }
        return E_FAIL;
    }

    // Copy data to the current file's buffer
    memcpy(current->buffer + current->current_pos, data, size);
    current->current_pos += size;
    current->size = current->current_pos;

    if (processedSize) *processedSize = size;

    return S_OK;
}

// IArchiveExtractCallback implementation
static HRESULT WINAPI extract_query_interface(IArchiveExtractCallback* self, GUID* iid, void** out_obj) {
    if (IsEqualGUID(iid, &IID_ISequentialOutStream)) {
        *out_obj = self->out_stream;
        self->out_stream->vtable->AddRef(self->out_stream);
        return S_OK;
    }
    *out_obj = NULL;
    return E_NOINTERFACE;
}

static uint32_t WINAPI extract_add_ref(IArchiveExtractCallback* self) {
    return ++self->num_refs;
}

static uint32_t WINAPI extract_release(IArchiveExtractCallback* self) {
    return --self->num_refs;
}

static HRESULT WINAPI extract_set_total(IArchiveExtractCallback* self, uint64_t total) {
    return S_OK;
}

static HRESULT WINAPI extract_set_completed(IArchiveExtractCallback* self, const uint64_t* completeValue) {
    return S_OK;
}

static HRESULT WINAPI extract_get_stream(IArchiveExtractCallback* self, uint32_t index, ISequentialOutStream** outStream, uint32_t askExtractMode) {
    if (askExtractMode == NArchive_Extract_NAskMode_kExtract) {
        *outStream = self->out_stream;
        self->out_stream->vtable->AddRef(self->out_stream);
        return S_OK;
    }
    *outStream = NULL;
    return S_OK;
}

static HRESULT WINAPI extract_prepare_operation(IArchiveExtractCallback* self, uint32_t askExtractMode) {
    // Reset output stream for next file
    self->out_stream->current_pos = 0;
    self->out_stream->buffer_size = 0;
    return S_OK;
}

static HRESULT WINAPI extract_set_operation_result(IArchiveExtractCallback* self, uint32_t operationResult) {
    return S_OK;
}

// Batch archive extract callback implementation
static HRESULT WINAPI batch_extract_query_interface(IBatchArchiveExtractCallback* self, GUID* iid, void** out_obj) {
    if (IsEqualGUID(iid, &IID_ISequentialOutStream)) {
        *out_obj = self->batch_stream;
        self->batch_stream->vtable->AddRef(self->batch_stream);
        return S_OK;
    }
    *out_obj = NULL;
    return E_NOINTERFACE;
}

static uint32_t WINAPI batch_extract_add_ref(IBatchArchiveExtractCallback* self) {
    return ++self->num_refs;
}

static uint32_t WINAPI batch_extract_release(IBatchArchiveExtractCallback* self) {
    return --self->num_refs;
}

static HRESULT WINAPI batch_extract_set_total(IBatchArchiveExtractCallback* self, uint64_t total) {
    return S_OK;
}

static HRESULT WINAPI batch_extract_set_completed(IBatchArchiveExtractCallback* self, const uint64_t* completeValue) {
    return S_OK;
}

static HRESULT WINAPI batch_extract_get_stream(IBatchArchiveExtractCallback* self, uint32_t index, ISequentialOutStream** outStream, uint32_t askExtractMode) {
    if (askExtractMode == NArchive_Extract_NAskMode_kExtract) {
        self->batch_stream->current_file_index = index;
        *outStream = (ISequentialOutStream*)self->batch_stream;
        self->batch_stream->vtable->AddRef(self->batch_stream);
        return S_OK;
    }
    *outStream = NULL;
    return S_OK;
}

static HRESULT WINAPI batch_extract_prepare_operation(IBatchArchiveExtractCallback* self, uint32_t askExtractMode) {
    BatchFileBuffer* current = &self->batch_stream->file_buffers[self->batch_stream->current_file_index];
    current->current_pos = 0;
    current->size = 0;
    return S_OK;
}

static HRESULT WINAPI batch_extract_set_operation_result(IBatchArchiveExtractCallback* self, uint32_t operationResult) {
    return S_OK;
}

// Helper function implementations
static BOOL archive_debug_enabled(void) {
    return archive_debug;
}

static BOOL archive_verbose_debug_enabled(void) {
    return archive_debug && show_verbose_messages;
}

static BOOL copy_wide_to_text(char* destination, size_t capacity, const wchar_t* source) {
    if (!destination || capacity == 0 || !source) return FALSE;
    return WideCharToMultiByte(CP_ACP, 0, source, -1, destination, (int)capacity, NULL, NULL) > 0;
}

static BOOL prop_variant_to_size(const PROPVARIANT* variant, size_t* value) {
    uint64_t raw_value;

    if (!variant || !value) return FALSE;
    if (variant->vt == VT_UI8) {
        raw_value = variant->uhVal.QuadPart;
    } else if (variant->vt == VT_UI4) {
        raw_value = variant->ulVal;
    } else {
        return FALSE;
    }
    if ((uint64_t)(size_t)raw_value != raw_value) return FALSE;
    *value = (size_t)raw_value;
    return TRUE;
}

static BOOL get_plugin_directory(char* directory, size_t capacity) {
    char executable_directory[MAX_PATH];

    if (!directory || capacity == 0) return FALSE;
    if (!get_module_directory(executable_directory, sizeof(executable_directory))) return FALSE;
    return snprintf(directory, capacity, "%s\\external_dlls\\7z_plugins", executable_directory) >= 0 &&
           strlen(directory) < capacity;
}

static void unload_plugins(void) {
    for (size_t i = 0; i < g_plugin_manager.count; i++) {
        if (g_plugin_manager.items[i].handle) {
            FreeLibrary(g_plugin_manager.items[i].handle);
        }
    }
    if (g_plugin_manager.items) free(g_plugin_manager.items);
    g_plugin_manager.items = NULL;
    g_plugin_manager.count = 0;
    g_plugin_manager.capacity = 0;
}

static BOOL add_plugin(SevenZipPluginManager* manager, const SevenZipPlugin* plugin) {
    if (manager->count == manager->capacity) {
        size_t          new_capacity = manager->capacity ? manager->capacity * 2 : 8;
        SevenZipPlugin* grown = realloc(manager->items, new_capacity * sizeof(SevenZipPlugin));
        if (!grown) return FALSE;
        manager->items = grown;
        manager->capacity = new_capacity;
    }
    manager->items[manager->count++] = *plugin;
    return TRUE;
}

static void load_plugins(void) {
    WIN32_FIND_DATAA find_data;
    HANDLE           find_handle;
    char             plugin_directory[MAX_PATH];
    char             search_path[MAX_PATH];
    char             full_path[MAX_PATH];

    if (archive_plugins_disabled) {
        if (archive_verbose_debug_enabled()) puts("7-Zip external plugins disabled");
        return;
    }

    if (!get_plugin_directory(plugin_directory, sizeof(plugin_directory))) {
        if (archive_verbose_debug_enabled()) puts("Could not determine 7-Zip plugin directory");
        return;
    }

    if (snprintf(search_path, sizeof(search_path), "%s\\*.dll", plugin_directory) < 0 ||
        strlen(search_path) >= sizeof(search_path)) {
        if (archive_verbose_debug_enabled()) puts("7-Zip plugin directory path is too long");
        return;
    }

    if (archive_verbose_debug_enabled()) {
        printf("Searching for 7-Zip plugins in %s\n", plugin_directory);
    }

    find_handle = FindFirstFileA(search_path, &find_data);
    if (find_handle == INVALID_HANDLE_VALUE) {
        if (archive_verbose_debug_enabled()) {
            printf("No 7-Zip plugins found in %s\n", plugin_directory);
        }
        return;
    }

    do {
        SevenZipPlugin plugin = {0};
        if (find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;

        if (snprintf(full_path, sizeof(full_path), "%s\\%s", plugin_directory,
                     find_data.cFileName) < 0 ||
            strlen(full_path) >= sizeof(full_path)) {
            if (archive_verbose_debug_enabled()) {
                printf("Skipping plugin with too-long path: %s\n", find_data.cFileName);
            }
            continue;
        }

        if (archive_verbose_debug_enabled()) printf("Loading 7-Zip plugin: %s\n", full_path);

        plugin.handle = LoadLibraryA(full_path);
        if (!plugin.handle) {
            if (archive_verbose_debug_enabled()) printf("  LoadLibrary failed: %lu\n", GetLastError());
            continue;
        }

        plugin.get_number_of_formats = (GetNumberOfFormatsCallback)GetProcAddress(plugin.handle, "GetNumberOfFormats");
        plugin.get_handler_property2 = (GetHandlerProperty2Callback)GetProcAddress(plugin.handle, "GetHandlerProperty2");
        plugin.create_object = (CreateObjectCallback)GetProcAddress(plugin.handle, "CreateObject");

        if (!plugin.get_number_of_formats || !plugin.get_handler_property2 || !plugin.create_object) {
            if (archive_verbose_debug_enabled()) puts("  Missing required 7-Zip format exports");
            FreeLibrary(plugin.handle);
            continue;
        }

        uint32_t format_count = 0;
        if (plugin.get_number_of_formats(&format_count) != S_OK || format_count == 0) {
            if (archive_verbose_debug_enabled()) puts("  Plugin reports no archive formats");
            FreeLibrary(plugin.handle);
            continue;
        }

        strncpy(plugin.filename, find_data.cFileName, sizeof(plugin.filename) - 1);
        if (!add_plugin(&g_plugin_manager, &plugin)) {
            if (archive_verbose_debug_enabled()) puts("  Could not register plugin");
            FreeLibrary(plugin.handle);
            continue;
        }

        if (archive_verbose_debug_enabled()) {
            printf("  Loaded (%u format(s))\n", format_count);
        }
    } while (FindNextFileA(find_handle, &find_data));

    FindClose(find_handle);
    if (archive_verbose_debug_enabled()) {
        printf("Loaded %zu external 7-Zip plugin(s)\n", g_plugin_manager.count);
    }
}

static void clear_format_registry(void) {
    if (g_formats) free(g_formats);
    g_formats = NULL;
    g_format_count = 0;
    g_format_capacity = 0;
}

static BOOL add_format(const GUID* class_id, CreateObjectCallback create_object,
                       const char* name, const char* extensions, const char* provider,
                       BOOL is_plugin) {
    if (g_format_count == g_format_capacity) {
        size_t          new_capacity = g_format_capacity ? g_format_capacity * 2 : 32;
        SevenZipFormat* grown = realloc(g_formats, new_capacity * sizeof(SevenZipFormat));
        if (!grown) return FALSE;
        g_formats = grown;
        g_format_capacity = new_capacity;
    }

    SevenZipFormat* format = &g_formats[g_format_count++];
    memset(format, 0, sizeof(*format));
    format->class_id = *class_id;
    format->create_object = create_object;
    format->is_plugin = is_plugin;
    strncpy(format->name, name ? name : "Unknown", sizeof(format->name) - 1);
    strncpy(format->extensions, extensions ? extensions : "", sizeof(format->extensions) - 1);
    strncpy(format->provider, provider ? provider : "7z.dll", sizeof(format->provider) - 1);
    return TRUE;
}

static BOOL add_provider_formats(GetNumberOfFormatsCallback  get_number_of_formats,
                                 GetHandlerProperty2Callback get_handler_property2,
                                 CreateObjectCallback        create_object,
                                 const char* provider, BOOL is_plugin) {
    uint32_t format_count = 0;
    if (!get_number_of_formats || !get_handler_property2 || !create_object ||
        get_number_of_formats(&format_count) != S_OK) {
        return FALSE;
    }

    for (uint32_t index = 0; index < format_count; index++) {
        PROPVARIANT class_id;
        PROPVARIANT name;
        PROPVARIANT extensions;
        char        name_text[64] = {0};
        char        extension_text[128] = {0};
        GUID        class_id_value;

        PropVariantInit(&class_id);
        PropVariantInit(&name);
        PropVariantInit(&extensions);

        if (get_handler_property2(index, 1, &class_id) != S_OK ||
            class_id.vt != VT_BSTR || !class_id.bstrVal ||
            SysStringByteLen(class_id.bstrVal) != sizeof(GUID)) {
            PropVariantClear(&class_id);
            PropVariantClear(&name);
            PropVariantClear(&extensions);
            continue;
        }

        memcpy(&class_id_value, class_id.bstrVal, sizeof(class_id_value));
        get_handler_property2(index, 0, &name);
        get_handler_property2(index, 2, &extensions);

        if (!copy_wide_to_text(name_text, sizeof(name_text), name.bstrVal)) {
            snprintf(name_text, sizeof(name_text), "%sFormat_%u", is_plugin ? "Plugin_" : "", index);
        }
        if (extensions.vt == VT_BSTR && extensions.bstrVal) {
            copy_wide_to_text(extension_text, sizeof(extension_text), extensions.bstrVal);
        }

        if (!add_format(&class_id_value, create_object, name_text, extension_text,
                        provider, is_plugin)) {
            PropVariantClear(&class_id);
            PropVariantClear(&name);
            PropVariantClear(&extensions);
            return FALSE;
        }

        if (archive_verbose_debug_enabled()) {
            printf("  %s%s: %s [%s]\n", is_plugin ? "[plugin] " : "", name_text,
                   extension_text[0] ? extension_text : "no extension", provider);
        }

        PropVariantClear(&class_id);
        PropVariantClear(&name);
        PropVariantClear(&extensions);
    }

    return TRUE;
}

static BOOL format_has_extension(const char* extensions, const char* extension) {
    const char* cursor = extensions;
    const char* wanted = extension;
    size_t      wanted_length;

    if (!extensions || !extension || !extension[0]) return FALSE;
    if (*wanted == '.') wanted++;
    wanted_length = strlen(wanted);
    if (wanted_length == 0) return FALSE;

    while (*cursor) {
        const char* token_start;
        size_t      token_length;

        while (*cursor == ' ' || *cursor == '\t' || *cursor == ';' ||
               *cursor == ',' || *cursor == '|') cursor++;
        token_start = cursor;
        while (*cursor && *cursor != ' ' && *cursor != '\t' && *cursor != ';' &&
               *cursor != ',' && *cursor != '|') cursor++;
        token_length = (size_t)(cursor - token_start);
        if (token_length > 0 && token_start[0] == '.') {
            token_start++;
            token_length--;
        }
        if (token_length == wanted_length && _strnicmp(token_start, wanted, token_length) == 0) {
            return TRUE;
        }
    }
    return FALSE;
}

/* Keep automatic archive probing limited to formats used by ADF workflows.
 * The 7-Zip registry still records every handler for diagnostics. */
static BOOL is_allowed_archive_extension(const char* extension) {
    return is_archive_extension_allowed(extension) ? TRUE : FALSE;
}

static void append_format_extensions(const char* extensions, string_vector_t* output) {
    const char* cursor = extensions;
    if (!extensions || !output) return;

    while (*cursor) {
        const char* token_start;
        size_t      token_length;
        char        normalized[64];

        while (*cursor == ' ' || *cursor == '\t' || *cursor == ';' ||
               *cursor == ',' || *cursor == '|') cursor++;
        token_start = cursor;
        while (*cursor && *cursor != ' ' && *cursor != '\t' && *cursor != ';' &&
               *cursor != ',' && *cursor != '|') cursor++;
        token_length = (size_t)(cursor - token_start);
        if (token_length == 0 || token_length >= sizeof(normalized) - 1 || token_start[0] == '*') continue;

        if (token_start[0] == '.') {
            snprintf(normalized, sizeof(normalized), "%.*s", (int)token_length, token_start);
        } else {
            snprintf(normalized, sizeof(normalized), ".%.*s", (int)token_length, token_start);
        }
        if (is_allowed_archive_extension(normalized) &&
            !string_vector_contains_ci(output, normalized)) {
            string_vector_push(output, normalized);
        }
    }
}

static BOOL initialize_library(void) {
    char library_path[MAX_PATH];
    char executable_directory[MAX_PATH];

    if (g_lib != NULL && g_format_count > 0) return TRUE;
    if (g_lib != NULL) cleanup_library();

    if (get_module_directory(executable_directory, sizeof(executable_directory)) &&
        snprintf(library_path, sizeof(library_path), "%s\\external_dlls\\7z.dll", executable_directory) >= 0 &&
        strlen(library_path) < sizeof(library_path)) {
        g_lib = LoadLibraryA(library_path);
    }
    if (g_lib == NULL) return FALSE;

    g_GetNumberOfFormats = (GetNumberOfFormatsCallback)GetProcAddress(g_lib, "GetNumberOfFormats");
    g_GetHandlerProperty2 = (GetHandlerProperty2Callback)GetProcAddress(g_lib, "GetHandlerProperty2");
    g_CreateObject = (CreateObjectCallback)GetProcAddress(g_lib, "CreateObject");
    if (!g_GetNumberOfFormats || !g_GetHandlerProperty2 || !g_CreateObject) {
        cleanup_library();
        return FALSE;
    }

    load_plugins();
    if (!add_provider_formats(g_GetNumberOfFormats, g_GetHandlerProperty2,
                              g_CreateObject, "7z.dll", FALSE)) {
        cleanup_library();
        return FALSE;
    }

    for (size_t i = 0; i < g_plugin_manager.count; i++) {
        SevenZipPlugin* plugin = &g_plugin_manager.items[i];
        if (!add_provider_formats(plugin->get_number_of_formats,
                                  plugin->get_handler_property2,
                                  plugin->create_object, plugin->filename, TRUE)) {
            if (archive_verbose_debug_enabled()) {
                printf("Could not enumerate formats from plugin %s\n", plugin->filename);
            }
        }
    }

    if (archive_verbose_debug_enabled()) {
        printf("Registered %zu 7-Zip format handler(s)\n", g_format_count);
    }
    return g_format_count > 0;
}

int Archive7z_Initialize(void) {
    return initialize_library() ? 1 : 0;
}

int Archive7z_IsExtensionSupported(const char* extension) {
    const char* extension_start = extension;

    if (extension) {
        const char* last_dot = strrchr(extension, '.');
        if (last_dot) extension_start = last_dot;
    }
    if (!initialize_library()) return 0;
    for (size_t i = 0; i < g_format_count; i++) {
        if (format_has_extension(g_formats[i].extensions, extension_start)) return 1;
    }
    return 0;
}

int Archive7z_IsArchiveExtension(const char* extension) {
    const char* extension_start = extension;

    if (extension) {
        const char* last_dot = strrchr(extension, '.');
        if (last_dot) extension_start = last_dot;
    }
    if (!is_allowed_archive_extension(extension_start)) return 0;
    return Archive7z_IsExtensionSupported(extension_start);
}

void Archive7z_AppendSupportedExtensions(string_vector_t* extensions) {
    if (!extensions || !initialize_library()) return;
    for (size_t i = 0; i < g_format_count; i++) {
        append_format_extensions(g_formats[i].extensions, extensions);
    }
}

int Archive7z_PrintDiagnostics(void) {
    if (!initialize_library()) {
        print_header("7-Zip formats", C_SUBHEADER, ICON_INFO, HDR_STYLE_SINGLE);
        print_field_label("Status");
        printf("%sunavailable (7z.dll could not be initialized)%s\n", C_BAD, C_RST);
        return 0;
    }

    print_header("7-Zip formats", C_SUBHEADER, ICON_INFO, HDR_STYLE_SINGLE);
    print_field_label("Handlers");
    printf("%s%zu%s\n", C_GOOD, g_format_count, C_RST);
    for (size_t i = 0; i < g_format_count; i++) {
        const SevenZipFormat* format = &g_formats[i];
        print_field_label_len(format->name, 18);
        if (format->extensions[0] != '\0') {
            printf("%s%s%s %s[%s]%s\n", C_DEF, format->extensions, C_RST, C_LBL, format->provider, C_RST);
        } else {
            printf("%s[%s]%s\n", C_LBL, format->provider, C_RST);
        }
    }
    return 1;
}

void cleanup_library(void) {
    clear_format_registry();
    unload_plugins();
    if (g_lib != NULL) {
        FreeLibrary(g_lib);
        g_lib = NULL;
    }
    g_GetNumberOfFormats = NULL;
    g_GetHandlerProperty2 = NULL;
    g_CreateObject = NULL;
}

static BOOL is_archive_solid(IInArchive* archive) {
    PROPVARIANT solid_prop;
    PropVariantInit(&solid_prop);

    HRESULT hr = archive->vtable->GetArchiveProperty(archive, kpidSolid, &solid_prop);
    BOOL    is_solid = FALSE;

    if (SUCCEEDED(hr) && solid_prop.vt == VT_BOOL) {
        is_solid = solid_prop.boolVal != VARIANT_FALSE;
    }

    PropVariantClear(&solid_prop);
    return is_solid;
}

static void cleanup_stream(IInStream* stream) {
    if (stream->is_file_stream && stream->source.file.file) {
        fclose(stream->source.file.file);
        stream->source.file.file = NULL;
    }
}

static IInStream* create_memory_stream(uint8_t* data, size_t size) {
    static IInStreamVTable vtable = {
      .QueryInterface = (void*)instream_query_interface,
      .AddRef = (void*)instream_add_ref,
      .Release = (void*)instream_release,
      .Read = (void*)instream_read,
      .Seek = (void*)instream_seek};

    IInStream* stream = malloc(sizeof(IInStream));
    if (!stream) return NULL;

    stream->vtable = &vtable;
    stream->num_refs = 1;
    stream->source.memory.data = data;
    stream->source.memory.data_size = size;
    stream->position = 0;
    stream->is_file_stream = FALSE;

    return stream;
}

static IInStream* create_file_stream(FILE* file, uint64_t file_size) {
    static IInStreamVTable vtable = {
      .QueryInterface = (void*)instream_query_interface,
      .AddRef = (void*)instream_add_ref,
      .Release = (void*)instream_release,
      .Read = (void*)instream_read,
      .Seek = (void*)instream_seek};

    IInStream* stream = malloc(sizeof(IInStream));
    if (!stream) return NULL;

    stream->vtable = &vtable;
    stream->num_refs = 1;
    stream->source.file.file = file;
    stream->source.file.file_size = file_size;
    stream->position = 0;
    stream->is_file_stream = TRUE;

    return stream;
}

static void initialize_callbacks(IArchiveOpenCallback* callback, ISequentialOutStream* out_stream, IArchiveExtractCallback* extract_callback) {
    static IArchiveOpenCallbackVTable callback_vt = {
      .QueryInterface = (void*)callback_query_interface,
      .AddRef = (void*)callback_add_ref,
      .Release = (void*)callback_release,
      .SetTotal = (void*)callback_set_total,
      .SetCompleted = (void*)callback_set_completed};

    static ISequentialOutStreamVTable out_stream_vt = {
      .QueryInterface = (void*)outstream_query_interface,
      .AddRef = (void*)outstream_add_ref,
      .Release = (void*)outstream_release,
      .Write = (void*)outstream_write};

    static IArchiveExtractCallbackVTable extract_callback_vt = {
      .QueryInterface = (void*)extract_query_interface,
      .AddRef = (void*)extract_add_ref,
      .Release = (void*)extract_release,
      .SetTotal = (void*)extract_set_total,
      .SetCompleted = (void*)extract_set_completed,
      .GetStream = (void*)extract_get_stream,
      .PrepareOperation = (void*)extract_prepare_operation,
      .SetOperationResult = (void*)extract_set_operation_result};

    callback->vtable = &callback_vt;
    callback->num_refs = 1;

    out_stream->vtable = &out_stream_vt;
    out_stream->num_refs = 1;

    extract_callback->vtable = &extract_callback_vt;
    extract_callback->num_refs = 1;
    extract_callback->out_stream = out_stream;
}

static IInArchive* try_open_archive(IInStream* stream, IArchiveOpenCallback* callback, const char* archive_path, int depth) {
    for (size_t fmt = 0; fmt < g_format_count; fmt++) {
        if (interrupt_requested()) return NULL;
        IInArchive*     archive = NULL;
        SevenZipFormat* format = &g_formats[fmt];
        if (format->create_object(&format->class_id, &IID_IInArchive, (void**)&archive) == S_OK && archive != NULL) {
            uint64_t maxCheckStartPosition = 1024 * 1024;
            stream->vtable->Seek(stream, 0, SEEK_SET, NULL);

            if (archive->vtable->Open(archive, stream, &maxCheckStartPosition, callback) == S_OK) {
                if (archive_debug_enabled()) {
                    printf("%*s%sArchive: %s%s%s - format: %s (%s%s)\n", depth * 2, "", C_LBL_C, C_FIL, archive_path, C_RST,
                           format->name, format->is_plugin ? "plugin: " : "built-in: ", format->provider);
                }
                return archive;
            }

            archive->vtable->Close(archive);
        }
    }

    return NULL;
}

size_t count_adf_files_in_archive(IInArchive* archive) {
    uint32_t num_items = 0;
    if (archive->vtable->GetNumberOfItems(archive, &num_items) != S_OK) {
        return 0;
    }

    size_t adf_count = 0;
    for (uint32_t i = 0; i < num_items && !interrupt_requested(); i++) {
        PROPVARIANT path;
        PropVariantInit(&path);
        archive->vtable->GetProperty(archive, i, kpidPath, &path);

        if (path.vt == VT_BSTR) {
            char extracted_file_name[512] = "unknown";
            WideCharToMultiByte(CP_UTF8, 0, path.bstrVal, -1, extracted_file_name, sizeof(extracted_file_name), NULL, NULL);
            if (ends_with_case_insensitive(extracted_file_name, ".adf")) {
                adf_count++;
            }
        }

        PropVariantClear(&path);
    }

    return adf_count;
}

// Internal helper function to process archive
static int process_archive_internal(const char* archive_path, const char* archive_name, IInStream* stream, ExtractedFileCallback ext_callback, void* callback_context, ArchiveFileExtractionModeCallback archive_extraction_mode, CommandStats* command_stats, int depth, bool report_unsupported) {
    if (depth > 10) {
        if (search_debug) {
            printf("%*sMaximum recursion depth reached\n", depth * 2, "");
        }
        return -1;
    }

    if (!initialize_library()) {
        if (search_debug) {
            printf("%*sFailed to load 7-Zip library\n", depth * 2, "");
        }
        return -1;
    }

    IArchiveOpenCallback    callback;
    ISequentialOutStream    out_stream = {0};
    IArchiveExtractCallback extract_callback;

    initialize_callbacks(&callback, &out_stream, &extract_callback);

    IInArchive* archive = try_open_archive(stream, &callback, archive_path, depth);
    if (!archive) {
        if (search_debug && report_unsupported) {
            printf("%*s%sArchive%s: %s - Unsupported or corrupted archive format\n", depth * 2, "", C_LBL_C, C_RST, archive_path);
        }
        return -1;
    }

    uint32_t num_items = 0;
    if (archive->vtable->GetNumberOfItems(archive, &num_items) != S_OK) {
        if (search_debug) {
            printf("%*sFailed to get number of items in %s\n", (depth + 1) * 2, "", archive_path);
        }
        archive->vtable->Close(archive);
        return -1;
    }

    if (search_debug) {
        printf("%*s%s   Info%s: %ssolid, %u files\n", depth * 2, "", C_LBL_C, C_RST, is_archive_solid(archive) ? "" : "not ", num_items);
    }

    size_t adf_count = count_adf_files_in_archive(archive);

    if (interrupt_requested()) {
        archive->vtable->Close(archive);
        return -1;
    }

    // printf("%*sADFs found: %zu\n", (depth + 1) * 2, "", adf_count);

    command_stats->adf_files_found += adf_count;
    command_stats->other_files_found += num_items - adf_count;

    bool is_solid = is_archive_solid(archive);

    // ===================================================================================================
    // EXTRACTING SOLID archives, process files one by one
    // ===================================================================================================
    if (is_solid /* && adf_count > 0*/) {
        // For solid archives, use batch extraction
        if (search_debug) {
            printf("%*sExtracting %zu files in batch mode\n", (depth + 1) * 2, "", adf_count);
        }

        // Pre-allocate buffers and gather file info
        struct
        {
            char     name[512];
            uint8_t* buffer;
            size_t   size;
            uint32_t index;
            int      should_be_extracted;
        }*     files = calloc(num_items, sizeof(*files));
        size_t valid_files = 0;

        if (files) {
            // First pass: gather file information and pre-allocate buffers
            for (uint32_t i = 0; i < num_items && !interrupt_requested(); i++) {
                PROPVARIANT path, size;
                PropVariantInit(&path);
                PropVariantInit(&size);

                archive->vtable->GetProperty(archive, i, kpidPath, &path);
                archive->vtable->GetProperty(archive, i, kpidSize, &size);

                size_t item_size;

                if (path.vt == VT_BSTR && prop_variant_to_size(&size, &item_size)) {
                    WideCharToMultiByte(CP_UTF8, 0, path.bstrVal, -1, files[valid_files].name, sizeof(files[valid_files].name) - 1, NULL, NULL);
                    ArchiveFileExtractionMode extract_mode = archive_extraction_mode((char*)archive_path, (char*)files[valid_files].name, item_size);

                    // printf("Archive extraction mode %d\n", extract_mode);

                    files[valid_files].size = item_size;
                    files[valid_files].index = i;
                    files[valid_files].should_be_extracted =
                        extract_mode == EXTRACTION_FILE_CONTENT ||
                        extract_mode == EXTRACTION_FILE_CONTENT_NO_RECURSE;
                    files[valid_files].buffer = malloc(files[valid_files].size);
                    if (files[valid_files].buffer) {
                        valid_files++;
                    }
                }

                PropVariantClear(&path);
                PropVariantClear(&size);
            }

            if (!interrupt_requested() && valid_files > 0) {
                // Initialize batch extraction structures
                static ISequentialOutStreamVTable batch_stream_vt = {
                  .QueryInterface = (void*)batch_outstream_query_interface,
                  .AddRef = (void*)batch_outstream_add_ref,
                  .Release = (void*)batch_outstream_release,
                  .Write = (void*)batch_outstream_write};

                static IArchiveExtractCallbackVTable batch_callback_vt = {
                  .QueryInterface = (void*)batch_extract_query_interface,
                  .AddRef = (void*)batch_extract_add_ref,
                  .Release = (void*)batch_extract_release,
                  .SetTotal = (void*)batch_extract_set_total,
                  .SetCompleted = (void*)batch_extract_set_completed,
                  .GetStream = (void*)batch_extract_get_stream,
                  .PrepareOperation = (void*)batch_extract_prepare_operation,
                  .SetOperationResult = (void*)batch_extract_set_operation_result};

                IBatchSequentialOutStream batch_stream = {
                  .vtable = &batch_stream_vt,
                  .num_refs = 1,
                  .file_buffers = calloc(valid_files, sizeof(BatchFileBuffer)),
                  .num_files = valid_files,
                  .current_file_index = 0};

                if (batch_stream.file_buffers) {
                    // Set up file buffers
                    uint32_t* indices = malloc(valid_files * sizeof(uint32_t));
                    size_t    files_to_extract_count = 0;

                    if (indices) {
                        for (size_t i = 0; i < valid_files && !interrupt_requested(); i++) {
                            if (files[i].should_be_extracted) {
                                batch_stream.file_buffers[files_to_extract_count].buffer = files[i].buffer;
                                batch_stream.file_buffers[files_to_extract_count].capacity = files[i].size;
                                batch_stream.file_buffers[files_to_extract_count].current_pos = 0;
                                batch_stream.file_buffers[files_to_extract_count].size = 0;
                                indices[files_to_extract_count] = files[i].index;
                                files_to_extract_count++;
                            } else {
                                if (search_debug) {
                                    fprintf(stderr, "%*sSkipping extracting %s\n", (depth + 1) * 2, "", files[i].name);
                                    command_stats->other_files_skipped++;
                                }

                                command_stats->other_files_skipped++;
                            }
                        }

                        if (!interrupt_requested() && files_to_extract_count > 0) {
                            IBatchArchiveExtractCallback batch_callback = {
                              .vtable = &batch_callback_vt,
                              .num_refs = 1,
                              .batch_stream = &batch_stream};

                            // Extract all files at once
                            HRESULT extract_result = archive->vtable->Extract(archive, indices, (uint32_t)files_to_extract_count, 0, (IArchiveExtractCallback*)&batch_callback);

                            if (extract_result == S_OK) {
                                // Process extracted files
                                for (size_t i = 0; i < valid_files && !interrupt_requested(); i++) {
                                    if (files[i].should_be_extracted) {
                                        BatchFileBuffer* buf = &batch_stream.file_buffers[i];
                                        if (buf->size > 0 && ext_callback) {
                                            mem_buffer_t extracted = mem_buffer_borrow(buf->buffer, buf->size);
                                            ext_callback(callback_context, archive_path, files[i].name, &extracted, depth);
                                        }
                                    } else if (search_debug) {
                                        fprintf(stderr, "%*sSkipping extracting %s\n", (depth + 1) * 2, "", files[i].name);
                                    }
                                }
                            } else {
                                if (search_debug) {
                                    fprintf(stderr, "%*sExtracting %s failed.\n", (depth + 1) * 2, "", archive_path);
                                    command_stats->adf_files_skipped++;
                                }
                            }
                        }
                        free(indices);
                    }
                    free(batch_stream.file_buffers);
                }
            }

            // Cleanup buffers
            for (size_t i = 0; i < valid_files; i++) {
                if (files[i].buffer) {
                    free(files[i].buffer);
                }
            }
            free(files);
        }
    } else {
        // ===================================================================================================
        // EXTRACTING NON-SOLID archives, process files one by one
        // ===================================================================================================
        for (uint32_t i = 0; i < num_items && !interrupt_requested(); i++) {
            PROPVARIANT path, size;
            PropVariantInit(&path);
            PropVariantInit(&size);

            archive->vtable->GetProperty(archive, i, kpidPath, &path);
            archive->vtable->GetProperty(archive, i, kpidSize, &size);

            char   extracted_file_name[512] = "unknown";
            size_t file_size = 0;

            if (path.vt == VT_BSTR) {
                WideCharToMultiByte(CP_UTF8, 0, path.bstrVal, -1, extracted_file_name, sizeof(extracted_file_name), NULL, NULL);
                if (search_debug) {
                    printf("%*sFile path: %s\n", (depth + 1) * 2, "", extracted_file_name);
                }
            }

            prop_variant_to_size(&size, &file_size);

            ArchiveFileExtractionMode extract_mode = archive_extraction_mode((char*)archive_path, extracted_file_name, (size_t)file_size);

            if (extract_mode == EXTRACTION_FILE_CONTENT || extract_mode == EXTRACTION_FILE_CONTENT_NO_RECURSE) {
                out_stream.buffer = malloc(file_size ? (size_t)file_size : 1);
                if (out_stream.buffer != NULL) {
                    out_stream.buffer_capacity = file_size ? (size_t)file_size : 1;
                    out_stream.current_pos = 0;
                    out_stream.buffer_size = 0;

                    uint32_t indices[1] = {i};
                    HRESULT  extract_result = archive->vtable->Extract(archive, indices, 1, 0, &extract_callback);

                    if (extract_result == S_OK) {
                        mem_buffer_t extracted = mem_buffer_borrow(out_stream.buffer, out_stream.buffer_size);
                        if (search_debug) {
                            // printf("%*sExtracted %zu bytes\n", (depth + 1) * 2, "", out_stream.buffer_size);
                        }

                        if (ext_callback != NULL /*&& ends_with_case_insensitive(extracted_file_name, ".adf")*/) {
                            ext_callback(callback_context, archive_path, extracted_file_name, &extracted, depth);
                        } else if (search_debug) {
                            // fprintf(stderr, "%*s4Skipping processing %s\n", (depth + 1) * 2, "", extracted_file_name);
                            // command_stats->other_files_skipped++;
                        }

                        if (extract_mode == EXTRACTION_FILE_CONTENT && Archive7z_IsArchiveExtension(extracted_file_name)) {
                            if (search_debug) {
                                printf("%*sDetected nested archive, processing recursively...\n", (depth + 1) * 2, "");
                            }
                            char* nested_path = malloc(strlen(archive_path) + strlen(extracted_file_name) + 4);
                            if (nested_path) {
                                sprintf(nested_path, "%s\\%s", archive_path, extracted_file_name);
                                ProcessArchiveBuffer(nested_path, extracted_file_name, &extracted, ext_callback, callback_context, archive_extraction_mode, command_stats, depth + 1);
                                free(nested_path);
                            }
                        }
                    } else if (search_debug) {
                        printf("%*sExtraction failed: 0x%08lx\n", (depth + 1) * 2, "", (unsigned long)extract_result);
                    }

                    free(out_stream.buffer);
                    out_stream.buffer = NULL;
                }
            } else {
                if (search_debug) {
                    fprintf(stderr, "%*sSkipping extracting %s\n", (depth + 1) * 2, "", extracted_file_name);
                }
                command_stats->other_files_skipped++;
            }

            PropVariantClear(&path);
            PropVariantClear(&size);
        }
    }

    archive->vtable->Close(archive);

    if (search_debug) {
        printf("%*s%sEnd Archive %s%s\n", depth * 2, "", C_LBL_C, archive_name, C_RST);
    }

    return interrupt_requested() ? -1 : 0;
}

// Supported by 7z - ".adz", ".gz", ".lha", ".lzh", ".7z", ".zip", ".rar", ".arj", ".iso"
// Process archive from memory buffer
int ProcessArchiveBuffer(const char* archive_path, const char* archive_name, const mem_buffer_t* archive_data, ExtractedFileCallback ext_callback, void* callback_context, ArchiveFileExtractionModeCallback archive_extraction_mode, CommandStats* command_stats, int depth) {
    if (!archive_data || !archive_data->data || archive_data->size == 0) return -1;

    IInStream* stream = create_memory_stream(archive_data->data, archive_data->size);
    if (!stream) {
        if (search_debug) {
            printf("%*sFailed to create input stream\n", depth * 2, "");
        }
        return -1;
    }

    int result = process_archive_internal(archive_path, archive_name, stream, ext_callback, callback_context, archive_extraction_mode, command_stats, depth, true);
    stream->vtable->Release(stream);
    free(stream);
    return result;
}

int ProcessArchiveBufferProbe(const char* archive_path, const char* archive_name, const mem_buffer_t* archive_data, ExtractedFileCallback ext_callback, void* callback_context, ArchiveFileExtractionModeCallback archive_extraction_mode, CommandStats* command_stats, int depth) {
    if (!archive_data || !archive_data->data || archive_data->size == 0) return -1;

    IInStream* stream = create_memory_stream(archive_data->data, archive_data->size);
    if (!stream) return -1;

    int result = process_archive_internal(archive_path, archive_name, stream, ext_callback, callback_context, archive_extraction_mode, command_stats, depth, false);
    stream->vtable->Release(stream);
    free(stream);
    return result;
}

// Supported by 7z - ".adz", ".gz", ".lha", ".lzh", ".7z", ".zip", ".rar", ".arj", ".iso"
// Process archive from file
static int process_large_archive_file(const char* archive_path, const char* archive_name, FILE* file, uint64_t file_size, ExtractedFileCallback ext_callback, void* callback_context, CommandStats* command_stats, ArchiveFileExtractionModeCallback archive_extraction_mode, int depth) {
    IInStream* stream = create_file_stream(file, file_size);
    if (!stream) {
        if (search_debug) {
            printf("%*sFailed to create file stream\n", depth * 2, "");
        }
        fclose(file);
        return -1;
    }

    int result = process_archive_internal(archive_path, archive_name, stream, ext_callback, callback_context, archive_extraction_mode, command_stats, depth, true);
    stream->vtable->Release(stream);
    free(stream);
    return result;
}

// Supported by 7z - ".adz", ".gz", ".lha", ".lzh", ".7z", ".zip", ".rar", ".arj", ".iso"
// Function to process archive from file path
int ProcessArchiveFile(const char* archive_path, ExtractedFileCallback ext_callback, void* callback_context, ArchiveFileExtractionModeCallback archive_extraction_mode, CommandStats* command_stats, int depth) {
    if (archive_path == NULL) {
        if (search_debug) {
            log_message(LOG_ERROR, "Archive path is NULL\n");
        }
        return -1;
    }

    // Get file size first
    uint64_t archive_file_size = get_file_size(archive_path);
    if (archive_file_size == 0) {
        if (search_debug) {
            log_message(LOG_ERROR, "Invalid file size for %s\n", archive_path);
        }
        return -1;
    }

    // Extract filename from path
    const char* archive_name = strrchr(archive_path, '\\');
    if (archive_name == NULL) {
        archive_name = strrchr(archive_path, '/');
    }
    archive_name = archive_name ? archive_name + 1 : archive_path;

    FILE* file = fopen(archive_path, "rb");
    if (file == NULL) {
        if (search_debug) {
            log_message(LOG_ERROR, "Cannot open file %s\n", archive_path);
        }
        return -1;
    }

    int result;

    if (archive_file_size >= FILE_STREAMING_THRESHOLD_BYTES) {
        // For large files, use file-based streaming
        if (search_debug) {
            printf("Large file detected (%llu bytes), using file-based streaming\n", archive_file_size);
        }
        result = process_large_archive_file(archive_path, archive_name, file, archive_file_size, ext_callback, callback_context, command_stats, archive_extraction_mode, depth);
    } else {
        // For smaller files, use memory-based approach
        uint8_t* archive_data = malloc((size_t)archive_file_size);
        if (archive_data == NULL) {
            if (search_debug) {
                log_message(LOG_ERROR, "Cannot allocate memory for file %s\n", archive_path);
            }
            fclose(file);
            return -1;
        }

        size_t read_size = fread(archive_data, 1, (size_t)archive_file_size, file);
        fclose(file);

        if (read_size != (size_t)archive_file_size) {
            if (search_debug) {
                log_message(LOG_ERROR, "Failed to read complete file %s\n", archive_path);
            }
            free(archive_data);
            return -1;
        }

        mem_buffer_t archive_buffer = mem_buffer_borrow(archive_data, (size_t)archive_file_size);
        result = ProcessArchiveBuffer(archive_path, archive_name, &archive_buffer, ext_callback, callback_context, archive_extraction_mode, command_stats, depth);
        free(archive_data);
    }

    return result;
}
