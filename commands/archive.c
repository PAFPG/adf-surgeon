#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include "../archives/7z.h"
#endif
#include "command.h"
#include "../utils/adf_operations.h"
#include "../utils/ipf.h"
#include "../utils/utils.h"
#include "../utils/utils-file.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/color.h"
#include "../archives/dms/dms.h"
#include "../archives/archive_adapter.h"
#include "../archives/archive_listing.h"
#include "../utils/dir_traversal.h"
#include "../entities/vector.h"
#include "../utils/print.h"

#define CMD_ARCHIVE "archive"
#define CMD_ARCHIVE_DESC "Show, list, or extract supported archive contents"
#ifdef __linux__
#define CMD_ARCHIVE_PARAMS "<show|list|extract> <archive> [member] [--out=<new-file>]"
#define CMD_ARCHIVE_PARAMS_VALUES \
    "  show/list = inspect one ADF, Extended ADF, DMS, LZX or PowerPacker file\n" \
    "  extract = write an image or a single archive member to an explicitly new file\n" \
    "  member = exact LZX member path (required for multi-member archives)\n" \
    "  IPF and 7z-backed formats (including LHA) are unavailable on Linux\n"
#define CMD_ARCHIVE_EXAMPLE "  archive extract disk.dms --out=recovered.adf"
#else
#define CMD_ARCHIVE_PARAMS "<show|list|extract> <archive>"
#define CMD_ARCHIVE_PARAMS_VALUES                                                 \
    "  show = display archive information or its entries\n"                       \
    "  list = list archive entries\n"                                             \
    "  extract = convert a DMS or IPF image to ADF, or extract archive entries\n" \
    "  archive = path to a supported archive or disk image; formats from 7z.dll and optional plugins are accepted\n"
#define CMD_ARCHIVE_EXAMPLE                                    \
    "  " CMD_ARCHIVE                                           \
    " show disk.dms     - show DMS file details\n"             \
    "  " CMD_ARCHIVE                                           \
    " extract disk.dms  - convert disk.dms file to disk.adf\n" \
    "  " CMD_ARCHIVE                                           \
    " extract disk.ipf  - convert disk.ipf file to disk.adf\n" \
    "  " CMD_ARCHIVE " list file.pp      - list contents of PowerPacker archive"
#endif

static bool archive_member_path_is_safe(const char* path) {
    const char* segment = path;

    if (!path || !path[0] || path[0] == '\\' || path[0] == '/' ||
        (path[1] == ':' && ((path[0] >= 'A' && path[0] <= 'Z') ||
                            (path[0] >= 'a' && path[0] <= 'z')))) {
        return false;
    }

    while (*segment) {
        const char* end = segment;
        while (*end && *end != '\\' && *end != '/') end++;
        if ((size_t)(end - segment) == 2 && segment[0] == '.' && segment[1] == '.') return false;
#ifdef __linux__
        if (segment == end || (end - segment == 1 && *segment == '.') || (*end && !end[1])) return false;
        for (const char* c = segment; c != end; ++c) {
            if ((unsigned char)*c < 32 || *c == 127 || *c == ':') return false;
        }
#endif
        if (!*end) break;
        segment = end + 1;
    }
    return true;
}

#ifndef __linux__
static const char* archive_path_extension(const char* path) {
    const char* last_separator = strrchr(path, '\\');
    const char* slash = strrchr(path, '/');
    const char* last_dot = strrchr(path, '.');

    if (slash && (!last_separator || slash > last_separator)) last_separator = slash;
    return last_dot && last_dot > last_separator ? last_dot : NULL;
}

static bool archive_path_has_extension(const char* path, const char* extension) {
    const char* path_extension = archive_path_extension(path);
    return path_extension && _stricmp(path_extension, extension) == 0;
}

static void print_archive_usage(const char* program) {
    print_command_usage_full(program, CMD_ARCHIVE, CMD_ARCHIVE_PARAMS,
                             CMD_ARCHIVE_PARAMS_VALUES, CMD_ARCHIVE_DESC,
                             CMD_ARCHIVE_EXAMPLE);
    fprintf(stderr, "\nSupported archives/containers:\n");
    fprintf(stderr, "  Native: .adf, .eadf, .dms, .ipf, .lzx, .pp\n");
    fprintf(stderr, "  Archives: .7z, .arj, .lha, .lzh, .rar, .r00, .tar, .zip\n");
    fprintf(stderr, "  Compressed ADF/archive: .adz, .gz, .gzip, .tgz\n");
    fprintf(stderr, "  Optical images: .bin, .ccd, .cdi, .cso, .img, .iso, .isz, .mdf, .nrg, .udf\n");
    fprintf(stderr, "  Add extensions explicitly with --archive-exts=<list>\n");
}

