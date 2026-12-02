#include "hash_table.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../utils/common.h"
#include "../utils/constants.h"

static uint64_t fnv1a_hash(uint32_t key) {
    uint64_t hash = 0xcbf29ce484222325;  // FNV-1a 64-bit offset basis
    for (size_t i = 0; i < sizeof(key); ++i) {
        uint8_t byte = (key >> (i * 8)) & 0xFF;
        if (byte == 0) break;
        hash ^= byte;
        hash *= 0x100000001b3;  // FNV-1a 64-bit prime
    }
    return hash;
}

// Initialize Hash Table
HashTable* hash_init() {
    HashTable* table = malloc(sizeof(HashTable));
    table->buckets = calloc(HASH_INIT_BUCKETS, sizeof(HashTableEntry*));
    table->bucket_count = HASH_INIT_BUCKETS;
    return table;
}

// Add Entry to Hash Table
void hash_add(HashTable* table, uint32_t key, void* value) {
    uint64_t hash = fnv1a_hash(key);
    size_t   index = hash % table->bucket_count;

    // Create a new entry
    HashTableEntry* entry = malloc(sizeof(HashTableEntry));
    entry->key = key;
    entry->value = value;  // Store value
    entry->next = table->buckets[index];
    table->buckets[index] = entry;  // Insert at the head of the bucket
}

// Find Entry by Key
void* hash_find(HashTable* table, uint32_t key) {
    uint64_t hash = fnv1a_hash(key);
    size_t   index = hash % table->bucket_count;

    HashTableEntry* current = table->buckets[index];
    while (current) {
        if (current->key == key) {
            return current->value;  // Return value if key matches
        }
        current = current->next;
    }
    return NULL;  // Key not found
}

// Free Hash Table
void hash_free(HashTable* table) {
    for (size_t i = 0; i < table->bucket_count; ++i) {
        HashTableEntry* entry = table->buckets[i];
        while (entry) {
            HashTableEntry* next = entry->next;
            free(entry);  // Free each entry
            entry = next;
        }
    }
    free(table->buckets);
    free(table);
}

HashTableIterator hash_iter(HashTable* table) {
    HashTableIterator it = {.table = table, .bucket_index = 0, .current = NULL};

    // Advance to the first non-empty bucket
    while (it.bucket_index < table->bucket_count && table->buckets[it.bucket_index] == NULL) {
        it.bucket_index++;
    }

    if (it.bucket_index < table->bucket_count) {
        it.current = table->buckets[it.bucket_index];
    }

    return it;
}

bool hash_iter_next(HashTableIterator* it) {
    if (it->current && it->current->next) {
        // Move to the next entry in the same bucket
        it->current = it->current->next;
        return true;
    }

    // Move to the next non-empty bucket
    it->bucket_index++;
    while (it->bucket_index < it->table->bucket_count && it->table->buckets[it->bucket_index] == NULL) {
        it->bucket_index++;
    }

    if (it->bucket_index < it->table->bucket_count) {
        it->current = it->table->buckets[it->bucket_index];
        return true;
    }

    // No more items
    it->current = NULL;
    return false;
}

void hash_free_with_iterator(HashTable* table, void (*free_value)(void*)) {
    for (HashTableIterator it = hash_iter(table); it.current != NULL;) {
        HashTableEntry* entry = it.current;

        // Advance the iterator before freeing the current entry
        hash_iter_next(&it);

        // Free the dynamically allocated value, if applicable
        if (free_value && entry->value) {
            free_value(entry->value);
        }

        // Free the entry itself
        free(entry);
    }

    // Free the buckets array
    free(table->buckets);

    // Free the hash table structure
    free(table);
}
