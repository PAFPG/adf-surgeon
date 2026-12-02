#include "8svx_parse.h"

#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "color.h"
#include "common.h"
#include "constants.h"
#include "globals.h"
#include "logs.h"
#include "print.h"
#include "utils.h"
#include "../commands/command.h"

static const int8_t fibonacci_delta[16] = {
  -34, -21, -13, -8, -5, -3, -2, -1, 0, 1, 2, 3, 5, 8, 13, 21};
static const int8_t exponential_delta[16] = {
  -128, -64, -32, -16, -8, -4, -2, -1, 0, 1, 2, 4, 8, 16, 32, 64};

static void print_8svx_field(const char* label, const char* value) {
    print_field_label(label);
    print_field_string(value ? value : "", FIELD_LEN, C_DEF, SD_NL);
}

static void print_8svx_field_fmt(const char* label, const char* format, ...) {
    char    value[128];
    va_list args;
    va_start(args, format);
    vsnprintf(value, sizeof(value), format, args);
    va_end(args);
    print_8svx_field(label, value);
}

const char* eight_svx_compression_name(uint8_t compression) {
    switch (compression) {
        case 0:
            return "Uncompressed PCM";
        case 1:
            return "Fibonacci-delta";
        case 2:
            return "Exponential-delta";
        default:
            return "Unknown";
    }
}

const char* eight_svx_channel_name(const EightSVXData* data) {
    if (data->channel_mode == 2) return "Mono (right)";
    if (data->channel_mode == 4) return "Mono (left)";
    if (data->channel_mode == 6) return "Stereo";
    return data->channels == 2 ? "Stereo" : "Mono";
}

void eight_svx_clear(EightSVXData* data) {
    if (data->samples) free(data->samples);
    memset(data, 0, sizeof(*data));
    data->channels = 1;
}

static void copy_chunk_text(char* output, size_t output_size,
                            const uint8_t* chunk_data, size_t chunk_size) {
    size_t length = chunk_size < output_size - 1 ? chunk_size : output_size - 1;
    memcpy(output, chunk_data, length);
    output[length] = '\0';
}

static int parse_vhdr(const uint8_t* chunk_data, size_t chunk_size, EightSVXData* data) {
    if (chunk_size < 20) {
        log_message(LOG_ERROR, "8SVX VHDR chunk is too small\n");
        return ERRORLEVEL_READ_ERROR;
    }

    data->one_shot_hi_samples = swap_uint32_ptr_endian(chunk_data);
    data->repeat_hi_samples = swap_uint32_ptr_endian(chunk_data + 4);
    data->samples_per_hi_cycle = swap_uint32_ptr_endian(chunk_data + 8);
    data->sample_rate = swap_uint16_ptr_endian(chunk_data + 12);
    data->octave = chunk_data[14];
    data->compression = chunk_data[15];
    data->volume = swap_uint16_ptr_endian(chunk_data + 16);
    data->has_vhdr = 1;

    if (verbose) {
        print_8svx_field_fmt("VHDR Rate", "%u Hz", data->sample_rate);
        print_8svx_field("VHDR Compression", eight_svx_compression_name(data->compression));
        print_8svx_field_fmt("VHDR One-shot", "%u", data->one_shot_hi_samples);
        print_8svx_field_fmt("VHDR Repeat", "%u", data->repeat_hi_samples);
        print_8svx_field_fmt("VHDR Volume", "%u", data->volume);
    }
    return ERRORLEVEL_OK;
}