static void archive_default_output_path(const char* archive_file_name,
                                        const char* adapter_name,
                                        char*       output_path) {
    if (archive_path_has_extension(archive_file_name, ".adz")) {
        replace_file_extension(archive_file_name, ".adf", output_path);
    } else if (adapter_name && strcmp(adapter_name, "pp") == 0) {
        if (archive_path_has_extension(archive_file_name, ".pp")) {
            replace_file_extension(archive_file_name, "", output_path);
        } else if (!archive_path_extension(archive_file_name)) {
            replace_file_extension(archive_file_name, ".extracted", output_path);
        } else {
            replace_file_extension(archive_file_name, "_extracted", output_path);
        }
    } else {
        replace_file_extension(archive_file_name, "", output_path);
        strncat(output_path, "_extracted", MAX_PATH_LENGTH - strlen(output_path) - 1);
    }
}

static void archive_default_image_output_path(const char* archive_file_name,
                                              char*       output_path) {
    if (archive_path_has_extension(archive_file_name, ".adf") ||
        archive_path_has_extension(archive_file_name, ".eadf")) {
        replace_file_extension(archive_file_name, "", output_path);
        strncat(output_path, "_extracted.adf", MAX_PATH_LENGTH - strlen(output_path) - 1);
    } else {
        replace_file_extension(archive_file_name, ".adf", output_path);
    }
}

static bool archive_output_is_input_file(const char* input_path, const char* output_path) {
    char  input_full_path[MAX_PATH_LENGTH];
    char  output_full_path[MAX_PATH_LENGTH];
    DWORD input_length;
    DWORD output_length;

    if (!input_path || !output_path) return false;

    input_length = GetFullPathNameA(input_path, sizeof(input_full_path), input_full_path, NULL);
    output_length = GetFullPathNameA(output_path, sizeof(output_full_path), output_full_path, NULL);
    if (input_length == 0 || input_length >= sizeof(input_full_path) ||
        output_length == 0 || output_length >= sizeof(output_full_path)) {
        return _stricmp(input_path, output_path) == 0;
    }
    return _stricmp(input_full_path, output_full_path) == 0;
}

static void archive_warn_lossy_adf_conversion(const char* format_name) {
    log_message(LOG_WARNING,
                "Converting %s to ADF is lossy: copy protection and other nonstandard disk data are discarded as not supported by ADF format. "
                "The output is provided only for data access and may not boot or run.\n",
                format_name);
}

static int archive_extract_lzx_entries(VfsNode* node, const VfsEntryList* entries,
                                       const char* archive_file_name) {
    char        default_root[MAX_PATH_LENGTH] = {0};
    const char* output_root = out;
    bool        single_output = entries->size == 1;

    if (!output_root) {
        replace_file_extension(archive_file_name, "", default_root);
        strncat(default_root, "_extracted", sizeof(default_root) - strlen(default_root) - 1);
        output_root = default_root;
    }

    for (size_t index = 0; index < entries->size; index++) {
        const VfsEntry* entry = &entries->array[index];
        char            output_path[MAX_PATH_LENGTH] = {0};
        mem_buffer_t    extracted;

        if (!archive_member_path_is_safe(entry->path)) {
            fprintf(stderr, "Unsafe LZX member path: %s\n", entry->path);
            return ERRORLEVEL_EXTRACT_ERROR;
        }
        if (single_output) {
            strncpy(output_path, output_root, sizeof(output_path) - 1);
        } else {
            snprintf(output_path, sizeof(output_path), "%s\\%s", output_root, entry->path);
            for (char* character = output_path; *character; character++) {
                if (*character == '/') *character = '\\';
            }
        }

        extracted = vfs_read_entry(node, entry);
        if (!extracted.data && entry->size != 0) {
            fprintf(stderr, "Error reading archive entry: %s\n", entry->path);
            return ERRORLEVEL_EXTRACT_ERROR;
        }
        if (write_data_to_file(output_path, extracted) != FN_OK) {
            mem_buffer_free(&extracted);
            return ERRORLEVEL_EXTRACT_ERROR;
        }
        printf("Successfully extracted archive entry to %s (%zu bytes)\n",
               output_path, extracted.size);
        mem_buffer_free(&extracted);
    }
    return ERRORLEVEL_OK;
}

