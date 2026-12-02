#ifndef EIGHT_SVX_PLAY_H
#define EIGHT_SVX_PLAY_H

#include <stddef.h>
#include <stdint.h>

/*
 * 8SVX audio playback backend.
 *
 * Wraps the platform audio output. Two Windows backends are provided:
 *   - winmm  (waveOut) -- simple, plays our 16-bit PCM directly.
 *   - WASAPI (Core Audio, shared mode) -- converts our PCM to the engine mix
 *                         format (float32) and resamples to the mix rate with
 *                         cubic interpolation.
 * Both backends build under clang/MSVC (Windows SDK headers) and TinyCC (a
 * hand-written minimal Core Audio subset, see 8svx_wasapi_min.h).
 *
 * The interface is backend-neutral -- it takes raw interleaved 16-bit PCM plus
 * format params -- so an alternative backend (e.g. a different audio API)
 * can provide the same functions without the parser/decoder knowing which one
 * is linked.
 */
typedef enum
{
    EIGHT_SVX_BACKEND_WINMM = 0,
    EIGHT_SVX_BACKEND_WASAPI
} eight_svx_backend_t;

/*
 * Play `sample_count` interleaved 16-bit PCM samples through `backend`,
 * blocking until playback completes. `device_id` selects a winmm output device
 * (ignored by WASAPI, which uses the default endpoint), or a negative value for
 * the system default. Returns ERRORLEVEL_OK on success.
 */
int eight_svx_play_pcm16(eight_svx_backend_t backend, const int16_t* pcm,
                         size_t sample_count, uint32_t sample_rate,
                         int channels, int device_id);

/* Play through the winmm (waveOut) backend. */
int eight_svx_play_pcm16_winmm(const int16_t* pcm, size_t sample_count,
                               uint32_t sample_rate, int channels, int device_id);

/*
 * Play through the WASAPI (Core Audio) backend in shared mode. Converts the
 * samples to the engine mix format (float32) and resamples to the mix rate
 * with cubic interpolation. Returns ERRORLEVEL_OK on success.
 */
int eight_svx_play_pcm16_wasapi(const int16_t* pcm, size_t sample_count,
                                uint32_t sample_rate, int channels);

/* Print the available audio output devices for `backend` to stdout. */
void eight_svx_list_audio_devices(eight_svx_backend_t backend);

/* List winmm (waveOut) output devices. */
void eight_svx_list_audio_devices_winmm(void);

/* List WASAPI (Core Audio) render endpoints. */
void eight_svx_list_audio_devices_wasapi(void);

#endif  // EIGHT_SVX_PLAY_H
