#include "ipf.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "adf_operations.h"
#include "color.h"
#include "constants.h"
#include "globals.h"
#include "logs.h"
#include "memwatch.h"
#include "mfm.h"
#include "print.h"
#include "utils.h"
#include "utils-file.h"
#include "third_party/ipf/Comtype.h"
#include "third_party/ipf/CapsAPI.h"

typedef SDWORD(__cdecl* CapsInitProc)(void);
typedef SDWORD(__cdecl* CapsExitProc)(void);
typedef SDWORD(__cdecl* CapsAddImageProc)(void);
typedef SDWORD(__cdecl* CapsRemImageProc)(SDWORD id);
typedef SDWORD(__cdecl* CapsLockImageProc)(SDWORD id, PCHAR name);
typedef SDWORD(__cdecl* CapsUnlockImageProc)(SDWORD id);
typedef SDWORD(__cdecl* CapsLoadImageProc)(SDWORD id, UDWORD flag);
typedef SDWORD(__cdecl* CapsGetImageInfoProc)(PCAPSIMAGEINFO image_info, SDWORD id);
typedef SDWORD(__cdecl* CapsLockTrackProc)(PCAPSTRACKINFO track_info, SDWORD id, UDWORD cylinder, UDWORD head, UDWORD flag);
typedef SDWORD(__cdecl* CapsUnlockTrackProc)(SDWORD id, UDWORD cylinder, UDWORD head);

typedef struct
{
    HMODULE              library;
    CapsInitProc         init;
    CapsExitProc         exit;
    CapsAddImageProc     add_image;
    CapsRemImageProc     remove_image;
    CapsLockImageProc    lock_image;
    CapsUnlockImageProc  unlock_image;
    CapsLoadImageProc    load_image;
    CapsGetImageInfoProc get_image_info;
    CapsLockTrackProc    lock_track;
    CapsUnlockTrackProc  unlock_track;
    bool                 initialized;
} CapsApi;

static bool ipf_load_caps_api(CapsApi* api) {
    char       library_path[MAX_PATH];
    char       module_directory[MAX_PATH];
    const char suffix[] = "\\external_dlls\\CAPSImg.dll";

    memset(api, 0, sizeof(*api));

    if (!get_module_directory(module_directory, sizeof(module_directory)) ||
        strlen(module_directory) + sizeof(suffix) > sizeof(library_path)) {
        log_message(LOG_ERROR, "Unable to construct the CAPSImg.dll path.\n");
        return false;
    }
    strcpy(library_path, module_directory);
    strcat(library_path, suffix);

    api->library = LoadLibraryA(library_path);
    if (!api->library) {
        log_message(LOG_ERROR, "IPF support requires external_dlls\\CAPSImg.dll next to the executable or plugin.\n");
        return false;
    }

    api->init = (CapsInitProc)GetProcAddress(api->library, "CAPSInit");
    api->exit = (CapsExitProc)GetProcAddress(api->library, "CAPSExit");
    api->add_image = (CapsAddImageProc)GetProcAddress(api->library, "CAPSAddImage");
    api->remove_image = (CapsRemImageProc)GetProcAddress(api->library, "CAPSRemImage");
    api->lock_image = (CapsLockImageProc)GetProcAddress(api->library, "CAPSLockImage");
    api->unlock_image = (CapsUnlockImageProc)GetProcAddress(api->library, "CAPSUnlockImage");
    api->load_image = (CapsLoadImageProc)GetProcAddress(api->library, "CAPSLoadImage");
    api->get_image_info = (CapsGetImageInfoProc)GetProcAddress(api->library, "CAPSGetImageInfo");
    api->lock_track = (CapsLockTrackProc)GetProcAddress(api->library, "CAPSLockTrack");
    api->unlock_track = (CapsUnlockTrackProc)GetProcAddress(api->library, "CAPSUnlockTrack");

    if (!api->init || !api->exit || !api->add_image || !api->remove_image || !api->lock_image || !api->unlock_image || !api->load_image || !api->get_image_info || !api->lock_track || !api->unlock_track) {
        log_message(LOG_ERROR, "CAPSImg.dll does not export the required IPF API.\n");
        FreeLibrary(api->library);
        api->library = NULL;
        return false;
    }

    if (api->init() != imgeOk) {
        log_message(LOG_ERROR, "Unable to initialize CAPSImg.dll.\n");
        FreeLibrary(api->library);
        api->library = NULL;
        return false;
    }

    api->initialized = true;
    return true;
}

