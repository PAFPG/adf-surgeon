#include <stdio.h>
#include <string.h>
#ifdef __linux__
#include <fcntl.h>
#include <unistd.h>
#else
#include <io.h>
#include <windows.h>
#endif

#include "../utils/adf_operations.h"
#include "../utils/constants.h"
#include "../utils/globals.h"
#include "../utils/import_file.h"
#include "../utils/logs.h"
#include "../utils/utils-file.h"
#include "command.h"

#define CMD_MAKE_ADF "make-adf"
#define CMD_MAKE_ADF_PARAMS "<adf> --from-dir=<directory> [--fs=ofs|ffs] [--bootable]"
#define CMD_MAKE_ADF_PARAMS_VALUES                                    \
    "  <adf>       = output ADF path (defaults to <directory>.adf)\n" \
    "  --from-dir  = local directory to import recursively\n"         \
    "  --fs        = filesystem: ofs (default) or ffs\n"              \
    "  --bootable  = create a minimal bootable bootblock\n"
#define CMD_MAKE_ADF_DESC "Create a formatted ADF from a local directory tree"
#define CMD_MAKE_ADF_EXAMPLE                                                                           \
    "  image create disk.adf --from-dir=games --fs=ffs - create an FFS ADF from the games directory\n" \
    "  image create work.adf --from-dir=work --bootable - create work.adf as an OFS image"

typedef struct
{
    size_t directories;
    size_t files;
    size_t required_sectors;
} ImportPlan;

#ifndef __linux__
static bool add_required_sectors(ImportPlan* plan, size_t sectors) {
    if (sectors > SIZE_MAX - plan->required_sectors) {
        return false;
    }
    plan->required_sectors += sectors;
    return true;
}

static int plan_directory_tree(const char* directory, size_t data_block_size, ImportPlan* plan) {
    char               search_path[MAX_PATH_LENGTH];
    struct _finddata_t item;

    if (!join_path(search_path, sizeof(search_path), directory, "*", '\\')) {
        return FN_FAIL;
    }

    intptr_t handle = _findfirst(search_path, &item);
    if (handle == -1L) {
        log_message(LOG_ERROR, "Unable to enumerate directory: %s\n", directory);
        return FN_FAIL;
    }

    int result = FN_OK;
    do {
        if (strcmp(item.name, ".") == 0 || strcmp(item.name, "..") == 0) {
            continue;
        }
        if (strlen(item.name) > MAX_NAME_LENGTH) {
            log_message(LOG_ERROR, "Path component exceeds %d characters: %s\n", MAX_NAME_LENGTH, item.name);
            result = FN_FAIL;
            break;
        }

        char item_path[MAX_PATH_LENGTH];
        if (!join_path(item_path, sizeof(item_path), directory, item.name, '\\')) {
            log_message(LOG_ERROR, "Local path is too long: %s\\%s\n", directory, item.name);
            result = FN_FAIL;
            break;
        }

        DWORD attributes = GetFileAttributesA(item_path);
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
            log_message(LOG_ERROR, "Cannot import a reparse point or inaccessible entry: %s\n", item_path);
            result = FN_FAIL;
            break;
        }
        if (item.attrib & _A_SUBDIR) {
            if (!add_required_sectors(plan, 1)) {
                result = FN_FAIL;
                break;
            }
            plan->directories++;
            if (plan_directory_tree(item_path, data_block_size, plan) != FN_OK) {
                result = FN_FAIL;
                break;
            }
            continue;
        }

        LocalFileMetadata metadata;
        if (!get_local_file_metadata(item_path, &metadata)) {
            log_message(LOG_ERROR, "Unable to read metadata for: %s\n", item_path);
            result = FN_FAIL;
            break;
        }

        uint64_t file_size = get_file_size(item_path);
        if (file_size > SIZE_MAX || file_size > SIZE_MAX - (data_block_size - 1)) {
            log_message(LOG_ERROR, "File is too large to import: %s\n", item_path);
            result = FN_FAIL;
            break;
        }

        size_t data_blocks = ((size_t)file_size + data_block_size - 1) / data_block_size;
        size_t extension_blocks = data_blocks > HASH_TABLE_SIZE ? (data_blocks - 1) / HASH_TABLE_SIZE : 0;
        if (data_blocks > SIZE_MAX - extension_blocks - 1 ||
            !add_required_sectors(plan, 1 + data_blocks + extension_blocks)) {
            log_message(LOG_ERROR, "Import plan is too large.\n");
            result = FN_FAIL;
            break;
        }
        plan->files++;
    } while (_findnext(handle, &item) == 0);

    _findclose(handle);
    return result;
}

