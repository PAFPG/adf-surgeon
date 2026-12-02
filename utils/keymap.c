#include "keymap.h"

#include <stdint.h>
#include <stdlib.h>

#include "common.h"
#include "globals.h"
#include "utils.h"

#define HUNK_HEADER 0x3F3u
#define HUNK_CODE 0x3E9u
#define HUNK_DATA 0x3EAu
#define HUNK_RELOC32 0x3ECu
#define HUNK_DEBUG 0x3F1u
#define HUNK_SYMBOL 0x3F0u
#define HUNK_END 0x3F2u

typedef struct
{
    const uint8_t* data;
    size_t size;
    size_t position;
} keymap_reader_t;

typedef struct
{
    size_t* offsets;
    size_t size;
    size_t capacity;
} keymap_relocations_t;

static int keymap_region(const uint8_t* data, size_t data_size, size_t offset,
                         size_t length, const uint8_t** result)
{
    if (offset > data_size || length > data_size - offset) return KEYMAP_INVALID;
    *result = data + offset;
    return KEYMAP_OK;
}

static int keymap_add_offset(size_t base, size_t extra, size_t* result)
{
    if (base > SIZE_MAX - extra) return KEYMAP_INVALID;
    *result = base + extra;
    return KEYMAP_OK;
}

static int keymap_read_reader_u32(keymap_reader_t* reader, uint32_t* value)
{
    if (reader->position > reader->size || reader->size - reader->position < sizeof(uint32_t)) {
        return KEYMAP_INVALID;
    }
    *value = swap_uint32_ptr_endian(reader->data + reader->position);
    reader->position += sizeof(uint32_t);
    return KEYMAP_OK;
}

static int keymap_read_payload_u32(const uint8_t* data, size_t data_size, size_t offset,
                                   uint32_t* value);

static int keymap_relocations_contains(const keymap_relocations_t* relocations, size_t offset)
{
    size_t index;
    for (index = 0; index < relocations->size; index++) {
        if (relocations->offsets[index] == offset) return 1;
    }
    return 0;
}

static int keymap_relocations_add(keymap_relocations_t* relocations, size_t offset)
{
    size_t new_capacity;
    size_t* new_offsets;

    if (keymap_relocations_contains(relocations, offset)) return KEYMAP_INVALID;
    if (relocations->size == relocations->capacity) {
        new_capacity = relocations->capacity ? relocations->capacity * 2 : 16;
        if (new_capacity < relocations->capacity ||
            new_capacity > SIZE_MAX / sizeof(*relocations->offsets)) {
            return KEYMAP_ALLOCATION;
        }
        new_offsets = (size_t*)realloc(relocations->offsets,
                                       new_capacity * sizeof(*relocations->offsets));
        if (!new_offsets) return KEYMAP_ALLOCATION;
        relocations->offsets = new_offsets;
        relocations->capacity = new_capacity;
    }
    relocations->offsets[relocations->size++] = offset;
    return KEYMAP_OK;
}

static int keymap_has_relocation(const keymap_relocations_t* relocations, size_t offset)
{
    return keymap_relocations_contains(relocations, offset);
}