static void ipf_unload_caps_api(CapsApi* api) {
    if (api->initialized) {
        api->exit();
    }
    if (api->library) {
        FreeLibrary(api->library);
    }
    memset(api, 0, sizeof(*api));
}

static const char* ipf_platform_name(uint32_t platform) {
    switch (platform) {
        case ciipAmiga:
            return "Amiga";
        case ciipAtariST:
            return "Atari ST";
        case ciipPC:
            return "PC";
        default:
            return "Unknown";
    }
}

static const char* ipf_track_type_name(uint32_t type) {
    switch (type & CTIT_MASK_TYPE) {
        case ctitNoise:
            return "Noise";
        case ctitAuto:
            return "Automatic";
        case ctitVar:
            return "Variable";
        default:
            return "Unspecified";
    }
}

int ipf_show_info(const char* ipf_path) {
    CapsApi              caps_api;
    SDWORD               image_id = -1;
    bool                 image_locked = false;
    int                  result = FN_FAIL;
    struct CapsImageInfo image_info = {0};
    char                 platforms[64] = {0};

    if (!ipf_load_caps_api(&caps_api)) goto cleanup;

    image_id = caps_api.add_image();
    if (image_id < 0) {
        log_message(LOG_ERROR, "Unable to create an IPF image container.\n");
        goto cleanup;
    }

    if (caps_api.lock_image(image_id, (PCHAR)ipf_path) != imgeOk) {
        log_message(LOG_ERROR, "Unable to open IPF image %s.\n", ipf_path);
        goto cleanup;
    }
    image_locked = true;

    if (caps_api.load_image(image_id, 0) != imgeOk ||
        caps_api.get_image_info(&image_info, image_id) != imgeOk) {
        log_message(LOG_ERROR, "Unable to read IPF image information.\n");
        goto cleanup;
    }

    for (size_t index = 0; index < CAPS_MAXPLATFORM && image_info.platform[index] != ciipNA; index++) {
        if (platforms[0]) strncat(platforms, ", ", sizeof(platforms) - strlen(platforms) - 1);
        strncat(platforms, ipf_platform_name(image_info.platform[index]), sizeof(platforms) - strlen(platforms) - 1);
    }

    print_field_label("Image type");
    print_field_string(image_info.type == ciitFDD ? "Floppy disk" : "Unknown", FIELD_LEN, C_DEF, SD_NL);
    print_field_label("Cylinders");
    printf("%u-%u\n", image_info.mincylinder, image_info.maxcylinder);
    print_field_label("Heads");
    printf("%u-%u\n", image_info.minhead, image_info.maxhead);
    print_field_label("Created");
    if (image_info.crdt.year) {
        printf("%04u-%02u-%02u %02u:%02u:%02u\n", image_info.crdt.year, image_info.crdt.month,
               image_info.crdt.day, image_info.crdt.hour, image_info.crdt.min, image_info.crdt.sec);
    } else {
        printf("Not specified\n");
    }
    print_field_label("Platforms");
    print_field_string(platforms[0] ? platforms : "Not specified", FIELD_LEN, C_DEF, SD_NL);

    printf("\n Track   Type          Flags     Sectors  Sector size  Variants  Data bytes\n");
    uint32_t max_cylinder = image_info.maxcylinder;
    uint32_t max_head = image_info.maxhead;
    for (uint32_t cylinder = image_info.mincylinder; cylinder <= max_cylinder; cylinder++) {
        for (uint32_t head = image_info.minhead; head <= max_head; head++) {
            struct CapsTrackInfo track_info = {0};
            if (caps_api.lock_track(&track_info, image_id, cylinder, head, DI_LOCK_ALIGN | DI_LOCK_TYPE) != imgeOk) {
                printf(" T%02u.%u  unavailable\n", cylinder, head);
                continue;
            }

            char sector_size[16] = "-";
            if (track_info.sectorsize) snprintf(sector_size, sizeof(sector_size), "%u", track_info.sectorsize);
            printf(" %sT%02u.%u%s  %-12s %-9s %7u  %11s  %8u  %10u\n",
                   C_SEC, cylinder, head, C_RST,
                   ipf_track_type_name(track_info.type),
                   (track_info.type & CTIT_FLAG_FLAKEY) ? "flakey" : "-",
                   track_info.sectorcnt, sector_size, track_info.trackcnt, track_info.tracksize[0]);
            caps_api.unlock_track(image_id, cylinder, head);
        }
    }
    result = FN_OK;

cleanup:
    if (image_locked) caps_api.unlock_image(image_id);
    if (image_id >= 0) caps_api.remove_image(image_id);
    ipf_unload_caps_api(&caps_api);
    return result;
}

