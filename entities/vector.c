#include "vector.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "../utils/common.h"
#include "../utils/utils.h"
#include "../utils/logs.h"
#include "../utils/globals.h"

/* ---------- helpers ---------- */

static char *sv_strdup(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char  *p = (char *)malloc(n);
    if (p) memcpy(p, s, n);
    return p;
}

/* ---------- uint32_t vector ---------- */

vector_t *vector_create(void) {
    vector_t *vec = (vector_t *)malloc(sizeof(vector_t));
    if (!vec) return NULL;
    if (vector_init(vec) != 0) {
        free(vec);
        return NULL;
    }
    return vec;
}

int vector_init(vector_t *vec) {
    if (!vec) return -1;
    vec->capacity = 4;
    vec->size = 0;
    vec->data = (uint32_t *)malloc(vec->capacity * sizeof(uint32_t));
    return vec->data ? 0 : -1;
}

int vector_init_with_size(vector_t *vec, size_t initial_capacity) {
    if (!vec) return -1;
    if (initial_capacity == 0) initial_capacity = 4;

    // Round up to nearest power of 2 for better memory management
    size_t capacity = 4;
    while (capacity < initial_capacity) {
        capacity *= 2;
    }

    vec->capacity = capacity;
    vec->size = 0;
    vec->data = (uint32_t *)malloc(vec->capacity * sizeof(uint32_t));
    return vec->data ? 0 : -1;
}

int vector_push(vector_t *vec, uint32_t value) {
    if (!vec) return -1;
    if (vec->size >= vec->capacity) {
        size_t    new_cap = vec->capacity ? vec->capacity * 2 : 4;
        uint32_t *new_data = (uint32_t *)realloc(vec->data, new_cap * sizeof(uint32_t));
        if (!new_data) return -1;
        vec->data = new_data;
        vec->capacity = new_cap;
    }
    vec->data[vec->size++] = value;
    return 0;
}

uint32_t vector_get(const vector_t *vec, size_t index) {
    if (!vec || index >= vec->size) return 0;
    return vec->data[index];
}

int vector_find(const vector_t *vec, uint32_t value) {
    if (!vec) return -1;
    for (size_t i = 0; i < vec->size; ++i) {
        if (vec->data[i] == value) return (int)i;
    }
    return -1;
}

int vector_push_distinct(vector_t *vec, uint32_t value) {
    if (!vec) return 0;
    if (vector_find(vec, value) != -1) return 0;
    return vector_push(vec, value) == 0 ? 1 : 0;
}

int vector_contains(const vector_t *vec, uint32_t value) {
    if (!vec) return 0;
    for (size_t i = 0; i < vec->size; ++i) {
        if (vec->data[i] == value) return 1;
    }
    return 0;
}

void vector_clone(const vector_t *source, vector_t *destination) {
    if (!destination) return;
    vector_init(destination);
    if (!source || source->size == 0) return;
    uint32_t *new_data = (uint32_t *)realloc(destination->data, source->size * sizeof(uint32_t));
    if (!new_data) {
        log_message(LOG_ERROR, "vector_clone memory allocation error\n");
        return;
    }
    destination->data = new_data;
    memcpy(destination->data, source->data, source->size * sizeof(uint32_t));
    destination->size = source->size;
    destination->capacity = source->size;
}

void vector_add_array_distinct(vector_t *vec, const vector_t *added) {
    if (!vec || !added) return;
    for (size_t i = 0; i < added->size; ++i) {
        vector_push_distinct(vec, added->data[i]);
    }
}

void vector_set_length(vector_t *vec, size_t length) {
    if (!vec) return;
    if (length == vec->size) return;

    if (length > vec->capacity) {
        uint32_t *new_data = (uint32_t *)realloc(vec->data, length * sizeof(uint32_t));
        if (!new_data) return;
        vec->data = new_data;
        vec->capacity = length;
    }
    if (length > vec->size) {
        memset(vec->data + vec->size, 0, (length - vec->size) * sizeof(uint32_t));
    }
    vec->size = length;
}

void vector_print(const vector_t *vec) {
    printf("[");
    if (vec) {
        for (size_t i = 0; i < vec->size; ++i) {
            if (i > 0) printf(",");
            printf("%u", vec->data[i]);
        }
    }
    printf("]\n");
}

void vector_cleanup(vector_t *vec) {
    if (!vec) return;
    free(vec->data);
    vec->data = NULL;
    vec->size = 0;
    vec->capacity = 0;
}

void vector_destroy(vector_t *vec) {
    if (!vec) return;
    vector_cleanup(vec);
    free(vec);
}

/* ---------- string vector ---------- */

