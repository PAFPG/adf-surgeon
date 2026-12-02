#include "8svx_play.h"

#include <conio.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <windows.h>
#include <mmsystem.h>

#include "common.h"
#include "globals.h"
#include "logs.h"
#include "../commands/command.h"

/*
 * Should playback stop now? True if Ctrl+C was pressed (global interrupt flag,
 * set by the console handler installed in main) or ESC is waiting in the console
 * input buffer. Draining the ESC keeps it from leaking to the shell afterwards.
 */
static int playback_stop_requested(void) {
    if (interrupt_requested()) return 1;
    while (_kbhit()) {
        if (_getch() == 27 /* ESC */) return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------------- */
/* winmm (waveOut) backend                                                   */
/* ------------------------------------------------------------------------- */

int eight_svx_play_pcm16_winmm(const int16_t* pcm, size_t sample_count,
                               uint32_t sample_rate, int channels, int device_id) {
    WAVEFORMATEX format;
    WAVEHDR      header;
    HWAVEOUT     wave_out = NULL;
    MMRESULT     result;

    if (sample_count > UINT32_MAX / sizeof(*pcm)) {
        log_message(LOG_ERROR, "8SVX sample data is too large for Windows playback\n");
        return ERRORLEVEL_COMMAND_ERROR;
    }
    memset(&format, 0, sizeof(format));
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = (WORD)channels;
    format.nSamplesPerSec = sample_rate;
    format.wBitsPerSample = 16;
    format.nBlockAlign = (WORD)(format.nChannels * format.wBitsPerSample / 8);
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;

    result = waveOutOpen(&wave_out, device_id >= 0 ? (UINT)device_id : WAVE_MAPPER,
                         &format, 0, 0, CALLBACK_NULL);
    if (result != MMSYSERR_NOERROR) {
        log_message(LOG_ERROR, "waveOutOpen failed (%u)\n", result);
        return ERRORLEVEL_COMMAND_ERROR;
    }

    memset(&header, 0, sizeof(header));
    header.lpData = (LPSTR)pcm;
    header.dwBufferLength = (DWORD)(sample_count * sizeof(*pcm));
    result = waveOutPrepareHeader(wave_out, &header, sizeof(header));
    if (result != MMSYSERR_NOERROR) {
        log_message(LOG_ERROR, "waveOutPrepareHeader failed (%u)\n", result);
        waveOutClose(wave_out);
        return ERRORLEVEL_COMMAND_ERROR;
    }
    result = waveOutWrite(wave_out, &header, sizeof(header));
    if (result != MMSYSERR_NOERROR) {
        log_message(LOG_ERROR, "waveOutWrite failed (%u)\n", result);
        waveOutUnprepareHeader(wave_out, &header, sizeof(header));
        waveOutClose(wave_out);
        return ERRORLEVEL_COMMAND_ERROR;
    }
    while ((header.dwFlags & WHDR_DONE) == 0) {
        if (playback_stop_requested()) {
            /* Reset flushes the queued buffer and marks the header done. */
            waveOutReset(wave_out);
            break;
        }
        Sleep(10);
    }
    waveOutUnprepareHeader(wave_out, &header, sizeof(header));
    waveOutClose(wave_out);
    return ERRORLEVEL_OK;
}

/* ------------------------------------------------------------------------- */
/* WASAPI (Core Audio, shared mode) backend                                  */
/*                                                                           */
/* Works under both clang/MSVC (real Windows SDK headers) and TinyCC (our    */
/* hand-written minimal Core Audio subset in 8svx_wasapi_min.h). All COM     */
/* GUIDs are defined locally so we depend only on -lole32, which the build   */
/* already links.                                                            */
/* ------------------------------------------------------------------------- */

#include "8svx_wasapi_min.h"

/* Core Audio GUIDs, defined locally so we do not depend on a uuid import lib. */
static const CLSID CLSID_MMDeviceEnumerator_local =
    {0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
static const IID IID_IMMDeviceEnumerator_local =
    {0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}};
static const IID IID_IAudioClient_local =
    {0x1CB9AD4C, 0xDBFA, 0x4C32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}};
static const IID IID_IAudioRenderClient_local =
    {0xF294ACFC, 0x3146, 0x4483, {0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2}};
/* KSDATAFORMAT_SUBTYPE_IEEE_FLOAT, from ksmedia.h (avoids a ksuser import lib). */
static const GUID KSDATAFORMAT_SUBTYPE_IEEE_FLOAT_local =
    {0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71}};
