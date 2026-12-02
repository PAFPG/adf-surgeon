#include "dll_diagnostics.h"

#include <stdio.h>
#include <windows.h>

#include "utils.h"
#include "print.h"
#include "color.h"
#include "../archives/7z.h"

typedef DWORD(WINAPI* GetFileVersionInfoSizeAProc)(LPCSTR filename, LPDWORD handle);
typedef BOOL(WINAPI* GetFileVersionInfoAProc)(LPCSTR filename, DWORD handle, DWORD length, LPVOID data);
typedef BOOL(WINAPI* VerQueryValueAProc)(LPCVOID block, LPCSTR sub_block, LPVOID* buffer, PUINT length);

static void print_diagnostic_field(const char* label, const char* value, const char* value_color) {
    print_field_label(label);
    printf("%s%s%s\n", value_color, value, C_RST);
}

static const char* get_binary_architecture(const char* path) {
    FILE*    file;
    uint32_t pe_offset;
    uint32_t signature;
    uint16_t machine;

    file = fopen(path, "rb");
    if (!file) return "unknown";
    if (fseek(file, 0x3c, SEEK_SET) != 0 || fread(&pe_offset, sizeof(pe_offset), 1, file) != 1 ||
        fseek(file, (long)pe_offset, SEEK_SET) != 0 || fread(&signature, sizeof(signature), 1, file) != 1 ||
        fread(&machine, sizeof(machine), 1, file) != 1 || signature != 0x00004550) {
        fclose(file);
        return "unknown";
    }
    fclose(file);

    if (machine == 0x8664) return "x64";
    if (machine == 0x014c) return "x86";
    if (machine == 0xaa64) return "ARM64";
    return "other";
}

static void print_version_metadata(const char* path) {
    HMODULE                     version_library;
    GetFileVersionInfoSizeAProc get_size;
    GetFileVersionInfoAProc     get_info;
    VerQueryValueAProc          query_value;
    DWORD                       handle = 0;
    DWORD                       size;
    void*                       data;
    char*                       value;
    UINT                        value_size;

    version_library = LoadLibraryA("version.dll");
    if (!version_library) return;
    get_size = (GetFileVersionInfoSizeAProc)GetProcAddress(version_library, "GetFileVersionInfoSizeA");
    get_info = (GetFileVersionInfoAProc)GetProcAddress(version_library, "GetFileVersionInfoA");
    query_value = (VerQueryValueAProc)GetProcAddress(version_library, "VerQueryValueA");
    if (!get_size || !get_info || !query_value) goto cleanup;

    size = get_size(path, &handle);
    if (size == 0) goto cleanup;
    data = malloc(size);
    if (!data) goto cleanup;
    if (!get_info(path, 0, size, data)) {
        free(data);
        goto cleanup;
    }

    if (query_value(data, "\\StringFileInfo\\040904b0\\FileVersion", (void**)&value, &value_size) && value_size > 0) {
        print_diagnostic_field("Version", value, C_DEF);
    }
    if (query_value(data, "\\StringFileInfo\\040904b0\\CompanyName", (void**)&value, &value_size) && value_size > 0) {
        print_diagnostic_field("Author", value, C_DEF);
    }
    free(data);

cleanup:
    FreeLibrary(version_library);
}

static void print_dll_status(const char* label, const char* path, const char* relative_path) {
    HMODULE library;
    char    error_message[64];

    print_header(label, C_SUBHEADER, ICON_INFO, HDR_STYLE_SINGLE);
    print_diagnostic_field("Path", relative_path, C_FIL);
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) {
        print_diagnostic_field("Found", "no", C_BAD);
        return;
    }

    print_diagnostic_field("Found", "yes", C_GOOD);
    print_diagnostic_field("Architecture", get_binary_architecture(path), C_DEF);
    print_version_metadata(path);
    library = LoadLibraryA(path);
    if (library) {
        print_diagnostic_field("LoadLibrary", "yes", C_GOOD);
        FreeLibrary(library);
    } else {
        snprintf(error_message, sizeof(error_message), "no (Windows error %lu)", GetLastError());
        print_diagnostic_field("LoadLibrary", error_message, C_BAD);
    }
}

static void print_plugin_diagnostics(const char* executable_directory) {
    WIN32_FIND_DATAA find_data;
    HANDLE           find_handle;
    char             pattern[MAX_PATH];
    char             path[MAX_PATH];
    char             relative_path[MAX_PATH];

    if (snprintf(pattern, sizeof(pattern), "%s\\external_dlls\\7z_plugins\\*.dll", executable_directory) < 0 ||
        strlen(pattern) >= sizeof(pattern)) {
        return;
    }
    find_handle = FindFirstFileA(pattern, &find_data);
    if (find_handle == INVALID_HANDLE_VALUE) {
        print_header("7-Zip plug-ins", C_SUBHEADER, ICON_INFO, HDR_STYLE_SINGLE);
        print_diagnostic_field("Found", "no", C_BAD);
        return;
    }

    print_header("7-Zip plug-ins", C_SUBHEADER, ICON_INFO, HDR_STYLE_SINGLE);
    do {
        if (find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (snprintf(path, sizeof(path), "%s\\external_dlls\\7z_plugins\\%s", executable_directory, find_data.cFileName) < 0 ||
            strlen(path) >= sizeof(path)) {
            continue;
        }
        snprintf(relative_path, sizeof(relative_path), "external_dlls\\7z_plugins\\%s", find_data.cFileName);
        print_dll_status(find_data.cFileName, path, relative_path);
    } while (FindNextFileA(find_handle, &find_data));
    FindClose(find_handle);
}

void print_dll_diagnostics(void) {
    const char* executable_directory = get_exe_directory();
    char        path[MAX_PATH];

    if (!executable_directory) {
        printf("DLL diagnostics unavailable: executable directory could not be determined.\n");
        return;
    }

    print_header("Optional DLL diagnostics", C_HEADER, ICON_INFO, HDR_STYLE_DOUBLE);
    snprintf(path, sizeof(path), "%s\\external_dlls\\7z.dll", executable_directory);
    print_dll_status("7z.dll", path, "external_dlls\\7z.dll");
    snprintf(path, sizeof(path), "%s\\external_dlls\\CAPSImg.dll", executable_directory);
    print_dll_status("CAPSImg.dll", path, "external_dlls\\CAPSImg.dll");
    print_plugin_diagnostics(executable_directory);
    Archive7z_PrintDiagnostics();
}