static int import_directory_tree(ADF_File* adf, const char* directory, const char* amiga_directory) {
    char               search_path[MAX_PATH_LENGTH];
    struct _finddata_t item;

    if (!join_path(search_path, sizeof(search_path), directory, "*", '\\')) {
        return FN_FAIL;
    }

    intptr_t handle = _findfirst(search_path, &item);
    if (handle == -1L) {
        log_message(LOG_ERROR, "Unable to enumerate directory: %s\n", directory);
        return FN_FAIL;
    }

    uint32_t parent = amiga_directory[0] == '\0'
                          ? adf->rootblock_sector
                          : adf_find_file_or_dir_header_block(adf, (char*)amiga_directory);
    if (adf_categorize_sector(adf, parent) != SECTOR_IS_ROOTBLOCK &&
        adf_categorize_sector(adf, parent) != SECTOR_IS_DIR_HEADER) {
        _findclose(handle);
        return FN_FAIL;
    }

    int result = FN_OK;
    do {
        if (strcmp(item.name, ".") == 0 || strcmp(item.name, "..") == 0) {
            continue;
        }

        char item_path[MAX_PATH_LENGTH];
        char amiga_path[MAX_PATH_LENGTH];
        if (!join_path(item_path, sizeof(item_path), directory, item.name, '\\')) {
            result = FN_FAIL;
            break;
        }
        if (amiga_directory[0]) {
            if (!join_path(amiga_path, sizeof(amiga_path), amiga_directory, item.name, '/')) {
                result = FN_FAIL;
                break;
            }
        } else {
            snprintf(amiga_path, sizeof(amiga_path), "%s", item.name);
        }

        DWORD attributes = GetFileAttributesA(item_path);
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
            result = FN_FAIL;
            break;
        }
        if (item.attrib & _A_SUBDIR) {
            if (adf_mkdir(adf, amiga_path, -1) != FN_OK ||
                import_directory_tree(adf, item_path, amiga_path) != FN_OK) {
                result = FN_FAIL;
                break;
            }
            continue;
        }

        if (import_file_to_adf(adf, item_path, amiga_path, parent) != FN_OK) {
            log_message(LOG_ERROR, "Unable to import: %s\n", item_path);
            result = FN_FAIL;
        }
        if (result != FN_OK) {
            break;
        }
    } while (_findnext(handle, &item) == 0);

    _findclose(handle);
    return result;
}

#endif