/* PKEY_Device_FriendlyName, from functiondiscoverykeys_devpkey.h. */
static const EIGHT_SVX_PROPERTYKEY PKEY_Device_FriendlyName_local =
    {{0xA45C254E, 0xDF1C, 0x4EFD, {0x80, 0x20, 0x67, 0xD1, 0x46, 0xA8, 0x50, 0xE0}}, 14};

/* Is `format` (or its WAVEFORMATEXTENSIBLE sub-format) 32-bit IEEE float? */
static int mix_format_is_float(const WAVEFORMATEX* format) {
    if (format->wFormatTag == WAVE_FORMAT_IEEE_FLOAT) return 1;
    if (format->wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
        format->cbSize >= sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX)) {
        const WAVEFORMATEXTENSIBLE* ext = (const WAVEFORMATEXTENSIBLE*)format;
        return IsEqualGUID(&ext->SubFormat, &KSDATAFORMAT_SUBTYPE_IEEE_FLOAT_local);
    }
    return 0;
}

/*
 * Fetch source frame `index` of channel `channel` as a normalized [-1,1]
 * sample, clamping the index to the valid range (edge-extend at boundaries).
 */
static double src_sample(const int16_t* pcm, size_t src_frames, int src_channels,
                         ptrdiff_t index, int channel) {
    size_t clamped;
    if (index < 0) {
        clamped = 0;
    } else if ((size_t)index >= src_frames) {
        clamped = src_frames - 1;
    } else {
        clamped = (size_t)index;
    }
    return pcm[clamped * (size_t)src_channels + channel] / 32768.0;
}

/*
 * Resample and channel-map our source PCM into the engine mix rate/channel
 * layout, writing `frames` interleaved float frames into `dest`. `pos` is the
 * running fractional source-sample cursor (in source frames), advanced by this
 * call; the caller keeps it across buffer fills so successive chunks stay
 * phase-continuous. Uses 4-point Catmull-Rom cubic interpolation, which tracks
 * the signal's curvature and so aliases far less than linear interpolation.
 */
