#include "orphan_entry.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../utils/common.h"

// Function to initialize FileOrphan
void FileOrphan_init(FileOrphan* this, uint32_t header_key) {
    this->header_key = header_key;
    this->data_blocks = NULL;
    this->size = 0;
    this->capacity = 0;
    this->file_size = 0;
    this->is_exact = false;
}

// Function to add an element to FileOrphan
void FileOrphan_add_data_block(FileOrphan* this, OrphanOFSDataBlock* orphan_block) {
    if (this->size == this->capacity) {
        this->capacity = this->capacity == 0 ? 1 : this->capacity * 2;
        this->data_blocks = (OrphanOFSDataBlock*)realloc(this->data_blocks, this->capacity * sizeof(OrphanOFSDataBlock));
    }
    this->data_blocks[this->size++] = *orphan_block;
}

bool FileOrphan_has_data_block(FileOrphan* this, OrphanOFSDataBlock* orphan_block) {
    for (size_t i = 0; i < this->size; ++i) {
        if (this->data_blocks[i].header_key == orphan_block->header_key &&
            this->data_blocks[i].seq_num == orphan_block->seq_num) {
            return true;
        }
    }
    return false;
}

// Function to free FileOrphan
void FileOrphan_free(FileOrphan* this) {
    free(this->data_blocks);
    this->data_blocks = NULL;
    this->size = 0;
    this->capacity = 0;
    this->file_size = 0;
    this->is_exact = false;
}

// Function to process FileOrphan and calculate file size
void FileOrphan_process(FileOrphan* this) {
    uint32_t file_size = 0;
    uint32_t max_seq = 0;
    bool     is_exact = false;

    if (this->size > 0) {
        for (size_t i = 0; i < this->size; ++i) {
            if (this->data_blocks[i].next_data == 0) {
                is_exact = true;
                file_size = (this->data_blocks[i].seq_num - 1) * OFS_DATA_SIZE + this->data_blocks[i].data_size;
            }
            if (this->data_blocks[i].seq_num > max_seq) {
                max_seq = this->data_blocks[i].seq_num;
            }
        }
    }

    this->file_size = file_size > 0 ? file_size : max_seq * OFS_DATA_SIZE;
    this->max_seq = max_seq;
    this->is_exact = is_exact;
}

// Function to initialize the FileOrphans array
void FileOrphans_init(FileOrphans* this) {
    this->file_orphans = NULL;
    this->size = 0;
    this->capacity = 0;
}

// Function to add an element to the FileOrphans array
void FileOrphans_add(FileOrphans* this, FileOrphan* orphan) {
    if (this->size == this->capacity) {
        this->capacity = this->capacity == 0 ? 1 : this->capacity * 2;
        this->file_orphans = (FileOrphan*)realloc(this->file_orphans, this->capacity * sizeof(FileOrphan));
    }
    this->file_orphans[this->size++] = *orphan;
}

// Function to find or create a FileOrphan by header_key
FileOrphan* FileOrphans_find_or_create(FileOrphans* orphans, OrphanOFSDataBlock* orphan_block) {
    // Search for existing FileOrphan by header_key
    for (size_t i = 0; i < orphans->size; ++i) {
        if (orphans->file_orphans[i].header_key == orphan_block->header_key && !FileOrphan_has_data_block(&orphans->file_orphans[i], orphan_block)) {
            return &orphans->file_orphans[i];
        }
    }

    // If not found, create a new one
    if (orphans->size == orphans->capacity) {
        orphans->capacity = orphans->capacity == 0 ? 1 : orphans->capacity * 2;
        orphans->file_orphans = (FileOrphan*)realloc(orphans->file_orphans, orphans->capacity * sizeof(FileOrphan));
    }

    FileOrphan_init(&orphans->file_orphans[orphans->size], orphan_block->header_key);
    return &orphans->file_orphans[orphans->size++];
}

// Function to free the array memory
void FileOrphans_free(FileOrphans* this) {
    for (size_t i = 0; i < this->size; ++i) {
        FileOrphan_free(&this->file_orphans[i]);
    }
    if (this->file_orphans) {
        free(this->file_orphans);
    }
    this->file_orphans = NULL;
    this->size = 0;
    this->capacity = 0;
}

// Function to initialize the FileOrphans array
void SectorOrphans_init(SectorOrphans* this) {
    this->sectors = NULL;
    this->size = 0;
    this->capacity = 0;
}

// Function to add an element to the FileOrphans array
void SectorOrphans_add(SectorOrphans* this, SectorOrphan* orphan) {
    if (this->size == this->capacity) {
        this->capacity = this->capacity == 0 ? 1 : this->capacity * 2;
        this->sectors = (SectorOrphan*)realloc(this->sectors, this->capacity * sizeof(SectorOrphan));
    }
    this->sectors[this->size++] = *orphan;
}

// Function to free the array memory
void SectorOrphans_free(SectorOrphans* this) {
    if (this->sectors) {
        free(this->sectors);
    }
    this->sectors = NULL;
    this->size = 0;
    this->capacity = 0;
}

void orphan_ofs_data_block_printer(const void* element) {
    const OrphanOFSDataBlock* o = (const OrphanOFSDataBlock*)o;
    printf("(%u, %u)", o->sector, o->seq_num);
}