static int keymap_load_hunk(const mem_buffer_t* input, const uint8_t** payload,
                            size_t* payload_size, keymap_relocations_t* relocations)
{
    keymap_reader_t reader;
    uint32_t value;
    uint32_t allocation_words;
    uint32_t hunk_kind;
    uint32_t hunk_words;
    size_t hunk_size;

    reader.data = input->data;
    reader.size = input->size;
    reader.position = 0;

    if (keymap_read_reader_u32(&reader, &value) != KEYMAP_OK || value != HUNK_HEADER ||
        keymap_read_reader_u32(&reader, &value) != KEYMAP_OK || value != 0 ||
        keymap_read_reader_u32(&reader, &value) != KEYMAP_OK || value != 1 ||
        keymap_read_reader_u32(&reader, &value) != KEYMAP_OK || value != 0 ||
        keymap_read_reader_u32(&reader, &value) != KEYMAP_OK || value != 0 ||
        keymap_read_reader_u32(&reader, &value) != KEYMAP_OK) {
        return KEYMAP_INVALID;
    }

    allocation_words = value & 0x3FFFFFFFu;
    if ((value & 0xC0000000u) == 0xC0000000u &&
        keymap_read_reader_u32(&reader, &value) != KEYMAP_OK) {
        return KEYMAP_INVALID;
    }

    if (keymap_read_reader_u32(&reader, &hunk_kind) != KEYMAP_OK ||
        (hunk_kind & 0x3FFFFFFFu) != HUNK_CODE &&
            (hunk_kind & 0x3FFFFFFFu) != HUNK_DATA ||
        keymap_read_reader_u32(&reader, &hunk_words) != KEYMAP_OK ||
        hunk_words > SIZE_MAX / sizeof(uint32_t)) {
        return KEYMAP_INVALID;
    }
    hunk_size = (size_t)hunk_words * sizeof(uint32_t);
    if (hunk_words > allocation_words ||
        reader.position > reader.size || hunk_size > reader.size - reader.position) {
        return KEYMAP_INVALID;
    }

    *payload = reader.data + reader.position;
    *payload_size = hunk_size;
    reader.position += hunk_size;

    for (;;) {
        uint32_t block;
        if (keymap_read_reader_u32(&reader, &block) != KEYMAP_OK) return KEYMAP_INVALID;
        if (block == HUNK_END) break;

        if (block == HUNK_RELOC32) {
            for (;;) {
                uint32_t count;
                if (keymap_read_reader_u32(&reader, &count) != KEYMAP_OK) return KEYMAP_INVALID;
                if (count == 0) break;
                if (keymap_read_reader_u32(&reader, &value) != KEYMAP_OK || value != 0) {
                    return KEYMAP_INVALID;
                }
                if (count > (reader.size - reader.position) / sizeof(uint32_t)) {
                    return KEYMAP_INVALID;
                }
                while (count-- > 0) {
                    uint32_t offset_value;
                    uint32_t target;
                    const uint8_t* target_bytes;
                    int relocation_result;
                    size_t offset;

                    if (keymap_read_reader_u32(&reader, &offset_value) != KEYMAP_OK ||
                        offset_value > SIZE_MAX) {
                        return KEYMAP_INVALID;
                    }
                    offset = (size_t)offset_value;
                    if ((offset & 1) != 0 ||
                        keymap_region(*payload, *payload_size, offset, sizeof(uint32_t),
                                      &target_bytes) != KEYMAP_OK ||
                        keymap_read_payload_u32(*payload, *payload_size, offset, &target) != KEYMAP_OK ||
                        keymap_region(*payload, *payload_size, (size_t)target, 1,
                                      &target_bytes) != KEYMAP_OK) {
                        return KEYMAP_INVALID;
                    }
                    relocation_result = keymap_relocations_add(relocations, offset);
                    if (relocation_result != KEYMAP_OK) return relocation_result;
                }
            }
        } else if (block == HUNK_SYMBOL || block == HUNK_DEBUG) {
            for (;;) {
                uint32_t block_words;
                size_t block_size;
                if (keymap_read_reader_u32(&reader, &block_words) != KEYMAP_OK ||
                    block_words > SIZE_MAX / sizeof(uint32_t)) {
                    return KEYMAP_INVALID;
                }
                block_size = (size_t)block_words * sizeof(uint32_t);
                if (block == HUNK_SYMBOL && block_size == 0) break;
                if (reader.position > reader.size || block_size > reader.size - reader.position) {
                    return KEYMAP_INVALID;
                }
                reader.position += block_size;
                if (block == HUNK_DEBUG) break;
                if (keymap_read_reader_u32(&reader, &value) != KEYMAP_OK) return KEYMAP_INVALID;
            }
        } else {
            return KEYMAP_INVALID;
        }
    }
    return reader.position == reader.size ? KEYMAP_OK : KEYMAP_INVALID;
}

