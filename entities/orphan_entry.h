#ifndef FILE_ORPHAN_ENTRY_H
#define FILE_ORPHAN_ENTRY_H

#include <stdbool.h>
#include <stdint.h>

#include "../utils/constants.h"
#include "orphan_entry.h"

typedef struct
{
    uint32_t sector;
    uint32_t header_key;
    uint32_t seq_num;
    uint32_t data_size;
    uint32_t next_data;
} OrphanOFSDataBlock;

typedef struct
{
    uint32_t            header_key;
    OrphanOFSDataBlock* data_blocks;
    size_t              size;
    size_t              capacity;
    uint32_t            file_size;
    uint32_t            max_seq;
    bool                is_exact;
} FileOrphan;

typedef struct
{
    uint32_t sector;
    int      type;
} SectorOrphan;

typedef struct
{
    FileOrphan* file_orphans;
    size_t      size;
    size_t      capacity;
} FileOrphans;

typedef struct
{
    SectorOrphan* sectors;
    size_t        size;
    size_t        capacity;
} SectorOrphans;

void        FileOrphan_init(FileOrphan* this, uint32_t header_key);
void        FileOrphan_add_data_block(FileOrphan* this, OrphanOFSDataBlock* orphan_block);
bool        FileOrphan_has_data_block(FileOrphan* this, OrphanOFSDataBlock* orphan_block);
void        FileOrphan_free(FileOrphan* this);
FileOrphan* FileOrphans_find_or_create(FileOrphans* orphans, OrphanOFSDataBlock* orphan_block);
void        FileOrphan_process(FileOrphan* this);
void        FileOrphans_init(FileOrphans* this);
void        FileOrphans_add(FileOrphans* this, FileOrphan* orphan);
void        FileOrphans_free(FileOrphans* this);
void        SectorOrphans_init(SectorOrphans* this);
void        SectorOrphans_add(SectorOrphans* this, SectorOrphan* orphan);
void        SectorOrphans_free(SectorOrphans* this);

void orphan_ofs_data_block_printer(const void* element);
#endif