string_vector_t *string_vector_create(size_t size) {
    string_vector_t *vec = (string_vector_t *)malloc(sizeof(string_vector_t));
    if (!vec) return NULL;
    vec->data = NULL;
    if (string_vector_init(vec, size) != 0) {
        free(vec);
        return NULL;
    }
    return vec;
}

int string_vector_init(string_vector_t *vec, size_t size) {
    if (size == 0) size = 4;
    if (!vec) return -1;
    // set capacity to nearest power of 2 greater than or equal to size
    vec->capacity = 4;
    while (vec->capacity < size) {
        vec->capacity *= 2;
    }

    // size parameter is intended as initial capacity, not initial element count
    vec->size = 0;
    if (vec->data) {
        // realloc existing data
        char **new_data = (char **)realloc(vec->data, vec->capacity * sizeof(char *));
        if (!new_data) return -1;
        vec->data = new_data;
    } else {
        vec->data = (char **)malloc(vec->capacity * sizeof(char *));
    }
    if (!vec->data) return -1;

    // initialize pointers to NULL to make cleanup safe
    for (size_t i = 0; i < vec->capacity; ++i) {
        vec->data[i] = NULL;
    }

    return 0;
}

int string_vector_push(string_vector_t *vec, const char *str) {
    if (!vec) return -1;
    if (vec->size >= vec->capacity) {
        size_t new_cap = vec->capacity ? vec->capacity * 2 : 4;
        char **new_data = (char **)realloc(vec->data, new_cap * sizeof(char *));
        if (!new_data) return -1;
        vec->data = new_data;
        vec->capacity = new_cap;
    }
    char *copy = sv_strdup(str ? str : "");
    if (!copy) return -1;
    vec->data[vec->size++] = copy;
    return 0;
}

const char *string_vector_get(const string_vector_t *vec, size_t index) {
    if (!vec || index >= vec->size) return NULL;
    return vec->data[index];
}

int string_vector_contains(const string_vector_t *vec, const char *str) {
    if (!vec) return 0;
    for (size_t i = 0; i < vec->size; ++i) {
        if (vec->data[i] && str && strcmp(vec->data[i], str) == 0) return 1;
        if (!vec->data[i] && !str) return 1;  // both NULL (shouldn't happen as we store "")
    }
    return 0;
}

int string_vector_contains_ci(const string_vector_t *vec, const char *str) {
    if (!vec || !str) return 0;
    for (size_t i = 0; i < vec->size; ++i) {
        if (vec->data[i] && strcasecmp(vec->data[i], str) == 0) return 1;
    }
    return 0;
}

static int sv_cmp_ci(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcasecmp(sa, sb);
}

void string_vector_sort(string_vector_t *vec) {
    if (!vec || !vec->data || vec->size == 0) return;
    qsort(vec->data, vec->size, sizeof(char *), sv_cmp_ci);
}

void string_vector_init_with_values(string_vector_t *vec, char *const *strings, size_t count) {
    if (!vec) return;
    string_vector_init(vec, count);
    for (size_t i = 0; i < count; ++i) {
        string_vector_push(vec, strings[i]);
    }
    string_vector_sort(vec);
}

void string_vector_cleanup(string_vector_t *vec) {
    if (!vec) return;
    if (vec->data) {
        for (size_t i = 0; i < vec->size; ++i) {
            free(vec->data[i]);
        }
        free(vec->data);
    }
    vec->data = NULL;
    vec->size = 0;
    vec->capacity = 0;
}

void string_vector_destroy(string_vector_t *vec) {
    if (!vec) return;
    string_vector_cleanup(vec);
    free(vec);
}

/* ---------- struct vector ---------- */

struct_vector_t *struct_vector_create(size_t element_size) {
    if (element_size == 0) return NULL;
    struct_vector_t *vec = (struct_vector_t *)malloc(sizeof(struct_vector_t));
    if (!vec) return NULL;
    if (struct_vector_init(vec, element_size) != 0) {
        free(vec);
        return NULL;
    }
    return vec;
}

int struct_vector_init(struct_vector_t *vec, size_t element_size) {
    if (!vec || element_size == 0) return -1;
    vec->capacity = 4;
    vec->size = 0;
    vec->element_size = element_size;
    vec->data = malloc(vec->capacity * element_size);
    return vec->data ? 0 : -1;
}

int struct_vector_resize(struct_vector_t *vec, size_t min_capacity) {
    if (!vec) return -1;
    if (min_capacity <= vec->capacity) return 0;  // Already large enough

    size_t new_cap = vec->capacity ? vec->capacity : 4;
    while (new_cap < min_capacity) {
        new_cap *= 2;
    }

    void *new_data = realloc(vec->data, new_cap * vec->element_size);
    if (!new_data) return -1;

    vec->data = new_data;
    vec->capacity = new_cap;
    return 0;
}

