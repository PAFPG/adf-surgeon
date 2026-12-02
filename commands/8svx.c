#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../utils/common.h"
#include "../utils/adf_operations.h"
#include "../utils/color.h"
#include "../utils/constants.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/print.h"
#include "../utils/utils-file.h"
#include "../utils/8svx_parse.h"
#include "command.h"

#define CMD_EIGHT_SVX "8svx"
#ifdef _WIN32
#include "../utils/8svx_play.h"
#define CMD_EIGHT_SVX_PARAMS "<8svx-file|adf> [8svx-path] [--devices] [--no-play] [--amp] [--winmm|--wasapi] [--device=<id>] [--playback-rate=<hz>] [--verbose]"
#define CMD_EIGHT_SVX_PARAMS_VALUES                                          \
    "  8svx-file = path to an Amiga IFF 8SVX audio file\n"                   \
    "  adf = ADF image containing an Amiga IFF 8SVX audio file\n"            \
    "  8svx-path = Amiga path to the 8SVX file inside the ADF\n"             \
    "  --devices = list Windows audio devices and exit\n"                    \
    "  --winmm = play through the winmm/waveOut backend (default)\n"         \
    "  --wasapi = play through the WASAPI (Core Audio) backend\n"            \
    "  --device=<id> = select a winmm audio device (default: WAVE_MAPPER)\n" \
    "  --playback-rate=<hz> = override the sample rate (300-192000 Hz)\n"    \
    "  --no-play = decode and display metadata without playing audio\n"      \
    "  --amp = normalize decoded samples to full amplitude\n"                \
    "  --verbose, -v = display parsed IFF chunk details\n"
#define CMD_EIGHT_SVX_DESC "Inspect and play Amiga IFF 8SVX audio files directly or from an ADF image"
#define CMD_EIGHT_SVX_EXAMPLE                                                             \
    "  show 8svx sample.8svx = display metadata and play the audio\n"                     \
    "  show 8svx disk.adf sounds/sample.8svx = play audio stored in an ADF image\n"       \
    "  show 8svx sample.8svx --wasapi = play through the WASAPI backend\n"                \
    "  show 8svx sample.8svx --no-play --verbose = inspect parsed chunks without audio\n" \
    "  show 8svx sample.8svx --amp = normalize amplitude before playback\n"               \
    "  show 8svx --devices = list available Windows audio devices\n"

static int parse_number_value(const char* value, int minimum, int maximum, int* output) {
    char* end;
    long  parsed;

    if (!value || !*value) return 0;
    parsed = strtol(value, &end, 10);
    if (*end != '\0' || parsed < minimum || parsed > maximum) return 0;
    *output = (int)parsed;
    return 1;
}

#else
#define CMD_EIGHT_SVX_PARAMS "<8svx-file|adf> [8svx-path] [--verbose]"
#define CMD_EIGHT_SVX_PARAMS_VALUES                                      \
    "  8svx-file = path to an Amiga IFF 8SVX audio file\n"               \
    "  adf = standard DD or HD raw ADF containing the file\n"             \
    "  8svx-path = Amiga path to the 8SVX file inside the ADF\n"         \
    "  --verbose, -v = display parsed IFF chunk details\n"
#define CMD_EIGHT_SVX_DESC "Inspect Amiga IFF 8SVX metadata without playing audio"
#define CMD_EIGHT_SVX_EXAMPLE                                                    \
    "  show 8svx sample.8svx --verbose = inspect metadata and IFF chunks\n"      \
    "  show 8svx disk.adf sounds/sample.8svx = inspect a file inside an ADF\n"
#endif

