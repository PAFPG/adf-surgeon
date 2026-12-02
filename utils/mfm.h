#ifndef MFM_H
#define MFM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct
{
    size_t syncs_found;
    size_t valid_headers;
    size_t wrong_format_headers;
    size_t wrong_track_headers;
    size_t invalid_sector_headers;
    size_t header_checksum_failures;
    size_t data_checksum_failures;
    size_t duplicate_sectors;
} MFM_Decode_Stats;

// Decodes standard Amiga MFM sectors from one circular raw bit-cell track.
size_t mfm_decode_amiga_track(
    const uint8_t* track_data,
    size_t         track_size,
    uint32_t       cylinder,
    uint32_t       head,
    uint8_t*       image_data,
    size_t         image_sector_count,
    bool*          sectors_decoded);

// Variant for containers which store an exact bit length. The final byte may
// contain padding which must not become part of the circular track.
size_t mfm_decode_amiga_track_bits(
    const uint8_t*    track_data,
    size_t            track_bits,
    uint32_t          cylinder,
    uint32_t          head,
    uint8_t*          image_data,
    size_t            image_sector_count,
    bool*             sectors_decoded,
    MFM_Decode_Stats* stats);

#endif
