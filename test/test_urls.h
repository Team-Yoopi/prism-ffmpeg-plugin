/*
 * Prism FFmpeg Plugin - Test URL Configuration
 * Streaming Protocol Tests (HLS, DASH, RTSP, RTMP)
 *
 * This file contains test URLs for streaming protocols that require FFmpeg:
 * - HLS (.m3u8) streams
 * - DASH (.mpd) streams
 * - RTSP streams
 * - RTMP streams
 *
 * For direct MP4/WebM files, see the prism-video native player tests.
 * For YouTube/Twitch/Vimeo URLs, see the prism-ytdlp-plugin tests.
 */

#ifndef PRISM_FFMPEG_TEST_URLS_H
#define PRISM_FFMPEG_TEST_URLS_H

/* ============================================================================
 * HLS Test Streams (.m3u8)
 * ============================================================================ */

/* Apple's official HLS test stream - bipbop advanced (multi-bitrate) */
#ifndef PRISM_TEST_HLS_APPLE
#define PRISM_TEST_HLS_APPLE "https://devstreaming-cdn.apple.com/videos/streaming/examples/img_bipbop_adv_example_fmp4/master.m3u8"
#endif

/* Apple basic HLS test stream */
#ifndef PRISM_TEST_HLS_APPLE_BASIC
#define PRISM_TEST_HLS_APPLE_BASIC "https://devstreaming-cdn.apple.com/videos/streaming/examples/bipbop_4x3/bipbop_4x3_variant.m3u8"
#endif

/* Note: Akamai and Bitmovin test streams have been removed as they are no longer publicly accessible */

/* Mux Video test stream */
#ifndef PRISM_TEST_HLS_MUX
#define PRISM_TEST_HLS_MUX "https://stream.mux.com/VZtzUzGRv02OhRnZCxcNg49OilvolTqdnFLEqBsTwaxU.m3u8"
#endif

/* ============================================================================
 * RTSP Test Streams
 * ============================================================================
 * Note: Public RTSP test servers are rare and often unreliable.
 * The Wowza demo server has been removed as it's no longer accessible.
 */

/* ============================================================================
 * RTMP Test Streams
 * ============================================================================
 * Note: Public RTMP test servers are rare. These require running your own server.
 */

/* Local RTMP server (placeholder - requires local server) */
#ifndef PRISM_TEST_RTMP_LOCAL
#define PRISM_TEST_RTMP_LOCAL "rtmp://localhost/live/stream"
#endif

/* ============================================================================
 * Direct Video URLs (for codec testing)
 * ============================================================================
 * These test FFmpeg's ability to decode various codecs
 */

/* Sintel - H.264/AAC (same as native test, verifies FFmpeg works too) */
#ifndef PRISM_TEST_MP4_H264
#define PRISM_TEST_MP4_H264 "https://media.w3.org/2010/05/sintel/trailer_hd.mp4"
#endif

/* Tears of Steel - smaller test file */
#ifndef PRISM_TEST_MP4_SMALL
#define PRISM_TEST_MP4_SMALL "https://media.w3.org/2010/05/video/movie_300.mp4"
#endif

#endif /* PRISM_FFMPEG_TEST_URLS_H */