static int execute(int params_count, char* params[]) {
#ifdef _WIN32
    int                 list_devices = check_param(&params_count, params, "--devices");
    int                 no_play = check_param(&params_count, params, "--no-play");
    int                 amp = check_param(&params_count, params, "--amp");
    int                 use_winmm = check_param(&params_count, params, "--winmm");
    int                 use_wasapi = check_param(&params_count, params, "--wasapi");
    eight_svx_backend_t backend = EIGHT_SVX_BACKEND_WINMM;
    int                 device_id = -1;
    int                 playback_rate = 0;
    uint32_t            effective_sample_rate;
    char*               device_value = NULL;
    char*               rate_value = NULL;
    int16_t*            pcm = NULL;
#endif
    mem_buffer_t source = mem_buffer_init();
    ADF_File*    adf = NULL;
    const char*  source_path;
    const char*  eight_svx_path;
    EightSVXData data = {0};
    int          errorlevel = ERRORLEVEL_OK;

#ifdef _WIN32
    if (use_winmm && use_wasapi) {
        log_message(LOG_ERROR, "--winmm and --wasapi are mutually exclusive\n");
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    if (use_wasapi) backend = EIGHT_SVX_BACKEND_WASAPI;
    if (parse_string_argument(params, &params_count, "--device", &device_value) &&
        !parse_number_value(device_value, 0, INT_MAX, &device_id)) {
        log_message(LOG_ERROR, "--device must be a non-negative integer\n");
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    if (parse_string_argument(params, &params_count, "--playback-rate", &rate_value) &&
        !parse_number_value(rate_value, 300, 192000, &playback_rate)) {
        log_message(LOG_ERROR, "--playback-rate must be between 300 and 192000\n");
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    remove_dashed_arguments(&params_count, params);

    if (list_devices) {
        if (params_count != 2) {
            print_command_usage_full(params[0], CMD_EIGHT_SVX, CMD_EIGHT_SVX_PARAMS,
                                     CMD_EIGHT_SVX_PARAMS_VALUES, CMD_EIGHT_SVX_DESC,
                                     CMD_EIGHT_SVX_EXAMPLE);
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        eight_svx_list_audio_devices(backend);
        goto cleanup;
    }
#else
    if (check_param(&params_count, params, "--verbose")) verbose = true;
    if (check_param(&params_count, params, "-v")) verbose = true;
    for (int i = 2; i < params_count; ++i) {
        if (params[i][0] == '-') {
            log_message(LOG_ERROR, "Unsupported 8SVX inspection option: %s\n", params[i]);
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
    }
#endif

    errorlevel = validate_param_count_full(params_count, 3, CMD_EIGHT_SVX,
                                           CMD_EIGHT_SVX_PARAMS,
                                           CMD_EIGHT_SVX_PARAMS_VALUES,
                                           CMD_EIGHT_SVX_DESC,
                                           CMD_EIGHT_SVX_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    source_path = params[2];
    if (is_file_extension_handled_by_image_read(get_file_extension(source_path))) {
        if (params_count != 4) {
            print_command_usage_full(params[0], CMD_EIGHT_SVX, CMD_EIGHT_SVX_PARAMS,
                                     CMD_EIGHT_SVX_PARAMS_VALUES, CMD_EIGHT_SVX_DESC,
                                     CMD_EIGHT_SVX_EXAMPLE);
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        eight_svx_path = params[3];
        adf = image_read(source_path);
        errorlevel = validate_adf(adf, (char*)source_path);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
        if (get_file_to_mem_buffer(adf, (char*)eight_svx_path, &source) != FN_OK ||
            !source.data || source.size == 0) {
            log_message(LOG_ERROR, "8SVX file not found in ADF %s: %s\n", source_path,
                        eight_svx_path);
            errorlevel = ERRORLEVEL_READ_ERROR;
            goto cleanup;
        }
    } else {
        if (params_count != 3) {
            print_command_usage_full(params[0], CMD_EIGHT_SVX, CMD_EIGHT_SVX_PARAMS,
                                     CMD_EIGHT_SVX_PARAMS_VALUES, CMD_EIGHT_SVX_DESC,
                                     CMD_EIGHT_SVX_EXAMPLE);
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        eight_svx_path = source_path;
        source = file_read_binary(eight_svx_path);
        if (!source.data || source.size == 0) {
            log_message(LOG_ERROR, "unable to read 8SVX file %s\n", eight_svx_path);
            errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
            goto cleanup;
        }
    }
    errorlevel = eight_svx_parse(&source, &data);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    eight_svx_print_summary(&data, eight_svx_path);
#ifdef _WIN32
    if (amp) {
        int  peak = eight_svx_normalize_amplitude(&data);
        char value[64];
        if (peak > 0) {
            snprintf(value, sizeof(value), "normalized peak %d to %d", peak, INT8_MAX);
        } else {
            snprintf(value, sizeof(value), "silent samples; normalization skipped");
        }
        print_field_label("Amplitude");
        print_field_string(value, FIELD_LEN, C_DEF, SD_NL);
    }
    effective_sample_rate = playback_rate > 0 ? (uint32_t)playback_rate : data.sample_rate;
    if (playback_rate > 0) {
        char value[32];
        snprintf(value, sizeof(value), "%u Hz", effective_sample_rate);
        print_field_label("Playback rate");
        print_field_string(value, FIELD_LEN, C_DEF, SD_NL);
    }
    print_field_label("Backend");
    print_field_string(backend == EIGHT_SVX_BACKEND_WASAPI ? "WASAPI" : "winmm", FIELD_LEN, C_DEF, SD_NL);
    if (no_play) goto cleanup;

    pcm = eight_svx_to_pcm16(&data);
    if (!pcm) {
        log_message(LOG_ERROR, "unable to allocate 16-bit PCM playback buffer\n");
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }
    printf("Playing... (press ESC or Ctrl+C to stop)\n");
    clear_interrupt();
    errorlevel = eight_svx_play_pcm16(backend, pcm, data.sample_count, effective_sample_rate,
                                      data.channels, device_id);
    if (interrupt_requested()) printf("Playback stopped.\n");
#endif

cleanup:
#ifdef _WIN32
    if (pcm) free(pcm);
    if (device_value) free(device_value);
    if (rate_value) free(rate_value);
#endif
    eight_svx_clear(&data);
    mem_buffer_free(&source);
    if (adf) adf_free(adf);
    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(eight_svx, EIGHT_SVX, 2, true, "show");
