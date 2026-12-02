#include "common.h"
#include "adf_extract.h"
#include "blocks.h"

static bool safe_image_name(const char* name, size_t length) {
    if (!length || strlen(name) != length || !strcmp(name, ".") || !strcmp(name, "..")) return false;
    for (size_t i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)name[i];
        if (c < 32 || c == 127 || c == '/' || c == '\\' || c == ':') return false;
    }
    return true;
}

static bool read_extract_entry(const ADF_File* adf, uint32_t sector, DirectoryEntry* e) {
    e->sector = sector;
    int type = adf_categorize_sector(adf, sector);
    const uint8_t* block = adf->data + (size_t)sector * SECTOR_SIZE;
    size_t name_offset = adf->is_lnfs ? offsetof(LFNFileHeaderBlock, NaC) : offsetof(FileHeaderBlock, name_len);
    size_t length = block[name_offset];
    if (!length || length > (adf->is_lnfs ? MAX_LFN_NAME_LENGTH : MAX_NAME_LENGTH) ||
        memchr(block + name_offset + 1, '\0', length)) return false;
    if (type == SECTOR_IS_DIR_HEADER) {
        DirectoryHeaderBlockN* dir = DirectoryHeaderBlock_new(adf, sector);
        if (!dir) return false;
        bool ok = safe_image_name(dir->dirname, dir->name_len);
        strcpy(e->filename, dir->dirname);
        e->parent = swap_uint32_endian(dir->parent);
        e->header_key = swap_uint32_endian(dir->header_key);
        e->hash_chain = swap_uint32_endian(dir->hash_chain);
        e->amiga_days = swap_uint32_endian(dir->days);
        e->amiga_mins = swap_uint32_endian(dir->mins);
        e->amiga_ticks = swap_uint32_endian(dir->ticks);
        e->amiga_protection = swap_uint32_endian(dir->protect);
        e->is_dir = true;
        free(dir);
        return ok;
    }
    if (type != SECTOR_IS_FILE_HEADER) return false;
    FileHeaderBlockN* file = FileHeaderBlock_new(adf, sector);
    if (!file) return false;
    bool ok = safe_image_name(file->filename, file->name_len);
    strcpy(e->filename, file->filename);
    e->parent = swap_uint32_endian(file->parent);
    e->header_key = swap_uint32_endian(file->header_key);
    e->hash_chain = swap_uint32_endian(file->hash_chain);
    e->amiga_days = swap_uint32_endian(file->days);
    e->amiga_mins = swap_uint32_endian(file->mins);
    e->amiga_ticks = swap_uint32_endian(file->ticks);
    e->amiga_protection = swap_uint32_endian(file->protect);
    free(file);
    return ok;
}

int adf_extract_entries(const ADF_File* adf, DirectoryEntries* entries) {
    if (!adf || !entries || entries->size || !adf_is_sector_num_valid_quiet(adf, adf->rootblock_sector, 2) ||
        adf_categorize_sector(adf, adf->rootblock_sector) != SECTOR_IS_ROOTBLOCK) return FN_FAIL;
    uint32_t root = (uint32_t)adf->rootblock_sector;
    bool* seen = calloc(adf->num_sectors, sizeof(*seen));
    if (!seen) return FN_FAIL;
    seen[root] = true;
    int result = FN_FAIL;
    for (size_t i = 0; i <= entries->size; ++i) {
        char parent_path[MAX_PATH_LENGTH + 1] = "";
        uint32_t parent = root;
        if (i) {
            const DirectoryEntry* dir = &entries->array[i - 1];
            if (!dir->is_dir) continue;
            parent = dir->sector;
            strcpy(parent_path, dir->path);
        }
        /* Root, classic directory and LFN directory hash tables share layout. */
        const uint8_t* table = adf->data + (size_t)parent * SECTOR_SIZE + offsetof(RootBlock, ht);
        size_t first_child = entries->size;
        for (size_t bucket = 0; bucket < HASH_TABLE_SIZE; ++bucket) {
            uint32_t child = swap_uint32_ptr_endian(table + bucket * sizeof(uint32_t));
            while (child) {
                DirectoryEntry e = {0};
                if (!adf_is_sector_num_valid_quiet(adf, child, 2) || seen[child] ||
                    !read_extract_entry(adf, child, &e) || e.parent != parent || e.header_key != child) goto done;
                seen[child] = true;
                for (size_t j = first_child; j < entries->size; ++j) {
                    if (!strcasecmp(entries->array[j].filename, e.filename)) goto done;
                }
                if (!*parent_path) strcpy(e.path, e.filename);
                else if (!join_path(e.path, sizeof(e.path), parent_path, e.filename, '/')) goto done;
                if (vector_init(&e.data_blocks) != 0) goto done;
                if (vector_init(&e.extension_blocks) != 0) {
                    vector_cleanup(&e.data_blocks);
                    goto done;
                }
                DirectoryEntries_add(entries, &e);
                child = e.hash_chain;
            }
        }
    }
    result = FN_OK;
done:
    free(seen);
    return result;
}