static int keymap_pointer(const uint8_t* payload, size_t payload_size,
                          const keymap_relocations_t* relocations, size_t offset,
                          size_t* result)
{
    uint32_t value;
    if (!keymap_has_relocation(relocations, offset) ||
        keymap_read_payload_u32(payload, payload_size, offset, &value) != KEYMAP_OK ||
        value > SIZE_MAX) {
        return KEYMAP_INVALID;
    }
    *result = (size_t)value;
    return KEYMAP_OK;
}

static int keymap_read_payload_u32(const uint8_t* data, size_t data_size, size_t offset,
                                   uint32_t* value)
{
    const uint8_t* bytes;
    if (keymap_region(data, data_size, offset, sizeof(uint32_t), &bytes) != KEYMAP_OK) {
        return KEYMAP_INVALID;
    }
    *value = swap_uint32_ptr_endian(bytes);
    return KEYMAP_OK;
}

static int keymap_emit_mapping(const keymap_mapping_callback_t callback, void* context,
                               uint8_t raw_code, uint8_t qualifiers, uint8_t kind,
                               uint8_t dead_index, uint8_t dead_factor,
                               const uint8_t* bytes, size_t byte_count)
{
    keymap_mapping_t mapping;
    mapping.raw_code = raw_code;
    mapping.qualifiers = qualifiers;
    mapping.kind = kind;
    mapping.dead_index = dead_index;
    mapping.dead_factor = dead_factor;
    mapping.bytes = bytes;
    mapping.byte_count = byte_count;
    return callback(&mapping, context);
}

