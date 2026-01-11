/*
 * Prism FFmpeg Plugin - Legacy API Compatibility Layer
 *
 * Provides backwards compatibility with the old direct API
 * for Unity and other consumers that haven't migrated to
 * the new factory/vtable pattern.
 *
 * License: LGPL-2.1
 */

#include "prism_ffmpeg_plugin.h"
#include <prism/prism_decoder.h>
#include <stdlib.h>
#include <string.h>

/* Get the factory */
extern const PrismDecoderFactory g_ffmpeg_decoder_factory;

/* ============================================================================
 * Legacy Initialization
 * ========================================================================== */

PRISM_FFMPEG_API int prism_init(void) {
    /* Handled by plugin system, but kept for compat */
    return 0;
}

PRISM_FFMPEG_API void prism_shutdown(void) {
    /* Handled by plugin system */
}

/* Note: prism_get_version is in prism_core, use prism_ffmpeg_get_version instead */

/* ============================================================================
 * Legacy Player Lifecycle
 * ========================================================================== */

PRISM_FFMPEG_API void* prism_player_create(void) {
    return (void*)g_ffmpeg_decoder_factory.create();
}

PRISM_FFMPEG_API void prism_player_destroy(void* player) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (decoder && decoder->vtable && decoder->vtable->destroy) {
        decoder->vtable->destroy(decoder);
    }
}

/* ============================================================================
 * Legacy Media Control
 * ========================================================================== */

PRISM_FFMPEG_API int prism_player_open(void* player, const char* url) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->open) {
        return -1;
    }
    return (int)decoder->vtable->open(decoder, url, NULL);
}

PRISM_FFMPEG_API int prism_player_open_with_options(void* player, const char* url, const char* options) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->open) {
        return -1;
    }

    /* Parse options string into PrismDecoderOpenOptions */
    PrismDecoderOpenOptions opts;
    prism_decoder_options_init(&opts);
    opts.http_headers = options;

    return (int)decoder->vtable->open(decoder, url, &opts);
}

PRISM_FFMPEG_API void prism_player_close(void* player) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (decoder && decoder->vtable && decoder->vtable->close) {
        decoder->vtable->close(decoder);
    }
}

PRISM_FFMPEG_API int prism_player_play(void* player) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->play) {
        return -1;
    }
    return (int)decoder->vtable->play(decoder);
}

PRISM_FFMPEG_API int prism_player_pause(void* player) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->pause) {
        return -1;
    }
    return (int)decoder->vtable->pause(decoder);
}

PRISM_FFMPEG_API int prism_player_stop(void* player) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->stop) {
        return -1;
    }
    return (int)decoder->vtable->stop(decoder);
}

PRISM_FFMPEG_API int prism_player_seek(void* player, double position_seconds) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->seek) {
        return -1;
    }
    return (int)decoder->vtable->seek(decoder, position_seconds);
}

/* ============================================================================
 * Legacy State and Info
 * ========================================================================== */

PRISM_FFMPEG_API int prism_player_get_state(void* player) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->get_state) {
        return 0; /* Idle */
    }
    return (int)decoder->vtable->get_state(decoder);
}

PRISM_FFMPEG_API int prism_player_get_error(void* player) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->get_error) {
        return 0;
    }
    return (int)decoder->vtable->get_error(decoder);
}

PRISM_FFMPEG_API const char* prism_player_get_error_message(void* player) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->get_error_message) {
        return "Unknown error";
    }
    return decoder->vtable->get_error_message(decoder);
}

PRISM_FFMPEG_API bool prism_player_has_video(void* player) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->has_video) {
        return false;
    }
    return decoder->vtable->has_video(decoder);
}

PRISM_FFMPEG_API bool prism_player_has_audio(void* player) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->has_audio) {
        return false;
    }
    return decoder->vtable->has_audio(decoder);
}

/* Legacy video info structure (matches Unity expectations) */
typedef struct LegacyVideoInfo {
    int width;
    int height;
    double fps;
    double duration;
    int64_t totalFrames;
    int pixelFormat;
    bool isLive;
    const char* codecName;
} LegacyVideoInfo;

/* Legacy audio info structure */
typedef struct LegacyAudioInfo {
    int sampleRate;
    int channels;
    int bitsPerSample;
    double duration;
    const char* codecName;
} LegacyAudioInfo;

PRISM_FFMPEG_API bool prism_player_get_video_info(void* player, LegacyVideoInfo* info) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->get_video_info || !info) {
        return false;
    }

    PrismVideoInfo native_info;
    if (!decoder->vtable->get_video_info(decoder, &native_info)) {
        return false;
    }

    info->width = native_info.width;
    info->height = native_info.height;
    info->fps = native_info.fps;
    info->duration = native_info.duration;
    info->totalFrames = native_info.total_frames;
    info->pixelFormat = (int)native_info.pixel_format;
    info->isLive = native_info.is_live;
    info->codecName = native_info.codec_name;

    return true;
}

PRISM_FFMPEG_API bool prism_player_get_audio_info(void* player, LegacyAudioInfo* info) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->get_audio_info || !info) {
        return false;
    }

    PrismAudioInfo native_info;
    if (!decoder->vtable->get_audio_info(decoder, &native_info)) {
        return false;
    }

    info->sampleRate = native_info.sample_rate;
    info->channels = native_info.channels;
    info->bitsPerSample = native_info.bits_per_sample;
    info->duration = native_info.duration;
    info->codecName = native_info.codec_name;

    return true;
}

