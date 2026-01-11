/*
 * Prism FFmpeg Plugin - Public Header
 *
 * FFmpeg-based decoder plugin for Prism Video Player.
 * Provides broad codec support including H.264, HEVC, VP9, AV1, etc.
 *
 * License: LGPL-2.1 (due to FFmpeg dependency)
 */

#ifndef PRISM_FFMPEG_PLUGIN_H
#define PRISM_FFMPEG_PLUGIN_H

#include <prism/prism_decoder.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Plugin export macro */
#ifdef _WIN32
    #ifdef PRISM_FFMPEG_EXPORTS
        #define PRISM_FFMPEG_API __declspec(dllexport)
    #else
        #define PRISM_FFMPEG_API __declspec(dllimport)
    #endif
#else
    #define PRISM_FFMPEG_API __attribute__((visibility("default")))
#endif

/* Plugin version */
#define PRISM_FFMPEG_PLUGIN_VERSION "1.0.0"

/* Plugin identifier */
#define PRISM_FFMPEG_PLUGIN_ID "com.prism.ffmpeg"

/*
 * Get FFmpeg version string.
 */
PRISM_FFMPEG_API const char* prism_ffmpeg_get_version(void);

/*
 * Get the FFmpeg decoder factory.
 * Can be used to manually create decoders without going through the plugin system.
 */
PRISM_FFMPEG_API const PrismDecoderFactory* prism_ffmpeg_get_factory(void);

#ifdef __cplusplus
}
#endif

#endif /* PRISM_FFMPEG_PLUGIN_H */