static int decode_body(const uint8_t* chunk_data, size_t chunk_size, EightSVXData* data) {
    const int8_t* delta;
    size_t        sample_count;
    size_t        input_index;
    int           sample = 0;

    if (chunk_size == 0) {
        log_message(LOG_ERROR, "8SVX BODY chunk is empty\n");
        return ERRORLEVEL_READ_ERROR;
    }
    if (data->samples) {
        log_message(LOG_ERROR, "8SVX file contains more than one BODY chunk\n");
        return ERRORLEVEL_READ_ERROR;
    }

    if (data->compression == 0) {
        data->samples = (int8_t*)malloc(chunk_size);
        if (!data->samples) {
            log_message(LOG_ERROR, "unable to allocate PCM sample buffer\n");
            return ERRORLEVEL_COMMAND_ERROR;
        }
        memcpy(data->samples, chunk_data, chunk_size);
        data->sample_count = chunk_size;
    } else if (data->compression == 1 || data->compression == 2) {
        if (chunk_size > SIZE_MAX / 2) {
            log_message(LOG_ERROR, "compressed 8SVX BODY is too large\n");
            return ERRORLEVEL_READ_ERROR;
        }
        sample_count = chunk_size * 2;
        data->samples = (int8_t*)malloc(sample_count);
        if (!data->samples) {
            log_message(LOG_ERROR, "unable to allocate decoded sample buffer\n");
            return ERRORLEVEL_COMMAND_ERROR;
        }
        delta = data->compression == 1 ? fibonacci_delta : exponential_delta;
        for (input_index = 0; input_index < chunk_size; input_index++) {
            uint8_t packed = chunk_data[input_index];
            uint8_t high = packed >> 4;
            uint8_t low = packed & 0x0F;

            sample += delta[high];
            if (sample > INT8_MAX) sample = INT8_MAX;
            if (sample < INT8_MIN) sample = INT8_MIN;
            data->samples[input_index * 2] = (int8_t)sample;

            sample += delta[low];
            if (sample > INT8_MAX) sample = INT8_MAX;
            if (sample < INT8_MIN) sample = INT8_MIN;
            data->samples[input_index * 2 + 1] = (int8_t)sample;
        }
        data->sample_count = sample_count;
    } else {
        log_message(LOG_ERROR, "unsupported 8SVX compression type %u\n", data->compression);
        return ERRORLEVEL_READ_ERROR;
    }

    if (verbose) {
        print_8svx_field_fmt("BODY Source bytes", "%zu", chunk_size);
        print_8svx_field_fmt("BODY Decoded samples", "%zu", data->sample_count);
    }
    return ERRORLEVEL_OK;
}

int eight_svx_parse(const mem_buffer_t* buffer, EightSVXData* data) {
    size_t   form_end;
    size_t   offset;
    uint32_t form_size;
    int      errorlevel = ERRORLEVEL_OK;

    eight_svx_clear(data);
    if (!buffer || !buffer->data || buffer->size < 12) {
        log_message(LOG_ERROR, "8SVX file is too small\n");
        return ERRORLEVEL_READ_ERROR;
    }
    if (memcmp(buffer->data, "FORM", 4) != 0 || memcmp(buffer->data + 8, "8SVX", 4) != 0) {
        log_message(LOG_ERROR, "file is not an IFF FORM 8SVX audio file\n");
        return ERRORLEVEL_READ_ERROR;
    }

    form_size = swap_uint32_ptr_endian(buffer->data + 4);
    if (form_size < 4) {
        log_message(LOG_ERROR, "invalid IFF FORM size in 8SVX file\n");
        return ERRORLEVEL_READ_ERROR;
    }
    form_end = buffer->size;
    if ((size_t)form_size != buffer->size - 8) {
        log_message(LOG_WARNING,
                    "IFF FORM length %u does not match file size %zu; parsing to end of file\n",
                    form_size, buffer->size);
    }
    offset = 12;

    while (offset < form_end) {
        const uint8_t* chunk_data;
        uint32_t       chunk_size;
        const uint8_t* chunk_id;

        if (form_end - offset < 8) {
            log_message(LOG_ERROR, "truncated 8SVX chunk header\n");
            errorlevel = ERRORLEVEL_READ_ERROR;
            goto cleanup;
        }
        chunk_id = buffer->data + offset;
        chunk_size = swap_uint32_ptr_endian(buffer->data + offset + 4);
        offset += 8;
        if ((size_t)chunk_size > form_end - offset) {
            log_message(LOG_ERROR, "truncated 8SVX %.4s chunk\n", chunk_id);
            errorlevel = ERRORLEVEL_READ_ERROR;
            goto cleanup;
        }
        chunk_data = buffer->data + offset;
        if (verbose) print_8svx_field_fmt("Chunk", "%.4s (%u bytes)", chunk_id, chunk_size);

        if (memcmp(chunk_id, "VHDR", 4) == 0) {
            errorlevel = parse_vhdr(chunk_data, chunk_size, data);
        } else if (memcmp(chunk_id, "CHAN", 4) == 0) {
            if (chunk_size < 4) {
                log_message(LOG_ERROR, "8SVX CHAN chunk is too small\n");
                errorlevel = ERRORLEVEL_READ_ERROR;
            } else {
                data->channel_mode = swap_uint32_ptr_endian(chunk_data);
                data->channels = data->channel_mode == 6 ? 2 : 1;
                if (verbose) print_8svx_field("CHAN Mode", eight_svx_channel_name(data));
            }
        } else if (memcmp(chunk_id, "NAME", 4) == 0) {
            copy_chunk_text(data->name, sizeof(data->name), chunk_data, chunk_size);
        } else if (memcmp(chunk_id, "ANNO", 4) == 0) {
            copy_chunk_text(data->annotation, sizeof(data->annotation), chunk_data, chunk_size);
        } else if (memcmp(chunk_id, "BODY", 4) == 0) {
            errorlevel = decode_body(chunk_data, chunk_size, data);
        }
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;

        offset += (size_t)chunk_size;
        if (chunk_size & 1) {
            if (offset >= form_end) {
                log_message(LOG_ERROR, "missing padding byte after 8SVX chunk\n");
                errorlevel = ERRORLEVEL_READ_ERROR;
                goto cleanup;
            }
            offset++;
        }
    }

    if (!data->has_vhdr) {
        log_message(LOG_ERROR, "8SVX file has no VHDR chunk\n");
        errorlevel = ERRORLEVEL_READ_ERROR;
        goto cleanup;
    }
    if (data->sample_rate == 0 || !data->samples || data->sample_count == 0) {
        log_message(LOG_ERROR, "8SVX file has no playable sample data\n");
        errorlevel = ERRORLEVEL_READ_ERROR;
    }

cleanup:
    if (errorlevel != ERRORLEVEL_OK) eight_svx_clear(data);
    return errorlevel;
}

