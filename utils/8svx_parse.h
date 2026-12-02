#ifndef EIGHT_SVX_PARSE_H
#define EIGHT_SVX_PARSE_H

#include <stddef.h>
#include <stdint.h>

#include "../entities/mem_buffer.h"

/*
 * 8SVX parsing / decoding core.
 *
 * Platform-independent: no windows.h, no audio backend. Turns a raw IFF 8SVX
 * FORM (as a mem_buffer_t) into decoded 8-bit signed PCM samples plus metadata,
 * and provides the DSP/format helpers needed before handing samples to any
 * playback backend. Reusable from the CLI and from other front ends.
 */
typedef struct
{
    uint32_t one_shot_hi_samples;
    uint32_t repeat_hi_samples;
    uint32_t samples_per_hi_cycle;
    uint16_t sample_rate;
    uint16_t volume;
    uint8_t  octave;
    uint8_t  compression;
    uint32_t channel_mode;
    int      channels;
    int      has_vhdr;
    int8_t*  samples;
    size_t   sample_count;
    char     name[256];
    char     annotation[256];
} EightSVXData;

/* Human-readable names for metadata fields. */
const char* eight_svx_compression_name(uint8_t compression);
const char* eight_svx_channel_name(const EightSVXData* data);

/* Release owned sample data and reset the struct to a clean single-channel state. */
void eight_svx_clear(EightSVXData* data);

/*
 * Parse and decode an IFF 8SVX FORM. On success returns ERRORLEVEL_OK with
 * `data->samples` owning the decoded 8-bit PCM. On failure returns a non-zero
 * errorlevel and leaves `data` cleared. `data` need not be initialised by the
 * caller beyond zeroing.
 */
int eight_svx_parse(const mem_buffer_t* buffer, EightSVXData* data);

/* Print a human-readable metadata summary of a parsed file to stdout. */
void eight_svx_print_summary(const EightSVXData* data, const char* path);

/*
 * Normalize the decoded samples in place so the peak reaches full amplitude.
 * Returns the pre-normalization peak magnitude, or 0 if the samples are silent
 * (in which case they are left unchanged).
 */
int eight_svx_normalize_amplitude(EightSVXData* data);

/*
 * Convert the decoded 8-bit samples to a newly-allocated 16-bit PCM buffer
 * (caller frees). Returns NULL on allocation failure or overflow.
 */
int16_t* eight_svx_to_pcm16(const EightSVXData* data);

#endif  // EIGHT_SVX_PARSE_H