#endif

static int archive_list_entries(VfsNode* node) {
    VfsEntryList entries = {0};
    int          result = FN_OK;

    vfs_entry_list_init(&entries);
    if (vfs_list(node, &entries) != FN_OK) {
        result = FN_FAIL;
        goto cleanup;
    }
    if (entries.size == 0) {
        printf("Archive is empty.\n");
        goto cleanup;
    }
    archive_print_entry_table(&entries);

cleanup:
    vfs_entry_list_free(&entries);
    return result;
}

#ifdef __linux__
static int extract_member(VfsNode* node, const char* member) {
    VfsEntryList entries = {0};
    const VfsEntry* selected = NULL;
    int result = ERRORLEVEL_EXTRACT_ERROR;
    if (vfs_list(node, &entries) != FN_OK) goto done;
    for (size_t i = 0; i < entries.size; ++i) {
        const VfsEntry* entry = &entries.array[i];
        if (entry->kind != VFS_ENTRY_FILE || (member && strcmp(member, entry->path))) continue;
        if (selected) {
            fprintf(stderr, "Specify a unique member path from archive list.\n");
            goto done;
        }
        selected = entry;
    }
    if (!selected) {
        fprintf(stderr, "No matching archive member.\n");
        goto done;
    }
    if (!archive_member_path_is_safe(selected->path)) {
        fprintf(stderr, "Unsafe archive member path.\n");
        goto done;
    }
    mem_buffer_t payload = vfs_read_entry(node, selected);
    if (payload.data && payload.size == selected->size &&
        (test_run || write_data_to_file(out, payload) == FN_OK)) result = ERRORLEVEL_OK;
    mem_buffer_free(&payload);
done:
    vfs_entry_list_free(&entries);
    return result;
}