static ADF_File* ipf_read_internal(const char* ipf_path, bool show_progress) {
    ADF_File* adf = NULL;
    CapsApi   caps_api;
    SDWORD    image_id = -1;
    bool      image_locked = false;
    uint8_t*  image_data = NULL;
    bool      sectors_decoded[NUM_SECTORS] = {0};
    size_t    decoded_sectors = 0;

    if (!ipf_load_caps_api(&caps_api)) {
        goto cleanup;
    }

    image_id = caps_api.add_image();
    if (image_id < 0) {
        log_message(LOG_ERROR, "Unable to create an IPF image container.\n");
        goto cleanup;
    }

    if (caps_api.lock_image(image_id, (PCHAR)ipf_path) != imgeOk) {
        log_message(LOG_ERROR, "Unable to open IPF image %s.\n", ipf_path);
        goto cleanup;
    }
    image_locked = true;

    if (caps_api.load_image(image_id, 0) != imgeOk) {
        log_message(LOG_ERROR, "Unable to decode IPF image %s.\n", ipf_path);
        goto cleanup;
    }

    struct CapsImageInfo image_info = {0};
    if (caps_api.get_image_info(&image_info, image_id) != imgeOk) {
        log_message(LOG_ERROR, "Unable to read IPF image information.\n");
        goto cleanup;
    }

    if (image_info.type != ciitFDD || image_info.mincylinder > CYLINDERS - 1 || image_info.minhead > HEADS_PER_CYLINDER - 1) {
        log_message(LOG_ERROR, "IPF image is not a supported Amiga floppy disk.\n");
        goto cleanup;
    }

    if (show_verbose_messages) {
        printf("IPF geometry: cylinders %u-%u, heads %u-%u\n", image_info.mincylinder, image_info.maxcylinder, image_info.minhead, image_info.maxhead);
    }

    image_data = calloc(NUM_SECTORS, SECTOR_SIZE);
    if (!image_data) {
        log_message(LOG_ERROR, ERROR_MEMORY_ALLOCATION_FAILED);
        goto cleanup;
    }

    uint32_t max_cylinder = __min(image_info.maxcylinder, CYLINDERS - 1);
    uint32_t max_head = __min(image_info.maxhead, HEADS_PER_CYLINDER - 1);
    for (uint32_t cylinder = image_info.mincylinder; cylinder <= max_cylinder; ++cylinder) {
        for (uint32_t head = image_info.minhead; head <= max_head; ++head) {
            struct CapsTrackInfo track_info = {0};
            uint32_t             track_number = cylinder * HEADS_PER_CYLINDER + head;
            if (caps_api.lock_track(&track_info, image_id, cylinder, head, DI_LOCK_ALIGN) != imgeOk) {
                if (show_progress) {
                    print_sector(track_number * SECTORS_PER_TRACK, track_number, PRINT_MODE_TRACKS, "unavailable\n");
                    log_message(LOG_WARNING, "IPF track %02u.%u could not be read by CAPSImg.\n", cylinder, head);
                } else if (show_verbose_messages) {
                    log_message(LOG_WARNING, "Unable to decode IPF track %u.%u.\n", cylinder, head);
                }
                continue;
            }

            size_t track_sectors = mfm_decode_amiga_track(
                track_info.trackdata[0],
                track_info.tracksize[0],
                cylinder,
                head,
                image_data,
                NUM_SECTORS,
                sectors_decoded);
            decoded_sectors += track_sectors;
            if (show_progress) {
                print_sector(track_number * SECTORS_PER_TRACK, track_number, PRINT_MODE_TRACKS,
                             "%zu/%u standard Amiga MFM sectors\n", track_sectors, SECTORS_PER_TRACK);
                if (track_sectors != SECTORS_PER_TRACK) {
                    log_message(LOG_WARNING, "IPF track %02u.%u decoded %zu of %u standard Amiga MFM sectors; it may contain protection or nonstandard data.\n", cylinder, head, track_sectors, SECTORS_PER_TRACK);
                }
            } else if (show_verbose_messages) {
                printf("IPF track %u.%u: %zu sector(s) decoded\n", cylinder, head, track_sectors);
            }
            caps_api.unlock_track(image_id, cylinder, head);
        }
    }

    if (decoded_sectors != NUM_SECTORS) {
        log_message(LOG_ERROR, "IPF image does not contain a complete standard Amiga MFM disk (%zu of %u sectors decoded).\n", decoded_sectors, NUM_SECTORS);
        goto cleanup;
    }

    if (show_progress) {
        printf("IPF conversion summary: all %u tracks decoded as %u standard Amiga MFM sectors.\n",
               CYLINDERS * HEADS_PER_CYLINDER, NUM_SECTORS);
    }

    adf = adf_create_from_buffer(mem_buffer_borrow(image_data, NUM_SECTORS * SECTOR_SIZE), (char*)ipf_path);
    if (adf) {
        adf->is_converted = true;
    }

cleanup:
    free(image_data);
    if (image_locked) {
        caps_api.unlock_image(image_id);
    }
    if (image_id >= 0) {
        caps_api.remove_image(image_id);
    }
    ipf_unload_caps_api(&caps_api);

    return adf;
}

