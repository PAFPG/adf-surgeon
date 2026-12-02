#include "test_dynamic_array.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../entities/vector.h"
#include "../utils/utils.h"
#include "fixtures.h"
#include "minunit.h"

/* --- Helper functions for int elements --- */
static int int_cmp(const void* a, const void* b) {
    int ia = *(const int*)a;
    int ib = *(const int*)b;
    return ia - ib;
}

static void int_print(const void* a) {
    printf("%d", *(const int*)a);
}

/* --- Helper functions for MyStruct (a struct of uint32_t values) --- */
typedef struct
{
    uint32_t a;
    uint32_t b;
} MyStruct;

static int mystruct_cmp(const void* a, const void* b) {
    const MyStruct* ms1 = (const MyStruct*)a;
    const MyStruct* ms2 = (const MyStruct*)b;
    if (ms1->a == ms2->a && ms1->b == ms2->b) {
        return 0;
    }
    return 1;
}

static void mystruct_print(const void* a) {
    const MyStruct* ms = (const MyStruct*)a;
    printf("{a: %u, b: %u}", ms->a, ms->b);
}

/* --- Test functions for int elements --- */
MU_TEST(test_init) {
    struct_vector_t arr;
    struct_vector_init(&arr, sizeof(int));
    mu_assert(arr.size == 0, "Error: size should be 0 after initialization");
    mu_assert(arr.element_size == sizeof(int), "Error: element_size should be sizeof(int)");
    struct_vector_cleanup(&arr);
}

MU_TEST(test_add) {
    struct_vector_t arr;
    struct_vector_init(&arr, sizeof(int));

    int value = 42;
    struct_vector_push(&arr, &value);
    mu_assert_int_eq(1, arr.size);
    int* data = (int*)arr.data;
    mu_assert_int_eq(42, data[0]);

    int value2 = 7;
    struct_vector_push(&arr, &value2);
    mu_assert_int_eq(2, arr.size);
    data = (int*)arr.data;
    mu_assert_int_eq(42, data[0]);
    mu_assert_int_eq(7, data[1]);

    struct_vector_cleanup(&arr);
}

MU_TEST(test_find) {
    struct_vector_t arr;
    struct_vector_init(&arr, sizeof(int));

    int a = 10, b = 20, c = 30;
    struct_vector_push(&arr, &a);
    struct_vector_push(&arr, &b);
    struct_vector_push(&arr, &c);

    int search = 20;
    int index = struct_vector_find(&arr, &search, int_cmp);
    mu_assert_int_eq(1, index);

    search = 40;
    index = struct_vector_find(&arr, &search, int_cmp);
    mu_assert_int_eq(-1, index);

    struct_vector_cleanup(&arr);
}

MU_TEST(test_add_distinct) {
    struct_vector_t arr;
    struct_vector_init(&arr, sizeof(int));

    int a = 100;
    int ret = struct_vector_push_distinct(&arr, &a, int_cmp);
    mu_assert_int_eq(1, ret);

    ret = struct_vector_push_distinct(&arr, &a, int_cmp);
    mu_assert_int_eq(0, ret);
    mu_assert_int_eq(1, arr.size);

    int b = 200;
    ret = struct_vector_push_distinct(&arr, &b, int_cmp);
    mu_assert_int_eq(1, ret);
    mu_assert_int_eq(2, arr.size);

    struct_vector_cleanup(&arr);
}

MU_TEST(test_clone) {
    struct_vector_t arr;
    struct_vector_init(&arr, sizeof(int));

    int values[] = {1, 2, 3, 4, 5};
    for (int i = 0; i < 5; i++) {
        struct_vector_push(&arr, &values[i]);
    }

    struct_vector_t clone;
    struct_vector_clone(&arr, &clone);
    mu_assert_int_eq(arr.size, clone.size);

    int* orig_data = (int*)arr.data;
    int* clone_data = (int*)clone.data;
    for (size_t i = 0; i < arr.size; i++) {
        char msg[100];
        snprintf(msg, sizeof(msg), "Error: element at index %zu should be equal in clone", i);
        ASSERT_EQ(orig_data[i], clone_data[i], msg);
    }

    struct_vector_cleanup(&arr);
    struct_vector_cleanup(&clone);
}

MU_TEST(test_set_length) {
    struct_vector_t arr;
    struct_vector_init(&arr, sizeof(int));

    int values[] = {1, 2, 3};
    for (int i = 0; i < 3; i++) {
        struct_vector_push(&arr, &values[i]);
    }
    mu_assert_int_eq(3, arr.size);

    /* Increase length to 5. Note that this does not initialize new elements. */
    struct_vector_set_length(&arr, 5);
    mu_assert_int_eq(5, arr.size);

    /* Verify that the original elements remain intact. */
    int* data = (int*)arr.data;
    mu_assert_int_eq(1, data[0]);
    mu_assert_int_eq(2, data[1]);
    mu_assert_int_eq(3, data[2]);

    struct_vector_cleanup(&arr);
}