static int keymap_parse_payload(const uint8_t* payload, size_t payload_size,
                                const keymap_relocations_t* relocations,
                                keymap_mapping_callback_t callback, void* context)
{
    size_t name_offset;
    size_t name_end;
    size_t tables[8];
    size_t table_index;
    uint8_t direct_values[0x68][8];
    uint8_t raw_code;

    if (keymap_pointer(payload, payload_size, relocations, 10, &name_offset) != KEYMAP_OK ||
        name_offset >= payload_size) {
        return KEYMAP_INVALID;
    }
    name_end = name_offset;
    while (name_end < payload_size && payload[name_end] != 0) name_end++;
    if (name_end == payload_size) return KEYMAP_INVALID;

    for (table_index = 0; table_index < 8; table_index++) {
        size_t pointer_offset;
        if (keymap_add_offset(14, table_index * sizeof(uint32_t), &pointer_offset) != KEYMAP_OK ||
            keymap_pointer(payload, payload_size, relocations, pointer_offset,
                           &tables[table_index]) != KEYMAP_OK) {
            return KEYMAP_INVALID;
        }
    }

    for (raw_code = 0; raw_code < 0x68; raw_code++) {
        size_t group = raw_code < 0x40 ? 0 : 4;
        size_t index = raw_code & 0x3F;
        size_t types_offset;
        size_t mapping_offset;
        size_t caps_offset;
        size_t repeat_offset;
        const uint8_t* types;
        const uint8_t* entry;
        const uint8_t* caps;
        const uint8_t* repeat;
        uint8_t key_type;
        size_t qualifier;

        if (keymap_add_offset(tables[group], index, &types_offset) != KEYMAP_OK ||
            keymap_add_offset(tables[group + 1], index * sizeof(uint32_t), &mapping_offset) != KEYMAP_OK ||
            keymap_add_offset(tables[group + 2], index / 8, &caps_offset) != KEYMAP_OK ||
            keymap_add_offset(tables[group + 3], index / 8, &repeat_offset) != KEYMAP_OK ||
            keymap_region(payload, payload_size, types_offset, 1, &types) != KEYMAP_OK ||
            keymap_region(payload, payload_size, mapping_offset, sizeof(uint32_t), &entry) != KEYMAP_OK ||
            keymap_region(payload, payload_size, caps_offset, 1, &caps) != KEYMAP_OK ||
            keymap_region(payload, payload_size, repeat_offset, 1, &repeat) != KEYMAP_OK) {
            return KEYMAP_INVALID;
        }
        key_type = types[0];
        if (key_type & 0x80) continue;
        if ((key_type & 0x18) != 0 || (key_type & 0x60) == 0x60) return KEYMAP_INVALID;

        for (qualifier = 0; qualifier < 8; qualifier++) {
            size_t selected = qualifier & (key_type & 7);
            size_t slot = 0;
            size_t weight = 1;
            uint8_t kind = KEYMAP_MAPPING_CHAR;
            uint8_t dead_index = 0;
            uint8_t dead_factor = 0;
            const uint8_t* bytes = NULL;
            size_t byte_count = 0;
            uint8_t bit;

            for (bit = 1; bit <= 4; bit <<= 1) {
                if (key_type & bit) {
                    if (selected & bit) slot += weight;
                    weight *= 2;
                }
            }
            if (key_type & 0x60) {
                {
                    size_t descriptor_base;
                    size_t descriptor;
                    const uint8_t* descriptor_bytes;
                    uint8_t flag;
                    uint8_t value;
                    size_t value_offset;
                    if (keymap_pointer(payload, payload_size, relocations, mapping_offset,
                                       &descriptor_base) != KEYMAP_OK ||
                        keymap_add_offset(descriptor_base, slot * sizeof(uint16_t),
                                          &descriptor) != KEYMAP_OK ||
                        keymap_region(payload, payload_size, descriptor,
                                      2, &descriptor_bytes) != KEYMAP_OK) {
                        return KEYMAP_INVALID;
                    }
                    flag = descriptor_bytes[0];
                    value = descriptor_bytes[1];
                    if (key_type & 0x40) {
                        kind = KEYMAP_MAPPING_STRING;
                        if (keymap_add_offset(descriptor, value, &value_offset) != KEYMAP_OK ||
                            keymap_region(payload, payload_size, value_offset, flag, &bytes) != KEYMAP_OK) {
                            return KEYMAP_INVALID;
                        }
                        byte_count = flag;
                    } else if (flag == 0) {
                        if (keymap_region(payload, payload_size, descriptor + sizeof(uint8_t), 1,
                                          &bytes) != KEYMAP_OK) {
                            return KEYMAP_INVALID;
                        }
                        byte_count = 1;
                    } else if (flag == 8) {
                        kind = KEYMAP_MAPPING_DEAD;
                        dead_index = value & 0x0F;
                        dead_factor = value >> 4;
                    } else if (flag == 1) {
                        if (keymap_add_offset(descriptor, value, &value_offset) != KEYMAP_OK ||
                            keymap_region(payload, payload_size, value_offset, 1, &bytes) != KEYMAP_OK) {
                            return KEYMAP_INVALID;
                        }
                        byte_count = 1;
                    } else {
                        return KEYMAP_INVALID;
                    }
                }
            } else {
                uint8_t direct_value;
                if ((key_type & 7) == 7) {
                    direct_value = entry[3 - (selected & 3)];
                    if (selected == 4)
                        direct_value = (uint8_t)(entry[3] & 0x9F);
                    else if (selected > 4)
                        direct_value = 0;
                } else {
                    direct_value = entry[3 - slot];
                }
                if (direct_value != 0) {
                    direct_values[raw_code][qualifier] = direct_value;
                    bytes = &direct_values[raw_code][qualifier];
                    byte_count = 1;
                }
            }
            if (kind == KEYMAP_MAPPING_DEAD || byte_count != 0) {
                int callback_result = keymap_emit_mapping(callback, context, raw_code,
                                                          (uint8_t)qualifier, kind, dead_index,
                                                          dead_factor, bytes, byte_count);
                if (callback_result != 0) return callback_result;
            }
        }
    }
    return KEYMAP_OK;
}

int keymap_for_each_mapping(const mem_buffer_t* input,
                            keymap_mapping_callback_t callback, void* context)
{
    const uint8_t* payload = NULL;
    size_t payload_size = 0;
    keymap_relocations_t relocations = {0};
    int result;

    if (!input || !input->data || input->size == 0 || !callback) return KEYMAP_INVALID;
    result = keymap_load_hunk(input, &payload, &payload_size, &relocations);
    if (result == KEYMAP_OK) {
        result = keymap_parse_payload(payload, payload_size, &relocations, callback, context);
    }
    free(relocations.offsets);
    return result;
}