static int execute(int argc, char* argv[]) {
    bool extract = argc >= 3 && !strcmp(argv[2], "extract");
    bool show = argc >= 3 && !strcmp(argv[2], "show");
    if (argc < 4 || argc > (extract ? 5 : 4) || (!extract && !show && strcmp(argv[2], "list")) ||
        (extract ? (!out || !*out) : out != NULL) || recursive) {
        print_command_usage_full(argv[0], CMD_ARCHIVE, CMD_ARCHIVE_PARAMS, CMD_ARCHIVE_PARAMS_VALUES,
                                 CMD_ARCHIVE_DESC, CMD_ARCHIVE_EXAMPLE);
        return ERRORLEVEL_BAD_PARAMS;
    }
    const char* path = argv[3];
    if (is_file_or_directory(path) != IS_PATH_FILE) {
        fprintf(stderr, "Expected one regular archive file: %s\n", path);
        return ERRORLEVEL_READ_ERROR;
    }
    mem_buffer_t input = file_read_binary(path);
    VfsNode* node = NULL;
    int result = ERRORLEVEL_READ_ERROR;
    if (!input.data) {
        fprintf(stderr, "Cannot read archive: %s\n", path);
        goto done;
    }
    archive_adapters_init();
    const ArchiveAdapter* adapter = vfs_probe(input, path);
    if (!adapter) {
        fprintf(stderr, "Unsupported archive format: %s (Linux supports ADF, Extended ADF, DMS, LZX and PowerPacker; not IPF or 7z-backed formats such as LHA).\n", path);
        goto done;
    }
    if (show && !strcmp(adapter->name, "dms")) {
        if (infoDMS(&input, CMD_VIEWFULL, 0, 0) == NO_PROBLEM) result = ERRORLEVEL_OK;
    } else if ((node = vfs_open_with(adapter, input, path)) != NULL) {
        if (!extract) {
            int status = show && adapter->info ? vfs_info(node) : archive_list_entries(node);
            if (status == FN_OK) result = ERRORLEVEL_OK;
        } else {
            ADF_File* image = vfs_node_as_adf(node);
            result = ERRORLEVEL_EXTRACT_ERROR;
            if (!image) result = extract_member(node, argc == 5 ? argv[4] : NULL);
            else if (argc == 5 || !is_raw_adf_path(out)) {
                fprintf(stderr, "Image extraction requires --out=<new.adf> and no member.\n");
            } else {
                if (image->is_extended) fprintf(stderr, "Extended ADF conversion discards nonstandard track data.\n");
                if (test_run || write_data_to_file(out, mem_buffer_borrow(image->data, image->filesize)) == FN_OK)
                    result = ERRORLEVEL_OK;
            }
        }
    }
    if (result != ERRORLEVEL_OK) fprintf(stderr, "Cannot %s %s archive: %s\n", argv[2], adapter->format_name, path);
done:
    vfs_close(node);
    mem_buffer_free(&input);
    return result;
}
#else
static int execute(int params_count, char* params[]) {
    int errorlevel = EXIT_SUCCESS;

    char*           archive_file_name = NULL;
    mem_buffer_t    archive_buffer = mem_buffer_init();
    ADF_File*       adf = NULL;
    string_vector_t allowed_extensions = {0};

    archive_adapters_init();
    remove_dashed_arguments(&params_count, params);

    // validate params count
    if (params_count < 4) {
        print_archive_usage(params[0]);
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    char* subcommand = params[2];

    initialize_allowed_archive_extensions(&allowed_extensions);
    if (!is_extension_denied(".adf")) string_vector_push(&allowed_extensions, ".adf");
    if (!is_extension_denied(".eadf")) string_vector_push(&allowed_extensions, ".eadf");
    size_t total_items = get_files_count(params[3], &allowed_extensions);

    FileIterator iter;
    char         filePath[_MAX_PATH], fileName[_MAX_PATH];
    if (init_iterator(&iter, params[3], recursive, &allowed_extensions)) {
        while (get_next_file(&iter, filePath, fileName)) {
            archive_file_name = filePath;
            if (total_items > 1 && show_messages) {
                print_disk_header(archive_file_name);
            }

            archive_buffer = file_read_binary(archive_file_name);
            if (!archive_buffer.data) {
                fprintf(stderr, "Error reading file: %s\n", archive_file_name);
                errorlevel = ERRORLEVEL_READ_ERROR;
                goto file_cleanup;
            }

            if (strcmp(subcommand, "show") == 0) {
                const ArchiveAdapter* adapter = vfs_probe(archive_buffer, archive_file_name);
                if (adapter && strcmp(adapter->name, "ipf") == 0) {
                    if (ipf_show_info(archive_file_name) != FN_OK) {
                        errorlevel = ERRORLEVEL_READ_ERROR;
                    }
                } else {
                    uint16_t result = infoDMS(&archive_buffer, CMD_VIEWFULL, 0, 0);
                    if (result != NO_PROBLEM) {
                        VfsNode* node = vfs_open(archive_buffer, archive_file_name);
                        if (!node) {
                            fprintf(stderr, "Error opening archive: %s\n", archive_file_name);
                            goto file_cleanup;
                        }

                        if (strcmp(node->adapter->name, "lzx") == 0) {
                            if (vfs_info(node) != FN_OK) {
                                fprintf(stderr, "Error reading archive information\n");
                            }
                        } else {
                            if (archive_list_entries(node) != FN_OK) {
                                fprintf(stderr, "Error listing archive contents\n");
                            }
                        }
                        vfs_close(node);
                    }
                }
            } else if (strcmp(subcommand, "list") == 0) {
                VfsNode* node = vfs_open(archive_buffer, archive_file_name);
                if (!node) {
                    fprintf(stderr, "Error opening archive: %s\n", archive_file_name);
                    goto file_cleanup;
                }

                if (archive_list_entries(node) != FN_OK) {
                    fprintf(stderr, "Error listing archive contents\n");
                }
                vfs_close(node);
            } else if (strcmp(subcommand, "extract") == 0) {
                /* Check if it's a DMS archive */
                char        adf_full_path[MAX_PATH_LENGTH] = {0};
                const char* output_path = out ? out : adf_full_path;
                archive_default_image_output_path(archive_file_name, adf_full_path);
                if (archive_output_is_input_file(archive_file_name, output_path)) {
                    fprintf(stderr, "Refusing to overwrite archive input: %s\n", archive_file_name);
                    errorlevel = ERRORLEVEL_EXTRACT_ERROR;
                    goto file_cleanup;
                }
                adf = adf_create_shell(adf_full_path);
                errorlevel = validate_adf(adf, adf_full_path);
                if (errorlevel != ERRORLEVEL_OK) goto file_cleanup;

                mem_buffer_t dms_data = mem_buffer_init();
                uint16_t     dms_result = extractDMS(&archive_buffer, &dms_data);
                if (dms_result == NO_PROBLEM) {
                    /* DMS extraction succeeded */
                    adf->data = dms_data.data;
                    adf->filesize = dms_data.size;
                    dms_data = mem_buffer_init();
                    if (adf_write_extracted_image(adf) == FN_OK) {
                        printf("Successfully extracted DMS archive to %s\n", output_path);
                    } else {
                        errorlevel = ERRORLEVEL_EXTRACT_ERROR;
                    }
                } else {
                    mem_buffer_free(&dms_data);
                    /* Not DMS, decode IPF with progress or try other formats via VFS. */
                    adf_free(adf);
                    adf = NULL;
                    const ArchiveAdapter* adapter = vfs_probe(archive_buffer, archive_file_name);
                    if (adapter && strcmp(adapter->name, "ipf") == 0) {
                        adf = ipf_read_buffer_with_progress(archive_buffer, archive_file_name);
                        if (!adf) {
                            errorlevel = ERRORLEVEL_EXTRACT_ERROR;
                        } else {
                            ADF_File output_adf = *adf;
                            output_adf.filename = adf_full_path;
                            archive_warn_lossy_adf_conversion("IPF");
                            if (adf_write_extracted_image(&output_adf) == FN_OK) {
                                printf("Successfully extracted IPF image to %s\n", out ? out : adf_full_path);
                            } else {
                                errorlevel = ERRORLEVEL_EXTRACT_ERROR;
                            }
                        }
                    } else {
                        VfsNode* node = vfs_open(archive_buffer, archive_file_name);
                        if (!node) {
                            fprintf(stderr, "Error opening archive: %s\n", archive_file_name);
                            goto file_cleanup;
                        }

                        VfsEntryList entries = {0};
                        vfs_entry_list_init(&entries);
                        ADF_File* converted_adf = vfs_node_as_adf(node);
                        if (converted_adf) {
                            ADF_File output_adf = *converted_adf;
                            output_adf.filename = adf_full_path;
                            if (converted_adf->is_extended) {
                                archive_warn_lossy_adf_conversion("Extended ADF");
                            }
                            if (adf_write_extracted_image(&output_adf) == FN_OK) {
                                printf("Successfully extracted %s image to %s\n",
                                       converted_adf->is_extended ? "Extended ADF" : "ADF",
                                       out ? out : adf_full_path);
                            } else {
                                errorlevel = ERRORLEVEL_EXTRACT_ERROR;
                            }
                        } else if (vfs_list(node, &entries) == FN_OK && entries.size > 0) {
                            if (strcmp(node->adapter->name, "lzx") == 0) {
                                errorlevel = archive_extract_lzx_entries(node, &entries, archive_file_name);
                            } else {
                                const VfsEntry* first = &entries.array[0];
                                mem_buffer_t    extracted = vfs_read_entry(node, first);
                                if (extracted.data) {
                                    char out_path[MAX_PATH_LENGTH] = {0};
                                    if (out) {
                                        strncpy(out_path, out, sizeof(out_path) - 1);
                                    } else {
                                        archive_default_output_path(archive_file_name, node->adapter->name, out_path);
                                    }

                                    FILE* f = fopen(out_path, "wb");
                                    if (f) {
                                        fwrite(extracted.data, 1, extracted.size, f);
                                        fclose(f);
                                        printf("Successfully extracted archive to %s (%zu bytes)\n", out_path, extracted.size);
                                    } else {
                                        fprintf(stderr, "Error writing output file: %s\n", out_path);
                                        errorlevel = ERRORLEVEL_EXTRACT_ERROR;
                                    }
                                } else {
                                    fprintf(stderr, "Error reading archive entry\n");
                                    errorlevel = ERRORLEVEL_EXTRACT_ERROR;
                                }
                                mem_buffer_free(&extracted);
                            }
                        } else {
                            fprintf(stderr, "Error listing archive contents\n");
                            errorlevel = ERRORLEVEL_EXTRACT_ERROR;
                        }
                        vfs_entry_list_free(&entries);
                        vfs_close(node);
                    }
                }
            } else {
                fprintf(stderr, "Unknown subcommand: %s\n", subcommand);
                errorlevel = ERRORLEVEL_BAD_PARAMS;
            }
        file_cleanup:
            if (adf) adf_free(adf);
            adf = NULL;
            mem_buffer_free(&archive_buffer);
        }
        free_iterator(&iter);

    } else {
        fprintf(stderr, "Error initializing file iterator for path: %s\n", params[2]);
        return ERRORLEVEL_BAD_COMMAND;
    }

cleanup:
    string_vector_cleanup(&allowed_extensions);
    mem_buffer_free(&archive_buffer);
    return errorlevel;
}

#endif

DEFINE_COMMAND_NOADF(archive, ARCHIVE);