ADF_File* ipf_read(const char* ipf_path) {
    return ipf_read_internal(ipf_path, false);
}

ADF_File* ipf_read_with_progress(const char* ipf_path) {
    return ipf_read_internal(ipf_path, true);
}

static ADF_File* ipf_read_buffer_internal(mem_buffer_t ipf_data, const char* display_name, bool show_progress) {
    char      temporary_directory[MAX_PATH];
    char      temporary_file[MAX_PATH];
    char      temporary_ipf_file[MAX_PATH];
    FILE*     file;
    size_t    bytes_written;
    int       close_result;
    ADF_File* adf;
    DWORD     directory_length;

    if (!ipf_data.data || ipf_data.size == 0) return NULL;

    directory_length = GetTempPathA(sizeof(temporary_directory), temporary_directory);
    if (directory_length == 0 || directory_length >= sizeof(temporary_directory) ||
        GetTempFileNameA(temporary_directory, "as", 0, temporary_file) == 0) {
        log_message(LOG_ERROR, "Unable to create a temporary IPF file for %s.\n", display_name ? display_name : "IPF data");
        return NULL;
    }

    if (snprintf(temporary_ipf_file, sizeof(temporary_ipf_file), "%s.ipf", temporary_file) < 0 ||
        strlen(temporary_ipf_file) >= sizeof(temporary_ipf_file) ||
        !MoveFileExA(temporary_file, temporary_ipf_file, MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileA(temporary_file);
        log_message(LOG_ERROR, "Unable to create a temporary IPF file for %s.\n", display_name ? display_name : "IPF data");
        return NULL;
    }

    file = fopen(temporary_ipf_file, "wb");
    if (!file) {
        DeleteFileA(temporary_ipf_file);
        log_message(LOG_ERROR, "Unable to write temporary IPF data for %s.\n", display_name ? display_name : "IPF data");
        return NULL;
    }

    bytes_written = fwrite(ipf_data.data, 1, ipf_data.size, file);
    close_result = fclose(file);
    if (bytes_written != ipf_data.size || close_result != 0) {
        DeleteFileA(temporary_ipf_file);
        log_message(LOG_ERROR, "Unable to write temporary IPF data for %s.\n", display_name ? display_name : "IPF data");
        return NULL;
    }

    adf = ipf_read_internal(temporary_ipf_file, show_progress);
    DeleteFileA(temporary_ipf_file);
    return adf;
}

ADF_File* ipf_read_buffer(mem_buffer_t ipf_data, const char* display_name) {
    return ipf_read_buffer_internal(ipf_data, display_name, false);
}

ADF_File* ipf_read_buffer_with_progress(mem_buffer_t ipf_data, const char* display_name) {
    return ipf_read_buffer_internal(ipf_data, display_name, true);
}