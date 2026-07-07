/*
 * Prism FFmpeg Plugin - Plugin Registration
 *
 * Implements the Prism plugin interface for the FFmpeg decoder.
 *
 * License: LGPL-2.1
 */

#include "prism_ffmpeg_plugin.h"
#include <prism/prism_plugin.h>
#include <prism/prism_decoder.h>

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>

#include <string.h>
#include <stdlib.h>

/* Forward declarations from ffmpeg_decoder.c */
extern const PrismDecoderFactory g_ffmpeg_decoder_factory;

/* ============================================================================
 * Plugin Information
 * ========================================================================== */

static const char* s_supported_codecs[] = {
    "h264", "hevc", "vp8", "vp9", "av1", "mpeg4", "mpeg2video",
    "h263", "theora", "wmv3", "vc1", "prores", "dnxhd",
    "aac", "mp3", "opus", "vorbis", "flac", "ac3", "eac3", "dts",
    NULL
};

static const char* s_supported_protocols[] = {
    "file", "http", "https", "rtmp", "rtmps", "rtsp", "rtsps",
    "hls", "dash", "mms", "mmsh", "mmst", "udp", "tcp",
    NULL
};

static const char* s_supported_extensions[] = {
    "mp4", "mkv", "webm", "avi", "mov", "wmv", "flv",
    "m3u8", "mpd", "ts", "m4v", "3gp", "ogv",
    "mp3", "m4a", "ogg", "opus", "flac", "wav", "aac",
    NULL
};

static const char* s_supported_mime_types[] = {
    "video/mp4", "video/webm", "video/x-matroska", "video/avi",
    "video/quicktime", "video/x-flv", "video/x-ms-wmv",
    "application/x-mpegURL", "application/dash+xml",
    "video/MP2T", "audio/mpeg", "audio/mp4", "audio/ogg",
    NULL
};

static const PrismDecoderInfo s_decoder_info = {
    .name = "FFmpeg",
    .capabilities = PRISM_DECODER_CAP_VIDEO |
                    PRISM_DECODER_CAP_AUDIO |
                    PRISM_DECODER_CAP_FILE |
                    PRISM_DECODER_CAP_HTTP |
                    PRISM_DECODER_CAP_RTMP |
                    PRISM_DECODER_CAP_RTSP |
                    PRISM_DECODER_CAP_HLS |
                    PRISM_DECODER_CAP_DASH |
                    PRISM_DECODER_CAP_SEEK |
                    PRISM_DECODER_CAP_SPEED |
                    PRISM_DECODER_CAP_LOOP |
                    PRISM_DECODER_CAP_HTTP_HEADERS,
    .codecs = s_supported_codecs,
    .protocols = s_supported_protocols,
    .extensions = s_supported_extensions,
    .mime_types = s_supported_mime_types
};

static const PrismPluginInfo s_plugin_info = {
    .api_version = PRISM_PLUGIN_API_VERSION,
    .type = PRISM_PLUGIN_TYPE_DECODER,
    .name = "FFmpeg Decoder",
    .identifier = PRISM_FFMPEG_PLUGIN_ID,
    .version = PRISM_FFMPEG_PLUGIN_VERSION,
    .description = "FFmpeg-based video decoder with broad codec support",
    .license = "LGPL-2.1",
    .author = "Prism Video",
    .url = "https://github.com/Team-Yoopi/prism-ffmpeg-plugin",
    .priority = PRISM_PLUGIN_PRIORITY_HIGH,
    .capabilities = 0
};

/* ============================================================================
 * Plugin Lifecycle
 * ========================================================================== */

static const PrismPluginInfo* ffmpeg_plugin_get_info(void) {
    return &s_plugin_info;
}

static PrismError ffmpeg_plugin_init(const char* config) {
    (void)config;

    /* Initialize FFmpeg networking */
    avformat_network_init();

    return PRISM_OK;
}

static void ffmpeg_plugin_shutdown(void) {
    avformat_network_deinit();
}

static PrismError ffmpeg_plugin_register(PrismPluginRegistry* registry) {
    if (!registry) {
        return PRISM_ERROR_INVALID_PARAMETER;
    }
    /* Register the FFmpeg decoder factory with the core registry. The generic
     * plugin loader only resolves the four standard exports and invokes this
     * function with the registry, so registration MUST happen here -- the loader
     * has no knowledge of the FFmpeg-specific prism_ffmpeg_get_factory() symbol.
     * Previously this was a no-op that returned PRISM_OK without registering
     * anything, so the plugin loaded but contributed zero decoders.
     */
    return prism_register_decoder(registry, PRISM_FFMPEG_PLUGIN_ID, &g_ffmpeg_decoder_factory);
}

/* ============================================================================
 * Plugin Exports
 * ========================================================================== */

PRISM_PLUGIN_EXPORT const PrismPluginInfo* PRISM_CALL prism_plugin_get_info(void) {
    return ffmpeg_plugin_get_info();
}

PRISM_PLUGIN_EXPORT PrismError PRISM_CALL prism_plugin_init(const char* config) {
    return ffmpeg_plugin_init(config);
}

PRISM_PLUGIN_EXPORT void PRISM_CALL prism_plugin_shutdown(void) {
    ffmpeg_plugin_shutdown();
}

PRISM_PLUGIN_EXPORT PrismError PRISM_CALL prism_plugin_register(PrismPluginRegistry* registry) {
    return ffmpeg_plugin_register(registry);
}

/* ============================================================================
 * Public API
 * ========================================================================== */

PRISM_FFMPEG_API const char* prism_ffmpeg_get_version(void) {
    return av_version_info();
}

PRISM_FFMPEG_API const PrismDecoderFactory* prism_ffmpeg_get_factory(void) {
    return &g_ffmpeg_decoder_factory;
}