/* --- Test functions for MyStruct (struct of uint32_t values) --- */
MU_TEST(test_mystruct_add) {
    struct_vector_t arr;
    struct_vector_init(&arr, sizeof(MyStruct));

    MyStruct s1 = {.a = 1, .b = 10};
    MyStruct s2 = {.a = 2, .b = 20};
    MyStruct s3 = {.a = 3, .b = 30};

    struct_vector_push(&arr, &s1);
    struct_vector_push(&arr, &s2);
    struct_vector_push(&arr, &s3);

    mu_assert_int_eq(3, arr.size);

    MyStruct* data = (MyStruct*)arr.data;
    mu_assert(data[0].a == s1.a && data[0].b == s1.b, "Error: first element not equal");
    mu_assert(data[1].a == s2.a && data[1].b == s2.b, "Error: second element not equal");
    mu_assert(data[2].a == s3.a && data[2].b == s3.b, "Error: third element not equal");

    struct_vector_cleanup(&arr);
}

MU_TEST(test_mystruct_find) {
    struct_vector_t arr;
    struct_vector_init(&arr, sizeof(MyStruct));

    MyStruct s1 = {.a = 1, .b = 10};
    MyStruct s2 = {.a = 2, .b = 20};
    MyStruct s3 = {.a = 3, .b = 30};
    struct_vector_push(&arr, &s1);
    struct_vector_push(&arr, &s2);
    struct_vector_push(&arr, &s3);

    MyStruct search = {.a = 2, .b = 20};
    int      index = struct_vector_find(&arr, &search, mystruct_cmp);
    mu_assert_int_eq(1, index);

    MyStruct search2 = {.a = 4, .b = 40};
    index = struct_vector_find(&arr, &search2, mystruct_cmp);
    mu_assert_int_eq(-1, index);

    struct_vector_cleanup(&arr);
}

MU_TEST(test_mystruct_add_distinct) {
    struct_vector_t arr;
    struct_vector_init(&arr, sizeof(MyStruct));

    MyStruct s1 = {.a = 1, .b = 10};
    MyStruct s2 = {.a = 2, .b = 20};
    MyStruct s3 = {.a = 1, .b = 10};  // Duplicate of s1

    int ret = struct_vector_push_distinct(&arr, &s1, mystruct_cmp);
    mu_assert_int_eq(1, ret);

    ret = struct_vector_push_distinct(&arr, &s2, mystruct_cmp);
    mu_assert_int_eq(1, ret);

    ret = struct_vector_push_distinct(&arr, &s3, mystruct_cmp);
    mu_assert_int_eq(0, ret);

    mu_assert_int_eq(2, arr.size);

    struct_vector_cleanup(&arr);
}

MU_TEST(test_mystruct_clone) {
    struct_vector_t arr;
    struct_vector_init(&arr, sizeof(MyStruct));

    MyStruct s1 = {.a = 1, .b = 10};
    MyStruct s2 = {.a = 2, .b = 20};
    struct_vector_push(&arr, &s1);
    struct_vector_push(&arr, &s2);

    struct_vector_t clone;
    struct_vector_clone(&arr, &clone);

    mu_assert_int_eq(arr.size, clone.size);

    MyStruct* orig_data = (MyStruct*)arr.data;
    MyStruct* clone_data = (MyStruct*)clone.data;
    mu_assert(orig_data[0].a == clone_data[0].a && orig_data[0].b == clone_data[0].b, "Error: first element in clone not equal");
    mu_assert(orig_data[1].a == clone_data[1].a && orig_data[1].b == clone_data[1].b, "Error: second element in clone not equal");

    struct_vector_cleanup(&arr);
    struct_vector_cleanup(&clone);
}

MU_TEST_SUITE(test_suite__dynamic_array) {
    MU_RUN_TEST(test_init);
    MU_RUN_TEST(test_add);
    MU_RUN_TEST(test_find);
    MU_RUN_TEST(test_add_distinct);
    MU_RUN_TEST(test_clone);
    MU_RUN_TEST(test_set_length);

    /* Tests for MyStruct elements */
    MU_RUN_TEST(test_mystruct_add);
    MU_RUN_TEST(test_mystruct_find);
    MU_RUN_TEST(test_mystruct_add_distinct);
    MU_RUN_TEST(test_mystruct_clone);
}