PRISM_FFMPEG_API double prism_player_get_position(void* player) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->get_position) {
        return 0.0;
    }
    return decoder->vtable->get_position(decoder);
}

PRISM_FFMPEG_API double prism_player_get_duration(void* player) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->get_duration) {
        return 0.0;
    }
    return decoder->vtable->get_duration(decoder);
}

PRISM_FFMPEG_API bool prism_player_is_live(void* player) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->is_live) {
        return false;
    }
    return decoder->vtable->is_live(decoder);
}

/* ============================================================================
 * Legacy Frame Access
 * ========================================================================== */

PRISM_FFMPEG_API int prism_player_update(void* player, double delta_time) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->update) {
        return -1;
    }
    return decoder->vtable->update(decoder, delta_time);
}

PRISM_FFMPEG_API void* prism_player_get_video_frame(void* player, int* out_width, int* out_height, int* out_stride) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->get_video_frame) {
        if (out_width) *out_width = 0;
        if (out_height) *out_height = 0;
        if (out_stride) *out_stride = 0;
        return NULL;
    }

    const PrismVideoFrame* frame = decoder->vtable->get_video_frame(decoder);
    if (!frame || !frame->data) {
        if (out_width) *out_width = 0;
        if (out_height) *out_height = 0;
        if (out_stride) *out_stride = 0;
        return NULL;
    }

    if (out_width) *out_width = frame->width;
    if (out_height) *out_height = frame->height;
    if (out_stride) *out_stride = frame->stride;

    return frame->data;
}

PRISM_FFMPEG_API double prism_player_get_video_pts(void* player) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->get_video_frame) {
        return 0.0;
    }

    const PrismVideoFrame* frame = decoder->vtable->get_video_frame(decoder);
    return frame ? frame->pts : 0.0;
}

/* ============================================================================
 * Legacy Audio Access
 * ========================================================================== */

PRISM_FFMPEG_API int prism_player_get_audio_samples(void* player, void* buffer, int max_samples) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->get_audio_samples) {
        return 0;
    }
    return decoder->vtable->get_audio_samples(decoder, (float*)buffer, max_samples);
}

PRISM_FFMPEG_API int prism_player_get_audio_sample_rate(void* player) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->get_audio_sample_rate) {
        return 0;
    }
    return decoder->vtable->get_audio_sample_rate(decoder);
}

PRISM_FFMPEG_API void prism_player_set_audio_sample_rate(void* player, int sample_rate) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (decoder && decoder->vtable && decoder->vtable->set_audio_sample_rate) {
        decoder->vtable->set_audio_sample_rate(decoder, sample_rate);
    }
}

PRISM_FFMPEG_API int prism_player_get_audio_channels(void* player) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->get_audio_channels) {
        return 0;
    }
    return decoder->vtable->get_audio_channels(decoder);
}

/* ============================================================================
 * Legacy Settings
 * ========================================================================== */

PRISM_FFMPEG_API void prism_player_set_loop(void* player, bool loop) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (decoder && decoder->vtable && decoder->vtable->set_loop) {
        decoder->vtable->set_loop(decoder, loop);
    }
}

PRISM_FFMPEG_API bool prism_player_get_loop(void* player) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->get_loop) {
        return false;
    }
    return decoder->vtable->get_loop(decoder);
}

PRISM_FFMPEG_API void prism_player_set_speed(void* player, float speed) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (decoder && decoder->vtable && decoder->vtable->set_speed) {
        decoder->vtable->set_speed(decoder, speed);
    }
}

PRISM_FFMPEG_API float prism_player_get_speed(void* player) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->get_speed) {
        return 1.0f;
    }
    return decoder->vtable->get_speed(decoder);
}

PRISM_FFMPEG_API void prism_player_set_volume(void* player, float volume) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (decoder && decoder->vtable && decoder->vtable->set_volume) {
        decoder->vtable->set_volume(decoder, volume);
    }
}

PRISM_FFMPEG_API float prism_player_get_volume(void* player) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (!decoder || !decoder->vtable || !decoder->vtable->get_volume) {
        return 1.0f;
    }
    return decoder->vtable->get_volume(decoder);
}

PRISM_FFMPEG_API void prism_player_set_hardware_acceleration(void* player, bool enabled) {
    (void)player;
    (void)enabled;
    /* Hardware acceleration is configured via open options in new API */
}

/* ============================================================================
 * Legacy Callbacks (Stubs)
 * ========================================================================== */

PRISM_FFMPEG_API void prism_set_log_callback(void* callback) {
    (void)callback;
    /* Log callbacks handled differently in new API */
}

PRISM_FFMPEG_API void prism_player_set_video_callback(void* player, void* callback, void* user_data) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (decoder && decoder->vtable && decoder->vtable->set_video_callback) {
        decoder->vtable->set_video_callback(decoder, (PrismVideoFrameCallback)callback, user_data);
    }
}

PRISM_FFMPEG_API void prism_player_set_audio_callback(void* player, void* callback, void* user_data) {
    PrismDecoder* decoder = (PrismDecoder*)player;
    if (decoder && decoder->vtable && decoder->vtable->set_audio_callback) {
        decoder->vtable->set_audio_callback(decoder, (PrismAudioSamplesCallback)callback, user_data);
    }
}