int struct_vector_push(struct_vector_t *vec, const void *element) {
    if (!vec || !element) return -1;
    if (vec->size >= vec->capacity) {
        if (struct_vector_resize(vec, vec->size + 1) != 0) return -1;
    }
    char *dest = (char *)vec->data + (vec->size * vec->element_size);
    memcpy(dest, element, vec->element_size);
    vec->size++;
    return 0;
}

int struct_vector_find(const struct_vector_t *vec, const void *element, int (*cmp)(const void *, const void *)) {
    if (!vec || !element || !cmp) return -1;
    for (size_t i = 0; i < vec->size; ++i) {
        if (cmp((char *)vec->data + (i * vec->element_size), element) == 0) {
            return (int)i;
        }
    }
    return -1;
}

int struct_vector_push_distinct(struct_vector_t *vec, const void *element, int (*cmp)(const void *, const void *)) {
    if (struct_vector_find(vec, element, cmp) != -1) return 0;
    return struct_vector_push(vec, element) == 0 ? 1 : 0;
}

void struct_vector_clone(const struct_vector_t *source, struct_vector_t *destination) {
    if (!source || !destination) return;
    struct_vector_init(destination, source->element_size);
    if (source->size == 0) return;
    if (struct_vector_resize(destination, source->size) != 0) return;
    memcpy(destination->data, source->data, source->size * source->element_size);
    destination->size = source->size;
}

void struct_vector_set_length(struct_vector_t *vec, size_t length) {
    if (!vec) return;
    if (length > vec->capacity) {
        if (struct_vector_resize(vec, length) != 0) return;
    }
    vec->size = length;
}

void *struct_vector_get(const struct_vector_t *vec, size_t index) {
    if (!vec || index >= vec->size) return NULL;
    return (char *)vec->data + (index * vec->element_size);
}

void *struct_vector_back(const struct_vector_t *vec) {
    if (!vec || vec->size == 0) return NULL;
    return (char *)vec->data + ((vec->size - 1) * vec->element_size);
}

size_t struct_vector_size(const struct_vector_t *vec) {
    if (!vec) return 0;
    return vec->size;
}

void struct_vector_sort(struct_vector_t *vec, int (*cmp)(const void *a, const void *b)) {
    if (!vec || !vec->data || vec->size == 0 || !cmp) return;
    qsort(vec->data, vec->size, vec->element_size, cmp);
}

void struct_vector_cleanup(struct_vector_t *vec) {
    if (!vec) return;
    free(vec->data);
    vec->data = NULL;
    vec->size = 0;
    vec->capacity = 0;
    vec->element_size = 0;
}

void struct_vector_destroy(struct_vector_t *vec) {
    if (!vec) return;
    struct_vector_cleanup(vec);
    free(vec);
}

void struct_vector_serialize(struct_vector_t *vec, FILE *f) {
    if (!vec || !f) return;

    // Write the size
    fwrite(&vec->size, sizeof(size_t), 1, f);
    fwrite(&vec->element_size, sizeof(size_t), 1, f);

    // Write the data
    fwrite(vec->data, vec->element_size, vec->size, f);
}

int struct_vector_deserialize(struct_vector_t *vec, FILE *f) {
    if (!vec || !f) return 0;

    // Read the size
    size_t size = 0;
    size_t element_size = 0;
    fread(&size, sizeof(size_t), 1, f);
    fread(&element_size, sizeof(size_t), 1, f);

    printf("Deserializing struct_vector with element size %zu and %zu elements\n", element_size, size);

    if (element_size == 0) return 0;  // invalid

    struct_vector_resize(vec, size);
    vec->element_size = element_size;
    vec->size = size;

    // Read the data and check if succeeded
    int read_bytes = fread(vec->data, element_size, size, f);

    if (read_bytes != size) {
        log_message(LOG_ERROR, "struct_vector_deserialize expected to read %zu elements but got %d\n", size, read_bytes);
        return -1;
    }

    return 0;
}

void vector_serialize(vector_t *vec, FILE *f) {
    if (!vec || !f) return;

    // Write the size
    fwrite(&vec->size, sizeof(size_t), 1, f);

    // Write the data
    fwrite(vec->data, sizeof(uint32_t), vec->size, f);
}

int string_vector_serialize(string_vector_t *vec, FILE *f) {
    int    bytes_written = 0;
    size_t items_written = 0;

    if (!vec || !f) return 0;

    // Write the size
    items_written = fwrite(&vec->size, sizeof(size_t), 1, f);
    bytes_written += items_written * sizeof(size_t);

    // Write the data
    for (size_t i = 0; i < vec->size; ++i) {
        // vec->data is NULL-terminated string
        const char *str = vec->data[i];
        size_t      len = strlen(str) + 1;  // Include null terminator
        items_written = fwrite(&len, sizeof(size_t), 1, f);
        bytes_written += sizeof(size_t);
        items_written = fwrite(str, sizeof(char), len, f);
        bytes_written += items_written * sizeof(char);
    }
    if (debug) {
        printf("Entries names serialized: total %s\n", format_size(bytes_written));
    }

    return bytes_written;
}

