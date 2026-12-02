#ifndef VECTOR_H
#define VECTOR_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* Vector of uint32_t values */
typedef struct
{
    uint32_t *data;
    size_t    size;
    size_t    capacity;
} vector_t;

vector_t *vector_create(void);
int       vector_init(vector_t *vec);
int       vector_init_with_size(vector_t *vec, size_t initial_capacity);
int       vector_push(vector_t *vec, uint32_t value);
/* Push only if 'value' is not already present. Returns 1 if added, 0 if it
 * was a duplicate (mirrors the old DynamicArray_add / _add_distinct behaviour). */
int      vector_push_distinct(vector_t *vec, uint32_t value);
uint32_t vector_get(const vector_t *vec, size_t index);
int      vector_contains(const vector_t *vec, uint32_t value);
/* Returns the index of 'value' or -1 if not found. */
int vector_find(const vector_t *vec, uint32_t value);
/* Deep-copy 'source' into 'destination' (destination must be uninitialised). */
void vector_clone(const vector_t *source, vector_t *destination);
/* Push every element of 'added' into 'vec', skipping duplicates. */
void vector_add_array_distinct(vector_t *vec, const vector_t *added);
/* Grow/shrink logical size to 'length'; newly exposed elements are zeroed. */
void vector_set_length(vector_t *vec, size_t length);
void vector_print(const vector_t *vec);
void vector_cleanup(vector_t *vec);
void vector_destroy(vector_t *vec);
void vector_serialize(vector_t *vec, FILE *f);
void vector_deserialize(vector_t *vec, FILE *f);

/* Vector of strings (char*) */
typedef struct
{
    char **data;
    size_t size;
    size_t capacity;
} string_vector_t;

string_vector_t *string_vector_create(size_t capacity);
int              string_vector_init(string_vector_t *vec, size_t capacity);
/* Init and fill with 'count' strings (owned copies), then sort case-insensitively.
 * Mirrors the old StringArray_init_with_values. */
void string_vector_init_with_values(string_vector_t *vec, char *const *strings, size_t count);
/* Push makes an owned copy of 'str' */
int string_vector_push(string_vector_t *vec, const char *str);
/* Get pointer to string at index (returns NULL if out of bounds) */
const char *string_vector_get(const string_vector_t *vec, size_t index);
int         string_vector_contains(const string_vector_t *vec, const char *str);
/* Case-insensitive membership test (linear scan). */
int string_vector_contains_ci(const string_vector_t *vec, const char *str);
/* Sort the strings case-insensitively. */
void string_vector_sort(string_vector_t *vec);
void string_vector_cleanup(string_vector_t *vec);
void string_vector_destroy(string_vector_t *vec);
int  string_vector_serialize(string_vector_t *vec, FILE *f);
int  string_vector_serialize_front_coded(string_vector_t *vec, FILE *f);
void string_vector_deserialize(string_vector_t *vec, FILE *f);
void string_vector_deserialize_front_coded(string_vector_t *vec, FILE *f);

/* Vector of structs (generic, stores copies) */
typedef struct
{
    void  *data;
    size_t size;
    size_t capacity;
    size_t element_size;
} struct_vector_t;

struct_vector_t *struct_vector_create(size_t element_size);
int              struct_vector_init(struct_vector_t *vec, size_t element_size);
/* Resize the vector to at least the specified capacity */
int struct_vector_resize(struct_vector_t *vec, size_t min_capacity);
/* Push makes an owned copy of the struct pointed to by 'element' */
int struct_vector_push(struct_vector_t *vec, const void *element);
/* Return index of the first element for which cmp(elem, element)==0, or -1. */
int struct_vector_find(const struct_vector_t *vec, const void *element, int (*cmp)(const void *, const void *));
/* Push only if no equal element exists (cmp). Returns 1 if added, 0 if dup. */
int struct_vector_push_distinct(struct_vector_t *vec, const void *element, int (*cmp)(const void *, const void *));
/* Deep-copy 'source' into 'destination' (destination must be uninitialised). */
void struct_vector_clone(const struct_vector_t *source, struct_vector_t *destination);
/* Grow/shrink logical size to 'length' (new elements are left uninitialised). */
void struct_vector_set_length(struct_vector_t *vec, size_t length);
/* Get pointer to element at index (returns NULL if out of bounds) */
void *struct_vector_get(const struct_vector_t *vec, size_t index);
/* Get pointer to the last element (returns NULL if empty) */
void *struct_vector_back(const struct_vector_t *vec);
/* Get the number of elements in the vector */
size_t struct_vector_size(const struct_vector_t *vec);
/* Sort the vector using the provided comparison function */
void struct_vector_sort(struct_vector_t *vec, int (*cmp)(const void *a, const void *b));
void struct_vector_cleanup(struct_vector_t *vec);
void struct_vector_destroy(struct_vector_t *vec);
void struct_vector_serialize(struct_vector_t *vec, FILE *f);
int  struct_vector_deserialize(struct_vector_t *vec, FILE *f);

#endif  // VECTOR_H