static int read_header_data(const ADF_File* adf, int header, mem_buffer_t* output, size_t* block_count) {
    vector_t sectors;
    vector_init(&sectors);
    uint32_t size = 0;
    size_t unit = adf->is_ffs ? SECTOR_SIZE : OFS_DATA_SIZE;
    int result = FN_FAIL;
    if (adf_get_data_blocks_from_header_dt(adf, header, &sectors, &size) != FN_OK ||
        sectors.size != size / unit + (size % unit != 0)) goto done;
    if (size && mem_buffer_reserve(output, size) != 0) goto done;
    for (size_t i = 0; i < sectors.size; ++i) {
        uint32_t sector = sectors.data[i];
        if (!adf_is_sector_num_valid_quiet(adf, sector, 2)) goto done;
        size_t length = size - output->size;
        if (length > unit) length = unit;
        const uint8_t* src = adf->data + (size_t)sector * SECTOR_SIZE;
        if (!adf->is_ffs) {
            DataBlockOFS block;
            memcpy(&block, src, sizeof(block));
            if (swap_uint32_endian(block.type) != T_DATA || swap_uint32_endian(block.data_size) != length) goto done;
            src += offsetof(DataBlockOFS, data);
        }
        memcpy(output->data + output->size, src, length);
        output->size += length;
    }
    *block_count = sectors.size;
    result = FN_OK;
done:
    vector_cleanup(&sectors);
    return result;
}

static int read_ofs_sequence(const ADF_File* adf, int header, int first_data, mem_buffer_t* output, size_t* block_count) {
    if (adf->is_ffs) return FN_FAIL;
    bool      fragment = first_data >= 0;
    uint32_t first_seq = UINT32_MAX, last_seq = 0;
    uint32_t sector;
    if (!fragment) {
        FileHeaderBlockN* file = FileHeaderBlock_new(adf, header);
        if (!file) return FN_FAIL;
        sector = swap_uint32_endian(file->first_data);
        uint32_t size = swap_uint32_endian(file->byte_size);
        free(file);
        if (!sector) return size ? FN_FAIL : FN_OK;
    } else {
        sector = (uint32_t)first_data;
        if (!sector) return FN_FAIL;
    }
    /* Sequence numbers determine output order, not the physical chain order. */
    uint32_t* by_seq = calloc(adf->num_sectors + 1, sizeof(*by_seq));
    int result = FN_FAIL;
    if (!by_seq) return result;
    while (sector) {
        if (!adf_is_sector_num_valid_quiet(adf, sector, 2)) goto done;
        DataBlockOFS block;
        memcpy(&block, adf->data + (size_t)sector * SECTOR_SIZE, sizeof(block));
        uint32_t seq = swap_uint32_endian(block.seq_num);
        if (swap_uint32_endian(block.type) != T_DATA || swap_uint32_endian(block.data_size) > OFS_DATA_SIZE ||
            !seq || seq > adf->num_sectors || by_seq[seq]) goto done;
        by_seq[seq] = sector;
        if (first_seq > seq) first_seq = seq;
        if (last_seq < seq) last_seq = seq;
        sector = swap_uint32_endian(block.next_data);
    }
    if (!fragment && first_seq != 1) goto done;
    for (uint32_t seq = first_seq; seq <= last_seq; ++seq) {
        if (!by_seq[seq]) goto done;
        DataBlockOFS block;
        memcpy(&block, adf->data + (size_t)by_seq[seq] * SECTOR_SIZE, sizeof(block));
        uint32_t size = swap_uint32_endian(block.data_size);
        if ((seq != last_seq && size != OFS_DATA_SIZE) || mem_buffer_append(output, block.data, size) != 0) goto done;
    }
    *block_count = last_seq - first_seq + 1;
    result = FN_OK;
done:
    free(by_seq);
    return result;
}

int adf_read_extract_data(const ADF_File* adf, int header, bool use_seq, int first_data,
                          mem_buffer_t* output, size_t* block_count) {
    if (!adf || !output || !block_count) return FN_FAIL;
    *block_count = 0;
    int result = use_seq ? read_ofs_sequence(adf, header, first_data, output, block_count)
                         : read_header_data(adf, header, output, block_count);
    if (result != FN_OK) mem_buffer_free(output);
    return result;
}