int16_t* eight_svx_to_pcm16(const EightSVXData* data) {
    int16_t* pcm;
    size_t   sample_index;

    if (data->sample_count > SIZE_MAX / sizeof(*pcm)) return NULL;
    pcm = (int16_t*)malloc(data->sample_count * sizeof(*pcm));
    if (!pcm) return NULL;
    for (sample_index = 0; sample_index < data->sample_count; sample_index++) {
        pcm[sample_index] = (int16_t)data->samples[sample_index] << 8;
    }
    return pcm;
}

int eight_svx_normalize_amplitude(EightSVXData* data) {
    int    peak = 0;
    size_t sample_index;

    for (sample_index = 0; sample_index < data->sample_count; sample_index++) {
        int sample = data->samples[sample_index];
        int magnitude = sample < 0 ? -sample : sample;
        if (magnitude > peak) peak = magnitude;
    }
    if (peak == 0) return 0;

    for (sample_index = 0; sample_index < data->sample_count; sample_index++) {
        int normalized = ((int)data->samples[sample_index] * INT8_MAX) / peak;
        if (normalized > INT8_MAX) normalized = INT8_MAX;
        if (normalized < INT8_MIN) normalized = INT8_MIN;
        data->samples[sample_index] = (int8_t)normalized;
    }
    return peak;
}

void eight_svx_print_summary(const EightSVXData* data, const char* path) {
    double duration = (double)data->sample_count /
                      ((double)data->sample_rate * data->channels);
    char value[64];

    print_header(path, C_HEADER, NULL, HDR_STYLE_DOUBLE);
    if (data->name[0]) print_8svx_field("Name", data->name);
    snprintf(value, sizeof(value), "%u Hz", data->sample_rate);
    print_8svx_field("Sample rate", value);
    print_8svx_field("Channels", eight_svx_channel_name(data));
    print_8svx_field("Compression", eight_svx_compression_name(data->compression));
    snprintf(value, sizeof(value), "%zu", data->sample_count);
    print_8svx_field("Samples", value);
    snprintf(value, sizeof(value), "%.3f s", duration);
    print_8svx_field("Duration", value);
    if (data->annotation[0]) print_8svx_field("Annotation", data->annotation);
}