static void render_float_frames(float* dest, UINT32 frames, int mix_channels,
                                const int16_t* pcm, size_t src_frames, int src_channels,
                                double rate_ratio, double* pos) {
    UINT32 i;
    int    c;
    for (i = 0; i < frames; i++) {
        double    src_pos = *pos;
        ptrdiff_t idx1 = (ptrdiff_t)src_pos;
        double    t = src_pos - (double)idx1;
        double    t2 = t * t;
        double    t3 = t2 * t;

        for (c = 0; c < mix_channels; c++) {
            /* Map mix channel -> source channel (duplicate mono, clamp extra). */
            int    sc = c < src_channels ? c : src_channels - 1;
            double p0 = src_sample(pcm, src_frames, src_channels, idx1 - 1, sc);
            double p1 = src_sample(pcm, src_frames, src_channels, idx1, sc);
            double p2 = src_sample(pcm, src_frames, src_channels, idx1 + 1, sc);
            double p3 = src_sample(pcm, src_frames, src_channels, idx1 + 2, sc);
            /* Catmull-Rom spline through p1..p2, tangents from p0/p3. */
            double value = 0.5 * ((2.0 * p1) +
                                  (-p0 + p2) * t +
                                  (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * t2 +
                                  (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * t3);
            if (value > 1.0) value = 1.0;
            if (value < -1.0) value = -1.0;
            dest[(size_t)i * mix_channels + c] = (float)value;
        }
        *pos += rate_ratio;
    }
}

static int wasapi_fail(const char* what, HRESULT hr) {
    log_message(LOG_ERROR, "WASAPI %s failed (hr=0x%08lx)\n", what, (unsigned long)hr);
    return ERRORLEVEL_COMMAND_ERROR;
}

int eight_svx_play_pcm16_wasapi(const int16_t* pcm, size_t sample_count,
                                uint32_t sample_rate, int channels) {
    IMMDeviceEnumerator* enumerator = NULL;
    IMMDevice*           device = NULL;
    IAudioClient*        audio_client = NULL;
    IAudioRenderClient*  render_client = NULL;
    WAVEFORMATEX*        mix_format = NULL;
    UINT32               buffer_frames = 0;
    HRESULT              hr;
    int                  errorlevel = ERRORLEVEL_OK;
    int                  com_initialized = 0;
    int                  mix_channels;
    double               rate_ratio;
    double               src_pos = 0.0;
    size_t               src_frames;
    const REFERENCE_TIME requested_duration = 2000000; /* 200 ms, 100-ns units */

    if (channels <= 0) channels = 1;
    src_frames = sample_count / (size_t)channels;
    if (src_frames == 0) {
        log_message(LOG_ERROR, "no 8SVX frames to play\n");
        return ERRORLEVEL_COMMAND_ERROR;
    }

    hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (FAILED(hr)) return wasapi_fail("CoInitializeEx", hr);
    com_initialized = 1;

    hr = CoCreateInstance(&CLSID_MMDeviceEnumerator_local, NULL, CLSCTX_ALL,
                          &IID_IMMDeviceEnumerator_local, (void**)&enumerator);
    if (FAILED(hr)) {
        errorlevel = wasapi_fail("CoCreateInstance", hr);
        goto cleanup;
    }

    hr = IMMDeviceEnumerator_GetDefaultAudioEndpoint(enumerator, eRender, eConsole, &device);
    if (FAILED(hr)) {
        errorlevel = wasapi_fail("GetDefaultAudioEndpoint", hr);
        goto cleanup;
    }

    hr = IMMDevice_Activate(device, &IID_IAudioClient_local, CLSCTX_ALL, NULL,
                            (void**)&audio_client);
    if (FAILED(hr)) {
        errorlevel = wasapi_fail("Activate(IAudioClient)", hr);
        goto cleanup;
    }

    hr = IAudioClient_GetMixFormat(audio_client, &mix_format);
    if (FAILED(hr)) {
        errorlevel = wasapi_fail("GetMixFormat", hr);
        goto cleanup;
    }

    if (!mix_format_is_float(mix_format)) {
        log_message(LOG_ERROR, "WASAPI mix format is not 32-bit float; unsupported\n");
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }
    mix_channels = mix_format->nChannels;
    /* Source frames advanced per output frame = src_rate / mix_rate. */
    rate_ratio = (double)sample_rate / (double)mix_format->nSamplesPerSec;

    hr = IAudioClient_Initialize(audio_client, AUDCLNT_SHAREMODE_SHARED, 0,
                                 requested_duration, 0, mix_format, NULL);
    if (FAILED(hr)) {
        errorlevel = wasapi_fail("Initialize", hr);
        goto cleanup;
    }

    hr = IAudioClient_GetBufferSize(audio_client, &buffer_frames);
    if (FAILED(hr)) {
        errorlevel = wasapi_fail("GetBufferSize", hr);
        goto cleanup;
    }

    hr = IAudioClient_GetService(audio_client, &IID_IAudioRenderClient_local,
                                 (void**)&render_client);
    if (FAILED(hr)) {
        errorlevel = wasapi_fail("GetService(IAudioRenderClient)", hr);
        goto cleanup;
    }

    hr = IAudioClient_Start(audio_client);
    if (FAILED(hr)) {
        errorlevel = wasapi_fail("Start", hr);
        goto cleanup;
    }

    /* Render loop: keep the endpoint buffer topped up until all source frames
     * have been consumed, then drain the remaining queued audio. */
    for (;;) {
        UINT32 padding = 0;
        UINT32 available;
        BYTE*  data = NULL;

        if (playback_stop_requested()) break;

        if ((size_t)src_pos >= src_frames) {
            /* Everything queued; wait for the endpoint to drain, then stop. */
            hr = IAudioClient_GetCurrentPadding(audio_client, &padding);
            if (FAILED(hr) || padding == 0) break;
            Sleep(10);
            continue;
        }

        hr = IAudioClient_GetCurrentPadding(audio_client, &padding);
        if (FAILED(hr)) {
            errorlevel = wasapi_fail("GetCurrentPadding", hr);
            break;
        }

        available = buffer_frames - padding;
        if (available == 0) {
            Sleep(10);
            continue;
        }

        hr = IAudioRenderClient_GetBuffer(render_client, available, &data);
        if (FAILED(hr)) {
            errorlevel = wasapi_fail("GetBuffer", hr);
            break;
        }

        render_float_frames((float*)data, available, mix_channels,
                            pcm, src_frames, channels, rate_ratio, &src_pos);

        hr = IAudioRenderClient_ReleaseBuffer(render_client, available, 0);
        if (FAILED(hr)) {
            errorlevel = wasapi_fail("ReleaseBuffer", hr);
            break;
        }
    }

    IAudioClient_Stop(audio_client);

cleanup:
    if (mix_format) CoTaskMemFree(mix_format);
    if (render_client) IAudioRenderClient_Release(render_client);
    if (audio_client) IAudioClient_Release(audio_client);
    if (device) IMMDevice_Release(device);
    if (enumerator) IMMDeviceEnumerator_Release(enumerator);
    if (com_initialized) CoUninitialize();
    return errorlevel;
}

/*
 * Copy the friendly name of `device` into `out` (console code page). Returns 1
 * on success, 0 if the name could not be read.
 */
static int endpoint_friendly_name(IMMDevice* device, char* out, size_t out_size) {
    IPropertyStore* store = NULL;
    PROPVARIANT     name;
    int             ok = 0;

    if (FAILED(IMMDevice_OpenPropertyStore(device, STGM_READ, &store))) return 0;
    PropVariantInit(&name);
    if (SUCCEEDED(IPropertyStore_GetValue(store, &PKEY_Device_FriendlyName_local, &name)) &&
        name.vt == VT_LPWSTR &&
        WideCharToMultiByte(GetConsoleOutputCP(), 0, name.pwszVal, -1,
                            out, (int)out_size, NULL, NULL) > 0) {
        ok = 1;
    }
    PropVariantClear(&name);
    IPropertyStore_Release(store);
    return ok;
}

void eight_svx_list_audio_devices_wasapi(void) {
    IMMDeviceEnumerator* enumerator = NULL;
    IMMDeviceCollection* collection = NULL;
    IMMDevice*           default_device = NULL;
    UINT                 count = 0;
    UINT                 i;
    HRESULT              hr;
    int                  com_initialized = 0;

    hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (FAILED(hr)) {
        wasapi_fail("CoInitializeEx", hr);
        return;
    }
    com_initialized = 1;

    hr = CoCreateInstance(&CLSID_MMDeviceEnumerator_local, NULL, CLSCTX_ALL,
                          &IID_IMMDeviceEnumerator_local, (void**)&enumerator);
    if (FAILED(hr)) {
        wasapi_fail("CoCreateInstance", hr);
        goto cleanup;
    }

    hr = IMMDeviceEnumerator_EnumAudioEndpoints(enumerator, eRender, DEVICE_STATE_ACTIVE,
                                                &collection);
    if (FAILED(hr)) {
        wasapi_fail("EnumAudioEndpoints", hr);
        goto cleanup;
    }

    IMMDeviceCollection_GetCount(collection, &count);
    printf("WASAPI render endpoints: %u\n", count);
    for (i = 0; i < count; i++) {
        IMMDevice* device = NULL;
        if (SUCCEEDED(IMMDeviceCollection_Item(collection, i, &device))) {
            char buffer[256];
            if (endpoint_friendly_name(device, buffer, sizeof(buffer))) {
                printf("  %u: %s\n", i, buffer);
            } else {
                printf("  %u: (name unavailable)\n", i);
            }
            IMMDevice_Release(device);
        }
    }

    if (SUCCEEDED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(enumerator, eRender, eConsole,
                                                              &default_device))) {
        char buffer[256];
        if (endpoint_friendly_name(default_device, buffer, sizeof(buffer))) {
            printf("  default: %s\n", buffer);
        } else {
            printf("  default: (name unavailable)\n");
        }
        IMMDevice_Release(default_device);
    }

cleanup:
    if (collection) IMMDeviceCollection_Release(collection);
    if (enumerator) IMMDeviceEnumerator_Release(enumerator);
    if (com_initialized) CoUninitialize();
}

/* ------------------------------------------------------------------------- */
/* Backend dispatch + device listing                                         */
/* ------------------------------------------------------------------------- */

int eight_svx_play_pcm16(eight_svx_backend_t backend, const int16_t* pcm,
                         size_t sample_count, uint32_t sample_rate,
                         int channels, int device_id) {
    if (backend == EIGHT_SVX_BACKEND_WASAPI) {
        return eight_svx_play_pcm16_wasapi(pcm, sample_count, sample_rate, channels);
    }
    return eight_svx_play_pcm16_winmm(pcm, sample_count, sample_rate, channels, device_id);
}

void eight_svx_list_audio_devices_winmm(void) {
    UINT count = waveOutGetNumDevs();
    UINT device_index;

    printf("Audio devices: %u\n", count);
    for (device_index = 0; device_index < count; device_index++) {
        WAVEOUTCAPSA capabilities;
        MMRESULT     result = waveOutGetDevCapsA(device_index, &capabilities, sizeof(capabilities));
        if (result == MMSYSERR_NOERROR) {
            printf("  %u: %s\n", device_index, capabilities.szPname);
        } else {
            printf("  %u: unavailable (error %u)\n", device_index, result);
        }
    }
    printf("  WAVE_MAPPER: Windows default device\n");
}

void eight_svx_list_audio_devices(eight_svx_backend_t backend) {
    if (backend == EIGHT_SVX_BACKEND_WASAPI) {
        eight_svx_list_audio_devices_wasapi();
    } else {
        eight_svx_list_audio_devices_winmm();
    }
}