static int execute(int params_count, char* params[]) {
#ifdef __linux__
    int source_fd = -1;
#endif
    int               errorlevel = ERRORLEVEL_OK;
    ADF_File*         adf = NULL;
    char              source_directory[MAX_PATH_LENGTH];
    char              label[MAX_NAME_LENGTH + 1];
    char              output_adf[MAX_PATH_LENGTH];
    LocalFileMetadata directory_metadata;
    ImportPlan        plan = {0};

    char*   fs_string = NULL;
    uint8_t filesystem = 0x00;
    bool    bootable = check_param(&params_count, params, "--bootable");

    if (parse_string_argument(params, &params_count, "--fs", &fs_string)) {
        if (strcmp(fs_string, "ofs") == 0) {
            filesystem = 0x00;
        } else if (strcmp(fs_string, "ffs") == 0) {
            filesystem = 0x01;
        } else {
            log_message(LOG_ERROR, "Unknown filesystem: %s\n", fs_string);
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
    }
#ifdef __linux__
    if (out || params_count > 4 || (params_count > 3 && params[3][0] == '-')) {
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
#else
    remove_dashed_arguments(&params_count, params);
#endif

    errorlevel = validate_param_count_full(params_count, 3, CMD_MAKE_ADF, CMD_MAKE_ADF_PARAMS, CMD_MAKE_ADF_PARAMS_VALUES, CMD_MAKE_ADF_DESC, CMD_MAKE_ADF_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

#ifdef __linux__
    size_t source_length = strlen(params[2]);
    if (!source_length || source_length >= sizeof(source_directory)) {
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    memcpy(source_directory, params[2], source_length + 1);
    while (source_length > 1 && source_directory[source_length - 1] == '/') source_directory[--source_length] = '\0';
    source_fd = open(source_directory, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (source_fd < 0 || !get_fd_metadata(source_fd, &directory_metadata)) {
        log_message(LOG_ERROR, "Unable to read source directory: %s\n", source_directory);
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }
    // Resolve the opened directory, not its pathname (which can change during traversal).
    char fd_path[64];
    snprintf(fd_path, sizeof(fd_path), "/proc/self/fd/%d", source_fd);
    ssize_t resolved_length = readlink(fd_path, source_directory, sizeof(source_directory));
    if (resolved_length <= 0 || (size_t)resolved_length >= sizeof(source_directory)) {
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }
    source_directory[resolved_length] = '\0';
#else
    DWORD resolved_length = GetFullPathNameA(params[2], sizeof(source_directory), source_directory, NULL);
    if (resolved_length == 0 || resolved_length >= sizeof(source_directory)) {
        log_message(LOG_ERROR, "Unable to resolve source directory: %s\n", params[2]);
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }
    size_t source_length = strlen(source_directory);
    while (source_length > 3 && (source_directory[source_length - 1] == '\\' || source_directory[source_length - 1] == '/')) {
        source_directory[--source_length] = '\0';
    }
    DWORD source_attributes = GetFileAttributesA(source_directory);
    if (source_attributes == INVALID_FILE_ATTRIBUTES || (source_attributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
        !(source_attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        log_message(LOG_ERROR, "Source is not a directory: %s\n", source_directory);
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

#endif
    const char* directory_name = get_last_path_component(source_directory);
    if (!directory_name || directory_name[0] == '\0' || strlen(directory_name) > MAX_NAME_LENGTH) {
        log_message(LOG_ERROR, "Directory name must contain at most %d characters.\n", MAX_NAME_LENGTH);
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    snprintf(label, sizeof(label), "%s", directory_name);

    if (params_count > 3) {
        if (strlen(params[3]) >= sizeof(output_adf)) { errorlevel = ERRORLEVEL_BAD_PARAMS; goto cleanup; }
        snprintf(output_adf, sizeof(output_adf), "%s", params[3]);
    } else {
        snprintf(output_adf, sizeof(output_adf), "%s.adf", label);
    }

#ifdef __linux__
    if (!is_raw_adf_path(output_adf)) { errorlevel = ERRORLEVEL_BAD_PARAMS; goto cleanup; }
#else
    if (!get_local_file_metadata(source_directory, &directory_metadata)) {
        log_message(LOG_ERROR, "Unable to read metadata for source directory: %s\n", source_directory);
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }

    if (plan_directory_tree(source_directory, filesystem ? SECTOR_SIZE : OFS_DATA_SIZE, &plan) != FN_OK) {
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }

#endif
    adf = adf_create(output_adf, false);
    errorlevel = validate_adf(adf, output_adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    adf->filesize = adf->num_sectors * SECTOR_SIZE;
    adf->is_ffs = filesystem != 0;
    adf->is_nodos = false;
    adf->rootblock_sector = ROOT_BLOCK_SECTOR;

    if (adf_format(adf, filesystem, bootable) != FN_OK ||
        adf_set_root_metadata(adf, label, &directory_metadata.modification_time) != FN_OK) {
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }

#ifdef __linux__
    int imported = import_directory_fd(adf, source_fd, "", adf->rootblock_sector, &plan.directories, &plan.files);
    source_fd = -1;
    if (imported != FN_OK) {
        log_message(LOG_ERROR, "Unable to import directory: %s\n", source_directory);
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }
#else
    int free_sectors = adf_get_bam_sectors_sum_by_type(adf, false);
    if (plan.required_sectors > (size_t)free_sectors) {
        log_message(LOG_ERROR, "Directory requires %zu sectors, but only %d are available.\n", plan.required_sectors, free_sectors);
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }

    if (import_directory_tree(adf, source_directory, "") != FN_OK) {
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }

#endif
    if (!test_run && adf_write_extracted_image(adf) != FN_OK) {
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }

    if (show_messages) {
        printf("Created %s (%s, %zu directories, %zu files).\n", output_adf, filesystem ? "FFS" : "OFS", plan.directories, plan.files);
    }

cleanup:
#ifdef __linux__
    if (source_fd >= 0) close(source_fd);
#endif
    if (adf) adf_free(adf);
    if (fs_string) free(fs_string);
    return errorlevel;
}

static bool make_adf_group_match(int params_count, char* params[]) {
    for (int i = 3; i < params_count; ++i) {
        if (strcmp(params[i], "--from-dir") == 0 || strncmp(params[i], "--from-dir=", 11) == 0) {
            return true;
        }
    }
    return false;
}

static int make_adf_group_normalize(int* params_count, char* params[]) {
    char* source_directory = NULL;
    if (!parse_string_argument(params, params_count, "--from-dir", &source_directory) ||
        !source_directory || source_directory[0] == '\0') {
        if (source_directory) free(source_directory);
        return ERRORLEVEL_BAD_PARAMS;
    }

    if (*params_count < 2) {
        free(source_directory);
        return ERRORLEVEL_BAD_PARAMS;
    }

    for (int i = *params_count; i > 2; --i) {
        params[i] = params[i - 1];
    }
    params[2] = source_directory;
    ++(*params_count);
    params[*params_count] = NULL;
    return ERRORLEVEL_OK;
}

DEFINE_COMMAND_NOADF_GROUP_OPERATION_MATCH_NORMALIZE(make_adf, MAKE_ADF, "image", "create",
                                                     make_adf_group_match, make_adf_group_normalize);