#define BLOCK_SIZE 64

int string_vector_serialize_front_coded(string_vector_t *vec, FILE *f) {
    if (!vec || !f) return 0;

    int bytes_written = 0;

    // Write total size (still stored as size_t for consistency)
    if (fwrite(&vec->size, sizeof(size_t), 1, f) != 1) return 0;
    bytes_written += sizeof(size_t);

    size_t i = 0;
    while (i < vec->size) {
        size_t block_end = i + BLOCK_SIZE;
        if (block_end > vec->size) block_end = vec->size;
        uint8_t block_len = (uint8_t)(block_end - i);

        // Write block length
        fwrite(&block_len, 1, 1, f);
        bytes_written += 1;

        // First string in block: write full
        const char *first = vec->data[i];
        uint8_t     len = (uint8_t)strlen(first);
        fwrite(&len, 1, 1, f);
        bytes_written += 1;
        fwrite(first, 1, len, f);
        bytes_written += len;

        // Remaining strings: prefix + suffix
        for (size_t j = i + 1; j < block_end; j++) {
            const char *prev = vec->data[j - 1];
            const char *curr = vec->data[j];

            // Longest common prefix
            uint8_t prefix = 0;
            while (prev[prefix] && curr[prefix] && prev[prefix] == curr[prefix])
                prefix++;

            uint8_t suffix_len = (uint8_t)(strlen(curr) - prefix);

            fwrite(&prefix, 1, 1, f);
            fwrite(&suffix_len, 1, 1, f);
            fwrite(curr + prefix, 1, suffix_len, f);

            bytes_written += 2 + suffix_len;
        }

        i = block_end;
    }

    return bytes_written;
}

void string_vector_deserialize_front_coded(string_vector_t *vec, FILE *f) {
    if (!vec || !f) return;

    size_t total_size = 0;
    if (fread(&total_size, sizeof(size_t), 1, f) != 1) return;

    if (string_vector_init(vec, total_size) != 0) return;

    char   buffer[256];  // strings < 256 chars guaranteed
    size_t count = 0;

    while (count < total_size) {
        uint8_t block_len = 0;
        if (fread(&block_len, 1, 1, f) != 1) break;

        // First string in block
        uint8_t len = 0;
        if (fread(&len, 1, 1, f) != 1) break;
        if (fread(buffer, 1, len, f) != len) break;
        buffer[len] = '\0';
        string_vector_push(vec, buffer);
        count++;

        // Remaining strings
        for (uint8_t k = 1; k < block_len; k++) {
            uint8_t prefix = 0, suffix_len = 0;
            if (fread(&prefix, 1, 1, f) != 1) goto fail;
            if (fread(&suffix_len, 1, 1, f) != 1) goto fail;
            if (fread(buffer + prefix, 1, suffix_len, f) != suffix_len) goto fail;
            buffer[prefix + suffix_len] = '\0';

            string_vector_push(vec, buffer);
            count++;
        }
    }

    return;

fail:
    string_vector_cleanup(vec);
}

void vector_deserialize(vector_t *vec, FILE *f) {
    if (!vec || !f) return;

    // Read the size
    fread(&vec->size, sizeof(size_t), 1, f);

    // Allocate memory for the data
    vec->data = calloc(vec->size, sizeof(uint32_t));

    // Read the data
    fread(vec->data, sizeof(uint32_t), vec->size, f);
}

void string_vector_deserialize(string_vector_t *vec, FILE *f) {
    if (!vec || !f) return;

    size_t size = 0;
    if (fread(&size, sizeof(size_t), 1, f) != 1) return;

    // initialize vector with capacity == size
    if (string_vector_init(vec, size) != 0) return;
    // reserve entries by pushing empty strings (we'll replace them)
    for (size_t i = 0; i < size; ++i) {
        // read length
        size_t len = 0;
        if (fread(&len, sizeof(size_t), 1, f) != 1) {
            // premature EOF
            string_vector_cleanup(vec);
            return;
        }
        char *s = (char *)calloc(len, sizeof(char));
        if (!s) {
            string_vector_cleanup(vec);
            return;
        }
        if (fread(s, sizeof(char), len, f) != len) {
            free(s);
            string_vector_cleanup(vec);
            return;
        }
        // push the read string (string_vector_push makes a copy)
        if (string_vector_push(vec, s) != 0) {
            free(s);
            string_vector_cleanup(vec);
            return;
        }
        free(s);  // push duplicated the string, free temporary
    }
}