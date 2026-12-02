#ifndef SECTOR_HASH_H
#define SECTOR_HASH_H

#include <stdbool.h>
#include <stdint.h>

#include "../utils/constants.h"

#define HASH_INIT_BUCKETS NUM_SECTORS  // Default number of buckets

typedef struct HashTableEntry
{
    uint32_t               key;
    void*                  value;  // Pointer to the actual value
    struct HashTableEntry* next;   // Pointer to the next entry (chaining)
} HashTableEntry;

typedef struct
{
    HashTableEntry** buckets;       // Array of bucket pointers
    size_t           bucket_count;  // Total number of buckets
} HashTable;

typedef struct
{
    HashTable*      table;         // The hash table being iterated
    size_t          bucket_index;  // Current bucket index
    HashTableEntry* current;       // Current entry in the bucket
} HashTableIterator;

HashTable*        hash_init();
void              hash_add(HashTable* table, uint32_t key, void* value);
void*             hash_find(HashTable* table, uint32_t key);
void              hash_free(HashTable* table);
HashTableIterator hash_iter(HashTable* table);
bool              hash_iter_next(HashTableIterator* it);
void              hash_free_with_iterator(HashTable* table, void (*free_value)(void*));

#endif