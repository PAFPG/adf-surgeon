#include <stdio.h>
#include <stdlib.h>

#include "../utils/adf_links.h"
#include "../utils/color.h"
#include "../utils/globals.h"
#include "../utils/hashchain.h"
#include "command.h"
#include "commands.h"

#define CMD_HASHCHAIN "hashchain"
#define CMD_HASHCHAIN_PARAMS "<adf>"
#define CMD_HASHCHAIN_PARAMS_VALUES "  " PARAM_ADF
#define CMD_HASHCHAIN_DESC "List the hash chain tree starting from the rootblock"
#define CMD_HASHCHAIN_EXAMPLE \
    "  " CMD_HASHCHAIN " disk.adf = list all hash chain paths starting from the rootblock"

static void print_entry(const HashChainNode* node) {
    const DirectoryEntry* entry = node->entry;
    const char*           type = entry->is_dir ? "Dir" : "File";
    const char*           name_color = entry->is_dir ? C_DIR : C_FIL;

    if (entry->link_type == DIRECTORY_ENTRY_LINK_SOFT) {
        type = "SoftLink";
        name_color = C_LINK;
    } else if (entry->link_type == DIRECTORY_ENTRY_LINK_FILE_HARD) {
        type = "FileHardLink";
        name_color = C_LINK;
    } else if (entry->link_type == DIRECTORY_ENTRY_LINK_DIR_HARD) {
        type = "DirHardLink";
        name_color = C_LINK;
    }

    printf("%s%u%s [%s%s%s: %s%s%s%s%s]",
           C_SEC,
           entry->header_key,
           C_RST,
           C_BLK,
           type,
           C_RST,
           name_color,
           entry->filename,
           adf_entry_is_link(entry) && entry->link_target[0] != '\0' ? " -> " : "",
           adf_entry_is_link(entry) ? entry->link_target : "",
           C_RST);
}

static void print_bucket(int bucket) {
    printf("[%s%d%s]", C_UN, bucket, C_RST);
}

static void print_entry_chain(const HashChainTree* tree, const HashChainPath* path) {
    printf("%s%u%s [%sRootBlock%s]", C_SEC, tree->rootblock_sector, C_RST, C_BLK, C_RST);
    if (path->size > 0) print_bucket(path->array[0].bucket);
    for (size_t index = 0; index < path->size; ++index) {
        const HashChainNode* node = &path->array[index];
        const char*          link = node->is_collision ? " => " : " -> ";

        printf("%s", link);
        print_entry(&path->array[index]);
        if (index + 1 < path->size) print_bucket(path->array[index + 1].bucket);
    }
    printf("\n");
}

static int execute(int params_count, char* params[]) {
    int           errorlevel = EXIT_SUCCESS;
    ADF_File*     adf = NULL;
    HashChainTree tree;

    HashChainTree_init(&tree);
    errorlevel = open_adf_arg(params_count, params, 3, &command_hashchain, 2, &adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (quiet) goto cleanup;

    if (adf->is_nodos || adf->rootblock_sector == -1) {
        printf("Non-DOS Disk. No directory.\n");
        goto cleanup;
    }

    if (adf_get_hashchain(adf, &tree) != FN_OK) {
        errorlevel = EXIT_FAILURE;
        goto cleanup;
    }

    if (tree.size == 0) {
        printf("Hash chain empty.\n");
        goto cleanup;
    }

    for (size_t index = 0; index < tree.size; ++index) {
        print_entry_chain(&tree, &tree.paths[index]);
    }

cleanup:
    HashChainTree_free(&tree);
    if (adf) adf_free(adf);
    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(hashchain, HASHCHAIN, 2, true, "fs", "hash-chain");