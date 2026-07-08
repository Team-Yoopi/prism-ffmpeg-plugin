/*
 * Prism FFmpeg Plugin - Decoder Implementation
 *
 * FFmpeg-based video/audio decoder implementing the PrismDecoder interface.
 *
 * License: LGPL-2.1
 */

#include "prism_ffmpeg_plugin.h"
#include <prism/prism_decoder.h>

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/time.h>
#include <libswscale/swscale.h>
#include <libswresample/swresample.h>

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#include <unistd.h>
#endif

/* ============================================================================
 * Internal Structures
 * ========================================================================== */

#define VIDEO_QUEUE_SIZE 8

typedef struct {
    uint8_t* data;
    int width;
    int height;
    int stride;
    double pts;
    bool valid;
} VideoFrameEntry;

typedef struct FFmpegDecoder {
    /* Base decoder structure - MUST be first */
    PrismDecoder base;

    /* FFmpeg contexts */
    AVFormatContext* format_ctx;
    AVCodecContext* video_codec_ctx;
    AVCodecContext* audio_codec_ctx;
    struct SwsContext* sws_ctx;
    struct SwrContext* swr_ctx;

    /* Stream indices */
    int video_stream_idx;
    int audio_stream_idx;

    /* Frames and packets */
    AVFrame* frame;
    AVFrame* rgb_frame;
    AVPacket* packet;
    uint8_t* video_buffer;
    int video_buffer_size;

    /* Video frame queue */
    VideoFrameEntry video_queue[VIDEO_QUEUE_SIZE];
    int video_queue_write;
    int video_queue_read;
    int video_queue_count;

    /* Current display frame */
    PrismVideoFrame current_frame;
    uint8_t* display_buffer;
    bool display_ready;

    /* Audio ring buffer */
    float* audio_buffer;
    int audio_buffer_size;
    int audio_write_pos;
    int audio_read_pos;
    int audio_available;

    /* State */
    PrismState state;
    PrismError last_error;
    char error_message[256];

    /* Playback clock */
    int64_t playback_start_time;
    double start_pts;
    double current_pts;
    double video_pts;
    double audio_pts;
    double duration;
    double video_time_base;
    double audio_time_base;
    double frame_duration;
    bool is_live;
    bool loop;
    float speed;
    float volume;

    /* Output settings */
    PrismPixelFormat output_format;
    bool use_hw_accel;
    int output_sample_rate;

    /* Frame info */
    int video_width;
    int video_height;
    int video_stride;
    bool first_frame_decoded;
    bool first_frame_displayed;
    int64_t last_frame_display_time;

    /* Callbacks */
    PrismVideoFrameCallback video_callback;
    void* video_callback_user_data;
    PrismAudioSamplesCallback audio_callback;
    void* audio_callback_user_data;
    PrismStateCallback state_callback;
    void* state_callback_user_data;
    PrismErrorCallback error_callback;
    void* error_callback_user_data;

    /* Decoder thread */
#ifdef _WIN32
    HANDLE decoder_thread;
    HANDLE stop_event;
    CRITICAL_SECTION queue_lock;
    CRITICAL_SECTION state_lock;
#else
    pthread_t decoder_thread;
    bool stop_requested;
    pthread_mutex_t queue_lock;
    pthread_mutex_t state_lock;
#endif
    bool decoder_running;

} FFmpegDecoder;

/* ============================================================================
 * Forward Declarations
 * ========================================================================== */

static void ffmpeg_destroy(PrismDecoder* decoder);
static PrismError ffmpeg_open(PrismDecoder* decoder, const char* url, const PrismDecoderOpenOptions* options);
static void ffmpeg_close(PrismDecoder* decoder);
static PrismError ffmpeg_play(PrismDecoder* decoder);
static PrismError ffmpeg_pause(PrismDecoder* decoder);
static PrismError ffmpeg_stop(PrismDecoder* decoder);
static PrismError ffmpeg_seek(PrismDecoder* decoder, double position_seconds);
static PrismState ffmpeg_get_state(PrismDecoder* decoder);
static PrismError ffmpeg_get_error(PrismDecoder* decoder);
static const char* ffmpeg_get_error_message(PrismDecoder* decoder);
static bool ffmpeg_has_video(PrismDecoder* decoder);
static bool ffmpeg_has_audio(PrismDecoder* decoder);
static bool ffmpeg_get_video_info(PrismDecoder* decoder, PrismVideoInfo* info);
static bool ffmpeg_get_audio_info(PrismDecoder* decoder, PrismAudioInfo* info);
static double ffmpeg_get_position(PrismDecoder* decoder);
static double ffmpeg_get_duration(PrismDecoder* decoder);
static bool ffmpeg_is_live(PrismDecoder* decoder);
static bool ffmpeg_is_hardware_accelerated(PrismDecoder* decoder);
static int ffmpeg_update(PrismDecoder* decoder, double delta_time);
static const PrismVideoFrame* ffmpeg_get_video_frame(PrismDecoder* decoder);
static int ffmpeg_get_audio_samples(PrismDecoder* decoder, float* buffer, int max_samples);
static int ffmpeg_get_audio_sample_rate(PrismDecoder* decoder);
static int ffmpeg_get_audio_channels(PrismDecoder* decoder);
static void ffmpeg_set_loop(PrismDecoder* decoder, bool loop);
static bool ffmpeg_get_loop(PrismDecoder* decoder);
static void ffmpeg_set_speed(PrismDecoder* decoder, float speed);
static float ffmpeg_get_speed(PrismDecoder* decoder);
static void ffmpeg_set_volume(PrismDecoder* decoder, float volume);
static float ffmpeg_get_volume(PrismDecoder* decoder);
static void ffmpeg_set_audio_sample_rate(PrismDecoder* decoder, int sample_rate);
static void ffmpeg_set_video_callback(PrismDecoder* decoder, PrismVideoFrameCallback callback, void* user_data);
static void ffmpeg_set_audio_callback(PrismDecoder* decoder, PrismAudioSamplesCallback callback, void* user_data);
static void ffmpeg_set_state_callback(PrismDecoder* decoder, PrismStateCallback callback, void* user_data);
static void ffmpeg_set_error_callback(PrismDecoder* decoder, PrismErrorCallback callback, void* user_data);

/* ============================================================================
 * VTable Definition
 * ========================================================================== */

static const PrismDecoderVTable s_ffmpeg_vtable = {
    .destroy = ffmpeg_destroy,
    .open = ffmpeg_open,
    .close = ffmpeg_close,
    .play = ffmpeg_play,
    .pause = ffmpeg_pause,
    .stop = ffmpeg_stop,
    .seek = ffmpeg_seek,
    .get_state = ffmpeg_get_state,
    .get_error = ffmpeg_get_error,
    .get_error_message = ffmpeg_get_error_message,
    .has_video = ffmpeg_has_video,
    .has_audio = ffmpeg_has_audio,
    .get_video_info = ffmpeg_get_video_info,
    .get_audio_info = ffmpeg_get_audio_info,
    .get_position = ffmpeg_get_position,
    .get_duration = ffmpeg_get_duration,
    .is_live = ffmpeg_is_live,
    .is_hardware_accelerated = ffmpeg_is_hardware_accelerated,
    .update = ffmpeg_update,
    .get_video_frame = ffmpeg_get_video_frame,
    .get_audio_samples = ffmpeg_get_audio_samples,
    .get_audio_sample_rate = ffmpeg_get_audio_sample_rate,
    .get_audio_channels = ffmpeg_get_audio_channels,
    .set_loop = ffmpeg_set_loop,
    .get_loop = ffmpeg_get_loop,
    .set_speed = ffmpeg_set_speed,
    .get_speed = ffmpeg_get_speed,
    .set_volume = ffmpeg_set_volume,
    .get_volume = ffmpeg_get_volume,
    .set_audio_sample_rate = ffmpeg_set_audio_sample_rate,
    .set_video_callback = ffmpeg_set_video_callback,
    .set_audio_callback = ffmpeg_set_audio_callback,
    .set_state_callback = ffmpeg_set_state_callback,
    .set_error_callback = ffmpeg_set_error_callback
};

/* ============================================================================
 * Helper Functions
 * ========================================================================== */

static FFmpegDecoder* to_ffmpeg(PrismDecoder* decoder) {
    return (FFmpegDecoder*)decoder;
}

static void set_error(FFmpegDecoder* dec, PrismError error, const char* message) {
    dec->last_error = error;
    strncpy(dec->error_message, message, sizeof(dec->error_message) - 1);
    dec->error_message[sizeof(dec->error_message) - 1] = '\0';
    dec->state = PRISM_STATE_ERROR;

    if (dec->error_callback) {
        dec->error_callback(dec->error_callback_user_data, error, message);
    }
}

static void lock_state(FFmpegDecoder* dec) {
#ifdef _WIN32
    EnterCriticalSection(&dec->state_lock);
#else
    pthread_mutex_lock(&dec->state_lock);
#endif
}

static void unlock_state(FFmpegDecoder* dec) {
#ifdef _WIN32
    LeaveCriticalSection(&dec->state_lock);
#else
    pthread_mutex_unlock(&dec->state_lock);
#endif
}

static void lock_queue(FFmpegDecoder* dec) {
#ifdef _WIN32
    EnterCriticalSection(&dec->queue_lock);
#else
    pthread_mutex_lock(&dec->queue_lock);
#endif
}

static void unlock_queue(FFmpegDecoder* dec) {
#ifdef _WIN32
    LeaveCriticalSection(&dec->queue_lock);
#else
    pthread_mutex_unlock(&dec->queue_lock);
#endif
}

/* ============================================================================
 * Decoder Thread
 * ========================================================================== */

#ifdef _WIN32
static DWORD WINAPI decoder_thread_func(LPVOID arg) {
#else
static void* decoder_thread_func(void* arg) {
#endif
    FFmpegDecoder* dec = (FFmpegDecoder*)arg;
    AVPacket* packet = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();

    while (1) {
#ifdef _WIN32
        if (WaitForSingleObject(dec->stop_event, 0) == WAIT_OBJECT_0) break;
#else
        lock_state(dec);
        bool should_stop = dec->stop_requested;
        unlock_state(dec);
        if (should_stop) break;
#endif

        lock_state(dec);
        PrismState current_state = dec->state;
        unlock_state(dec);

        if (current_state != PRISM_STATE_PLAYING) {
#ifdef _WIN32
            Sleep(10);
#else
            usleep(10000);
#endif
            continue;
        }

        /* Check queue fullness */
        lock_queue(dec);
        bool is_live_stream = dec->is_live;
        int queue_threshold = is_live_stream ? 2 : (VIDEO_QUEUE_SIZE - 1);
        bool queue_full = (dec->video_queue_count >= queue_threshold);
        int audio_threshold = is_live_stream ?
            (dec->audio_buffer_size / 8) : (dec->audio_buffer_size * 3 / 4);
        bool audio_full = (dec->audio_stream_idx < 0) ||
                          (dec->audio_available > audio_threshold);
        unlock_queue(dec);

        /* VOD: a full video queue ALONE pauses the demux. Decoded video must
         * never be dropped for seekable sources - when a real-time audio
         * consumer keeps the ring drained, "queue_full && audio_full" lets the
         * demux race ahead feeding audio while every decoded video frame that
         * meets a full queue is discarded (bursts of VIDEO_QUEUE_SIZE frames
         * followed by ~1s gaps). Live streams keep the combined condition:
         * dropping is how they stay at the live edge. */
        if (queue_full && (audio_full || !is_live_stream)) {
#ifdef _WIN32
            Sleep(5);
#else
            usleep(5000);
#endif
            continue;
        }

        /* Read packet */
        int ret = av_read_frame(dec->format_ctx, packet);

        if (ret < 0) {
            if (ret == AVERROR_EOF) {
                lock_state(dec);
                if (dec->loop && !dec->is_live) {
                    av_seek_frame(dec->format_ctx, -1, 0, AVSEEK_FLAG_BACKWARD);
                    if (dec->video_codec_ctx) avcodec_flush_buffers(dec->video_codec_ctx);
                    if (dec->audio_codec_ctx) avcodec_flush_buffers(dec->audio_codec_ctx);
                    dec->playback_start_time = av_gettime();
                    dec->start_pts = 0;
                    dec->current_pts = 0;
                    dec->first_frame_decoded = false;
                    dec->first_frame_displayed = false;
                    unlock_state(dec);
                    continue;
                } else {
                    dec->state = PRISM_STATE_END_OF_FILE;
                    unlock_state(dec);
                    break;
                }
            }
            av_packet_unref(packet);
            continue;
        }

        /* Video packet */
        if (packet->stream_index == dec->video_stream_idx && dec->video_codec_ctx) {
            ret = avcodec_send_packet(dec->video_codec_ctx, packet);
            if (ret >= 0) {
                ret = avcodec_receive_frame(dec->video_codec_ctx, frame);
                if (ret >= 0) {
                    double frame_pts = 0;
                    if (frame->pts != AV_NOPTS_VALUE) {
                        frame_pts = frame->pts * dec->video_time_base;
                    } else if (frame->best_effort_timestamp != AV_NOPTS_VALUE) {
                        frame_pts = frame->best_effort_timestamp * dec->video_time_base;
                    }

                    lock_state(dec);
                    if (!dec->first_frame_decoded) {
                        dec->first_frame_decoded = true;
                    }
                    unlock_state(dec);

                    /* Convert to RGBA */
                    sws_scale(dec->sws_ctx,
                        (const uint8_t* const*)frame->data, frame->linesize,
                        0, dec->video_height,
                        dec->rgb_frame->data, dec->rgb_frame->linesize);

                    /* Add to queue */
                    lock_queue(dec);
                    if (dec->video_queue_count < VIDEO_QUEUE_SIZE) {
                        int idx = dec->video_queue_write;
                        VideoFrameEntry* entry = &dec->video_queue[idx];

                        int frame_size = dec->video_width * dec->video_height * 4;
                        if (!entry->data) {
                            entry->data = (uint8_t*)av_malloc(frame_size);
                        }

                        memcpy(entry->data, dec->rgb_frame->data[0], frame_size);
                        entry->width = dec->video_width;
                        entry->height = dec->video_height;
                        entry->stride = dec->video_stride;
                        entry->pts = frame_pts;
                        entry->valid = true;

                        dec->video_queue_write = (dec->video_queue_write + 1) % VIDEO_QUEUE_SIZE;
                        dec->video_queue_count++;
                    }
                    unlock_queue(dec);

                    lock_state(dec);
                    dec->video_pts = frame_pts;
                    dec->current_pts = frame_pts;
                    unlock_state(dec);
                }
            }
        }

        /* Audio packet */
        if (packet->stream_index == dec->audio_stream_idx && dec->audio_codec_ctx) {
            ret = avcodec_send_packet(dec->audio_codec_ctx, packet);
            if (ret >= 0) {
                AVFrame* audio_frame = av_frame_alloc();
                ret = avcodec_receive_frame(dec->audio_codec_ctx, audio_frame);
                if (ret >= 0 && dec->swr_ctx) {
                    if (audio_frame->pts != AV_NOPTS_VALUE) {
                        lock_state(dec);
                        dec->audio_pts = audio_frame->pts * dec->audio_time_base;
                        unlock_state(dec);
                    }

                    int out_samples = swr_get_out_samples(dec->swr_ctx, audio_frame->nb_samples);
                    float* temp_buffer = (float*)av_malloc(out_samples * 2 * sizeof(float));
                    uint8_t* out_ptr = (uint8_t*)temp_buffer;

                    int samples_converted = swr_convert(dec->swr_ctx,
                        &out_ptr, out_samples,
                        (const uint8_t**)audio_frame->data, audio_frame->nb_samples);

                    if (samples_converted > 0) {
                        lock_queue(dec);
                        int total_samples = samples_converted * 2;
                        for (int i = 0; i < total_samples; i++) {
                            if (dec->audio_available < dec->audio_buffer_size) {
                                dec->audio_buffer[dec->audio_write_pos] = temp_buffer[i];
                                dec->audio_write_pos = (dec->audio_write_pos + 1) % dec->audio_buffer_size;
                                dec->audio_available++;
                            }
                        }
                        unlock_queue(dec);
                    }
                    av_free(temp_buffer);
                }
                av_frame_free(&audio_frame);
            }
        }

        av_packet_unref(packet);
    }

    av_packet_free(&packet);
    av_frame_free(&frame);

#ifdef _WIN32
    return 0;
#else
    return NULL;
#endif
}

static void start_decoder_thread(FFmpegDecoder* dec) {
    if (dec->decoder_running) return;

#ifdef _WIN32
    dec->stop_event = CreateEvent(NULL, TRUE, FALSE, NULL);
    dec->decoder_thread = CreateThread(NULL, 0, decoder_thread_func, dec, 0, NULL);
#else
    dec->stop_requested = false;
    pthread_create(&dec->decoder_thread, NULL, decoder_thread_func, dec);
#endif

    dec->decoder_running = true;
}

static void stop_decoder_thread(FFmpegDecoder* dec) {
    if (!dec->decoder_running) return;

#ifdef _WIN32
    SetEvent(dec->stop_event);
    WaitForSingleObject(dec->decoder_thread, 2000);
    CloseHandle(dec->decoder_thread);
    CloseHandle(dec->stop_event);
    dec->decoder_thread = NULL;
    dec->stop_event = NULL;
#else
    lock_state(dec);
    dec->stop_requested = true;
    unlock_state(dec);
    pthread_join(dec->decoder_thread, NULL);
#endif

    dec->decoder_running = false;
}

/* ============================================================================
 * Decoder Implementation
 * ========================================================================== */

static void ffmpeg_destroy(PrismDecoder* decoder) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (!dec) return;

    ffmpeg_close(decoder);

    for (int i = 0; i < VIDEO_QUEUE_SIZE; i++) {
        if (dec->video_queue[i].data) {
            av_free(dec->video_queue[i].data);
        }
    }

    if (dec->display_buffer) {
        av_free(dec->display_buffer);
    }

#ifdef _WIN32
    DeleteCriticalSection(&dec->state_lock);
    DeleteCriticalSection(&dec->queue_lock);
#else
    pthread_mutex_destroy(&dec->state_lock);
    pthread_mutex_destroy(&dec->queue_lock);
#endif

    free(dec);
}

static PrismError ffmpeg_open(PrismDecoder* decoder, const char* url, const PrismDecoderOpenOptions* options) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (!dec || !url) return PRISM_ERROR_INVALID_PARAMETER;

    ffmpeg_close(decoder);

    lock_state(dec);
    dec->state = PRISM_STATE_OPENING;

    AVDictionary* format_opts = NULL;
    av_dict_set(&format_opts, "reconnect", "1", 0);
    av_dict_set(&format_opts, "reconnect_streamed", "1", 0);
    av_dict_set(&format_opts, "reconnect_delay_max", "5", 0);

    if (strstr(url, ".m3u8") || strstr(url, "m3u8")) {
        av_dict_set(&format_opts, "protocol_whitelist", "file,http,https,tcp,tls,crypto", 0);
    }

    /* Apply options */
    if (options) {
        if (options->http_headers && strlen(options->http_headers) > 0) {
            av_dict_set(&format_opts, "headers", options->http_headers, 0);
        }
        if (options->user_agent) {
            av_dict_set(&format_opts, "user_agent", options->user_agent, 0);
        }
        if (options->referer) {
            av_dict_set(&format_opts, "referer", options->referer, 0);
        }
        if (options->timeout_ms > 0) {
            char timeout_str[32];
            snprintf(timeout_str, sizeof(timeout_str), "%d", options->timeout_ms * 1000);
            av_dict_set(&format_opts, "timeout", timeout_str, 0);
        }
        dec->output_format = options->pixel_format != PRISM_PIXEL_FORMAT_UNKNOWN ?
            options->pixel_format : PRISM_PIXEL_FORMAT_RGBA;
        dec->use_hw_accel = options->hardware_acceleration;
        if (options->audio_sample_rate > 0) {
            dec->output_sample_rate = options->audio_sample_rate;
        }
    }

    int ret = avformat_open_input(&dec->format_ctx, url, NULL, &format_opts);
    av_dict_free(&format_opts);

    if (ret < 0) {
        char errbuf[256];
        av_strerror(ret, errbuf, sizeof(errbuf));
        set_error(dec, PRISM_ERROR_OPEN_FAILED, errbuf);
        unlock_state(dec);
        return PRISM_ERROR_OPEN_FAILED;
    }

    ret = avformat_find_stream_info(dec->format_ctx, NULL);
    if (ret < 0) {
        set_error(dec, PRISM_ERROR_OPEN_FAILED, "Could not find stream info");
        avformat_close_input(&dec->format_ctx);
        unlock_state(dec);
        return PRISM_ERROR_OPEN_FAILED;
    }

    /* Detect live stream */
    bool duration_unknown = (dec->format_ctx->duration == AV_NOPTS_VALUE);
    bool is_hls = strstr(url, ".m3u8") || strstr(url, "m3u8");
    bool is_rtsp = strstr(url, "rtsp://") || strstr(url, "rtsps://");
    bool is_rtmp = strstr(url, "rtmp://") || strstr(url, "rtmps://");
    dec->is_live = duration_unknown || is_hls || is_rtsp || is_rtmp;
    dec->duration = (dec->format_ctx->duration != AV_NOPTS_VALUE) ?
        (double)dec->format_ctx->duration / AV_TIME_BASE : 0.0;

    /* Find streams */
    for (unsigned int i = 0; i < dec->format_ctx->nb_streams; i++) {
        if (dec->format_ctx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            dec->video_stream_idx = i;
            break;
        }
    }

    for (unsigned int i = 0; i < dec->format_ctx->nb_streams; i++) {
        if (dec->format_ctx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
            dec->audio_stream_idx = i;
            break;
        }
    }

    if (dec->video_stream_idx < 0 && dec->audio_stream_idx < 0) {
        set_error(dec, PRISM_ERROR_NO_VIDEO_STREAM, "No video or audio streams found");
        avformat_close_input(&dec->format_ctx);
        unlock_state(dec);
        return PRISM_ERROR_NO_VIDEO_STREAM;
    }

    /* Initialize video decoder */
    if (dec->video_stream_idx >= 0) {
        AVStream* video_stream = dec->format_ctx->streams[dec->video_stream_idx];
        const AVCodec* codec = avcodec_find_decoder(video_stream->codecpar->codec_id);

        if (!codec) {
            set_error(dec, PRISM_ERROR_CODEC_NOT_FOUND, "Video codec not found");
            avformat_close_input(&dec->format_ctx);
            unlock_state(dec);
            return PRISM_ERROR_CODEC_NOT_FOUND;
        }

        dec->video_codec_ctx = avcodec_alloc_context3(codec);
        avcodec_parameters_to_context(dec->video_codec_ctx, video_stream->codecpar);

        ret = avcodec_open2(dec->video_codec_ctx, codec, NULL);
        if (ret < 0) {
            set_error(dec, PRISM_ERROR_CODEC_OPEN_FAILED, "Could not open video codec");
            avformat_close_input(&dec->format_ctx);
            unlock_state(dec);
            return PRISM_ERROR_CODEC_OPEN_FAILED;
        }

        dec->video_width = dec->video_codec_ctx->width;
        dec->video_height = dec->video_codec_ctx->height;
        dec->video_time_base = av_q2d(video_stream->time_base);
        dec->frame_duration = av_q2d(av_inv_q(video_stream->avg_frame_rate));
        if (dec->frame_duration <= 0 || dec->frame_duration > 1.0) {
            dec->frame_duration = 1.0 / 30.0;
        }

        enum AVPixelFormat dst_fmt = AV_PIX_FMT_RGBA;
        if (dec->output_format == PRISM_PIXEL_FORMAT_BGRA) {
            dst_fmt = AV_PIX_FMT_BGRA;
        }

        dec->sws_ctx = sws_getContext(
            dec->video_width, dec->video_height, dec->video_codec_ctx->pix_fmt,
            dec->video_width, dec->video_height, dst_fmt,
            SWS_BILINEAR, NULL, NULL, NULL
        );

        dec->frame = av_frame_alloc();
        dec->rgb_frame = av_frame_alloc();

        dec->video_buffer_size = av_image_get_buffer_size(dst_fmt, dec->video_width, dec->video_height, 1);
        dec->video_buffer = (uint8_t*)av_malloc(dec->video_buffer_size);
        dec->video_stride = dec->video_width * 4;

        av_image_fill_arrays(dec->rgb_frame->data, dec->rgb_frame->linesize,
            dec->video_buffer, dst_fmt, dec->video_width, dec->video_height, 1);
    }

    /* Initialize audio decoder */
    if (dec->audio_stream_idx >= 0) {
        AVStream* audio_stream = dec->format_ctx->streams[dec->audio_stream_idx];
        const AVCodec* codec = avcodec_find_decoder(audio_stream->codecpar->codec_id);

        if (codec) {
            dec->audio_codec_ctx = avcodec_alloc_context3(codec);
            avcodec_parameters_to_context(dec->audio_codec_ctx, audio_stream->codecpar);

            ret = avcodec_open2(dec->audio_codec_ctx, codec, NULL);
            if (ret >= 0) {
                dec->swr_ctx = swr_alloc();

                AVChannelLayout out_ch_layout = AV_CHANNEL_LAYOUT_STEREO;
                AVChannelLayout in_ch_layout;
                av_channel_layout_copy(&in_ch_layout, &dec->audio_codec_ctx->ch_layout);

                int out_rate = dec->output_sample_rate > 0 ? dec->output_sample_rate : 48000;
                swr_alloc_set_opts2(&dec->swr_ctx,
                    &out_ch_layout, AV_SAMPLE_FMT_FLT, out_rate,
                    &in_ch_layout, dec->audio_codec_ctx->sample_fmt, dec->audio_codec_ctx->sample_rate,
                    0, NULL);

                swr_init(dec->swr_ctx);
                dec->audio_time_base = av_q2d(audio_stream->time_base);

                dec->audio_buffer_size = out_rate * 2 * 2;
                dec->audio_buffer = (float*)av_malloc(dec->audio_buffer_size * sizeof(float));
                dec->audio_write_pos = 0;
                dec->audio_read_pos = 0;
                dec->audio_available = 0;
            }
        }
    }

    dec->packet = av_packet_alloc();
    dec->state = PRISM_STATE_READY;
    dec->last_error = PRISM_OK;
    dec->first_frame_decoded = false;
    dec->first_frame_displayed = false;

    unlock_state(dec);
    return PRISM_OK;
}

static void ffmpeg_close(PrismDecoder* decoder) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (!dec) return;

    stop_decoder_thread(dec);

    lock_state(dec);

    if (dec->sws_ctx) { sws_freeContext(dec->sws_ctx); dec->sws_ctx = NULL; }
    if (dec->swr_ctx) { swr_free(&dec->swr_ctx); }
    if (dec->video_codec_ctx) { avcodec_free_context(&dec->video_codec_ctx); }
    if (dec->audio_codec_ctx) { avcodec_free_context(&dec->audio_codec_ctx); }
    if (dec->format_ctx) { avformat_close_input(&dec->format_ctx); }
    if (dec->frame) { av_frame_free(&dec->frame); }
    if (dec->rgb_frame) { av_frame_free(&dec->rgb_frame); }
    if (dec->packet) { av_packet_free(&dec->packet); }
    if (dec->audio_buffer) { av_free(dec->audio_buffer); dec->audio_buffer = NULL; }
    if (dec->video_buffer) { av_free(dec->video_buffer); dec->video_buffer = NULL; }

    lock_queue(dec);
    dec->video_queue_write = 0;
    dec->video_queue_read = 0;
    dec->video_queue_count = 0;
    for (int i = 0; i < VIDEO_QUEUE_SIZE; i++) {
        dec->video_queue[i].valid = false;
    }
    dec->display_ready = false;
    dec->audio_available = 0;
    unlock_queue(dec);

    dec->video_stream_idx = -1;
    dec->audio_stream_idx = -1;
    dec->state = PRISM_STATE_IDLE;

    unlock_state(dec);
}

static PrismError ffmpeg_play(PrismDecoder* decoder) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (!dec) return PRISM_ERROR_INVALID_PLAYER;

    lock_state(dec);
    if (dec->state != PRISM_STATE_READY &&
        dec->state != PRISM_STATE_PAUSED &&
        dec->state != PRISM_STATE_STOPPED) {
        unlock_state(dec);
        return PRISM_ERROR_NOT_READY;
    }

    dec->playback_start_time = av_gettime();
    dec->start_pts = dec->current_pts;
    dec->state = PRISM_STATE_PLAYING;
    unlock_state(dec);

    if (!dec->decoder_running) {
        start_decoder_thread(dec);
    }

    return PRISM_OK;
}

static PrismError ffmpeg_pause(PrismDecoder* decoder) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (!dec) return PRISM_ERROR_INVALID_PLAYER;

    lock_state(dec);
    if (dec->state == PRISM_STATE_PLAYING) {
        dec->state = PRISM_STATE_PAUSED;
    }
    unlock_state(dec);
    return PRISM_OK;
}

static PrismError ffmpeg_stop(PrismDecoder* decoder) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (!dec) return PRISM_ERROR_INVALID_PLAYER;

    stop_decoder_thread(dec);

    lock_state(dec);
    if (dec->format_ctx) {
        av_seek_frame(dec->format_ctx, -1, 0, AVSEEK_FLAG_BACKWARD);
        if (dec->video_codec_ctx) avcodec_flush_buffers(dec->video_codec_ctx);
        if (dec->audio_codec_ctx) avcodec_flush_buffers(dec->audio_codec_ctx);
    }

    dec->current_pts = 0;
    dec->first_frame_decoded = false;
    dec->first_frame_displayed = false;
    dec->state = PRISM_STATE_STOPPED;
    unlock_state(dec);

    lock_queue(dec);
    dec->video_queue_write = 0;
    dec->video_queue_read = 0;
    dec->video_queue_count = 0;
    for (int i = 0; i < VIDEO_QUEUE_SIZE; i++) {
        dec->video_queue[i].valid = false;
    }
    dec->display_ready = false;
    dec->audio_available = 0;
    unlock_queue(dec);

    return PRISM_OK;
}

static PrismError ffmpeg_seek(PrismDecoder* decoder, double position_seconds) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (!dec || !dec->format_ctx) return PRISM_ERROR_INVALID_PLAYER;
    if (dec->is_live) return PRISM_ERROR_SEEK_FAILED;

    bool was_running = dec->decoder_running;
    if (was_running) stop_decoder_thread(dec);

    lock_state(dec);
    int64_t timestamp = (int64_t)(position_seconds * AV_TIME_BASE);
    int ret = av_seek_frame(dec->format_ctx, -1, timestamp, AVSEEK_FLAG_BACKWARD);

    if (ret < 0) {
        unlock_state(dec);
        if (was_running && dec->state == PRISM_STATE_PLAYING) start_decoder_thread(dec);
        return PRISM_ERROR_SEEK_FAILED;
    }

    if (dec->video_codec_ctx) avcodec_flush_buffers(dec->video_codec_ctx);
    if (dec->audio_codec_ctx) avcodec_flush_buffers(dec->audio_codec_ctx);

    dec->current_pts = position_seconds;
    dec->first_frame_decoded = false;
    dec->first_frame_displayed = false;
    unlock_state(dec);

    lock_queue(dec);
    dec->video_queue_write = 0;
    dec->video_queue_read = 0;
    dec->video_queue_count = 0;
    for (int i = 0; i < VIDEO_QUEUE_SIZE; i++) dec->video_queue[i].valid = false;
    dec->display_ready = false;
    dec->audio_available = 0;
    unlock_queue(dec);

    if (was_running && dec->state == PRISM_STATE_PLAYING) start_decoder_thread(dec);

    return PRISM_OK;
}

static PrismState ffmpeg_get_state(PrismDecoder* decoder) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    return dec ? dec->state : PRISM_STATE_IDLE;
}

static PrismError ffmpeg_get_error(PrismDecoder* decoder) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    return dec ? dec->last_error : PRISM_ERROR_INVALID_PLAYER;
}

static const char* ffmpeg_get_error_message(PrismDecoder* decoder) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    return dec ? dec->error_message : "Invalid decoder";
}

static bool ffmpeg_has_video(PrismDecoder* decoder) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    return dec && dec->video_stream_idx >= 0;
}

static bool ffmpeg_has_audio(PrismDecoder* decoder) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    return dec && dec->audio_stream_idx >= 0;
}

static bool ffmpeg_get_video_info(PrismDecoder* decoder, PrismVideoInfo* info) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (!dec || !info || dec->video_stream_idx < 0) return false;

    AVStream* stream = dec->format_ctx->streams[dec->video_stream_idx];
    info->width = dec->video_width;
    info->height = dec->video_height;
    info->fps = av_q2d(stream->avg_frame_rate);
    info->duration = dec->duration;
    info->total_frames = stream->nb_frames;
    info->pixel_format = dec->output_format;
    info->is_live = dec->is_live;
    info->is_hardware_accelerated = false;
    info->codec_name = dec->video_codec_ctx ? dec->video_codec_ctx->codec->name : "unknown";
    info->bitrate = (int)dec->video_codec_ctx->bit_rate;

    return true;
}

static bool ffmpeg_get_audio_info(PrismDecoder* decoder, PrismAudioInfo* info) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (!dec || !info || !dec->audio_codec_ctx) return false;

    info->sample_rate = dec->audio_codec_ctx->sample_rate;
    info->channels = dec->audio_codec_ctx->ch_layout.nb_channels;
    info->bits_per_sample = 32;
    info->duration = dec->duration;
    info->codec_name = dec->audio_codec_ctx->codec->name;
    info->bitrate = (int)dec->audio_codec_ctx->bit_rate;

    return true;
}

static double ffmpeg_get_position(PrismDecoder* decoder) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    return dec ? dec->current_pts : 0.0;
}

static double ffmpeg_get_duration(PrismDecoder* decoder) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    return dec ? dec->duration : 0.0;
}

static bool ffmpeg_is_live(PrismDecoder* decoder) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    return dec ? dec->is_live : false;
}

static bool ffmpeg_is_hardware_accelerated(PrismDecoder* decoder) {
    (void)decoder;
    return false;
}

static int ffmpeg_update(PrismDecoder* decoder, double delta_time) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (!dec) return 0;

    PrismState current_state = dec->state;
    if (current_state != PRISM_STATE_PLAYING && current_state != PRISM_STATE_END_OF_FILE) {
        return 0;
    }

    int frames_ready = 0;
    (void)delta_time;

    lock_state(dec);
    int64_t elapsed_us = av_gettime() - dec->playback_start_time;
    double playback_time = dec->start_pts + (elapsed_us / 1000000.0) * dec->speed;
    bool is_live = dec->is_live;
    unlock_state(dec);

    lock_queue(dec);

    if (is_live) {
        /* Live stream mode - display at frame rate */
        int64_t now = av_gettime();
        int64_t frame_interval_us = (int64_t)(dec->frame_duration * 1000000.0);

        if (!dec->first_frame_displayed) {
            if (dec->video_queue_count > 0) {
                int idx = dec->video_queue_read;
                VideoFrameEntry* entry = &dec->video_queue[idx];
                if (entry->valid) {
                    int frame_size = entry->width * entry->height * 4;
                    if (!dec->display_buffer) {
                        dec->display_buffer = (uint8_t*)av_malloc(frame_size);
                    }

                    memcpy(dec->display_buffer, entry->data, frame_size);
                    dec->current_frame.data = dec->display_buffer;
                    dec->current_frame.width = entry->width;
                    dec->current_frame.height = entry->height;
                    dec->current_frame.stride = entry->stride;
                    dec->current_frame.format = dec->output_format;
                    dec->current_frame.pts = entry->pts;
                    dec->display_ready = true;
                    entry->valid = false;

                    dec->video_queue_read = (dec->video_queue_read + 1) % VIDEO_QUEUE_SIZE;
                    dec->video_queue_count--;

                    dec->first_frame_displayed = true;
                    dec->start_pts = entry->pts;
                    dec->playback_start_time = now;
                    dec->last_frame_display_time = now;
                    dec->video_pts = entry->pts;
                    dec->current_pts = entry->pts;
                    frames_ready = 1;
                }
            }
            unlock_queue(dec);
            return frames_ready;
        }

        int64_t next_frame_time = dec->last_frame_display_time + frame_interval_us;
        if (now < next_frame_time) {
            unlock_queue(dec);
            return 0;
        }

        while (dec->video_queue_count > 2) {
            int idx = dec->video_queue_read;
            dec->video_queue[idx].valid = false;
            dec->video_queue_read = (dec->video_queue_read + 1) % VIDEO_QUEUE_SIZE;
            dec->video_queue_count--;
        }

        if (dec->video_queue_count > 0) {
            int idx = dec->video_queue_read;
            VideoFrameEntry* entry = &dec->video_queue[idx];

            if (entry->valid) {
                int frame_size = entry->width * entry->height * 4;
                if (!dec->display_buffer) {
                    dec->display_buffer = (uint8_t*)av_malloc(frame_size);
                }

                memcpy(dec->display_buffer, entry->data, frame_size);
                dec->current_frame.data = dec->display_buffer;
                dec->current_frame.width = entry->width;
                dec->current_frame.height = entry->height;
                dec->current_frame.stride = entry->stride;
                dec->current_frame.format = dec->output_format;
                dec->current_frame.pts = entry->pts;
                dec->display_ready = true;
                entry->valid = false;

                dec->video_queue_read = (dec->video_queue_read + 1) % VIDEO_QUEUE_SIZE;
                dec->video_queue_count--;

                dec->last_frame_display_time += frame_interval_us;
                dec->video_pts = entry->pts;
                dec->current_pts = entry->pts;
                frames_ready = 1;
            }
        } else {
            dec->last_frame_display_time += frame_interval_us;
        }
    } else {
        /* VOD mode */
        bool need_clock_sync = !dec->first_frame_displayed;

        while (dec->video_queue_count > 0) {
            int idx = dec->video_queue_read;
            VideoFrameEntry* entry = &dec->video_queue[idx];

            if (!entry->valid) {
                dec->video_queue_read = (dec->video_queue_read + 1) % VIDEO_QUEUE_SIZE;
                dec->video_queue_count--;
                continue;
            }

            double time_diff = entry->pts - playback_time;
            bool should_display = need_clock_sync || (time_diff <= 0.016);

            if (should_display) {
                int frame_size = entry->width * entry->height * 4;
                if (!dec->display_buffer) {
                    dec->display_buffer = (uint8_t*)av_malloc(frame_size);
                }

                memcpy(dec->display_buffer, entry->data, frame_size);
                dec->current_frame.data = dec->display_buffer;
                dec->current_frame.width = entry->width;
                dec->current_frame.height = entry->height;
                dec->current_frame.stride = entry->stride;
                dec->current_frame.format = dec->output_format;
                dec->current_frame.pts = entry->pts;
                dec->display_ready = true;
                entry->valid = false;

                dec->video_queue_read = (dec->video_queue_read + 1) % VIDEO_QUEUE_SIZE;
                dec->video_queue_count--;

                if (!dec->first_frame_displayed) {
                    dec->first_frame_displayed = true;
                    dec->start_pts = entry->pts;
                    dec->playback_start_time = av_gettime();
                }
                dec->video_pts = entry->pts;
                dec->current_pts = entry->pts;
                frames_ready = 1;
                break;
            } else {
                break;
            }
        }
    }

    unlock_queue(dec);
    return frames_ready;
}

static const PrismVideoFrame* ffmpeg_get_video_frame(PrismDecoder* decoder) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (!dec) return NULL;

    lock_queue(dec);
    if (!dec->display_ready || !dec->display_buffer) {
        unlock_queue(dec);
        return NULL;
    }

    dec->display_ready = false;
    unlock_queue(dec);

    return &dec->current_frame;
}

static int ffmpeg_get_audio_samples(PrismDecoder* decoder, float* buffer, int max_samples) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (!dec || !dec->audio_buffer || !buffer) return 0;

    lock_queue(dec);
    int to_copy = (dec->audio_available < max_samples) ? dec->audio_available : max_samples;

    for (int i = 0; i < to_copy; i++) {
        buffer[i] = dec->audio_buffer[dec->audio_read_pos];
        dec->audio_read_pos = (dec->audio_read_pos + 1) % dec->audio_buffer_size;
    }
    dec->audio_available -= to_copy;

    unlock_queue(dec);
    return to_copy;
}

static int ffmpeg_get_audio_sample_rate(PrismDecoder* decoder) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    return dec && dec->output_sample_rate > 0 ? dec->output_sample_rate : 48000;
}

static int ffmpeg_get_audio_channels(PrismDecoder* decoder) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    return (dec && dec->audio_codec_ctx) ? 2 : 0;
}

static void ffmpeg_set_loop(PrismDecoder* decoder, bool loop) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (dec) dec->loop = loop;
}

static bool ffmpeg_get_loop(PrismDecoder* decoder) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    return dec ? dec->loop : false;
}

static void ffmpeg_set_speed(PrismDecoder* decoder, float speed) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (dec) dec->speed = speed;
}

static float ffmpeg_get_speed(PrismDecoder* decoder) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    return dec ? dec->speed : 1.0f;
}

static void ffmpeg_set_volume(PrismDecoder* decoder, float volume) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (dec) dec->volume = (volume < 0.0f) ? 0.0f : ((volume > 1.0f) ? 1.0f : volume);
}

static float ffmpeg_get_volume(PrismDecoder* decoder) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    return dec ? dec->volume : 0.0f;
}

static void ffmpeg_set_audio_sample_rate(PrismDecoder* decoder, int sample_rate) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (dec && sample_rate > 0) dec->output_sample_rate = sample_rate;
}

static void ffmpeg_set_video_callback(PrismDecoder* decoder, PrismVideoFrameCallback callback, void* user_data) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (dec) { dec->video_callback = callback; dec->video_callback_user_data = user_data; }
}

static void ffmpeg_set_audio_callback(PrismDecoder* decoder, PrismAudioSamplesCallback callback, void* user_data) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (dec) { dec->audio_callback = callback; dec->audio_callback_user_data = user_data; }
}

static void ffmpeg_set_state_callback(PrismDecoder* decoder, PrismStateCallback callback, void* user_data) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (dec) { dec->state_callback = callback; dec->state_callback_user_data = user_data; }
}

static void ffmpeg_set_error_callback(PrismDecoder* decoder, PrismErrorCallback callback, void* user_data) {
    FFmpegDecoder* dec = to_ffmpeg(decoder);
    if (dec) { dec->error_callback = callback; dec->error_callback_user_data = user_data; }
}

/* ============================================================================
 * Factory Implementation
 * ========================================================================== */

static const PrismDecoderInfo s_decoder_info = {
    .name = "FFmpeg",
    .capabilities = PRISM_DECODER_CAP_VIDEO | PRISM_DECODER_CAP_AUDIO |
                    PRISM_DECODER_CAP_FILE | PRISM_DECODER_CAP_HTTP |
                    PRISM_DECODER_CAP_RTMP | PRISM_DECODER_CAP_RTSP |
                    PRISM_DECODER_CAP_HLS | PRISM_DECODER_CAP_DASH |
                    PRISM_DECODER_CAP_SEEK | PRISM_DECODER_CAP_HTTP_HEADERS,
    .codecs = NULL,
    .protocols = NULL,
    .extensions = NULL,
    .mime_types = NULL
};

static const PrismDecoderInfo* factory_get_info(void) {
    return &s_decoder_info;
}

static int factory_can_handle(const char* url, const char* mime_type) {
    (void)mime_type;
    if (!url) return 0;

    /* FFmpeg can handle almost anything */
    return 50;  /* Normal priority */
}

static PrismDecoder* factory_create(void) {
    FFmpegDecoder* dec = (FFmpegDecoder*)calloc(1, sizeof(FFmpegDecoder));
    if (!dec) return NULL;

    dec->base.vtable = &s_ffmpeg_vtable;
    dec->base.impl = dec;
    dec->base.identifier = PRISM_FFMPEG_PLUGIN_ID;

    dec->state = PRISM_STATE_IDLE;
    dec->video_stream_idx = -1;
    dec->audio_stream_idx = -1;
    dec->output_format = PRISM_PIXEL_FORMAT_RGBA;
    dec->speed = 1.0f;
    dec->volume = 1.0f;
    dec->output_sample_rate = 48000;

#ifdef _WIN32
    InitializeCriticalSection(&dec->state_lock);
    InitializeCriticalSection(&dec->queue_lock);
#else
    pthread_mutex_init(&dec->state_lock, NULL);
    pthread_mutex_init(&dec->queue_lock, NULL);
#endif

    return &dec->base;
}

const PrismDecoderFactory g_ffmpeg_decoder_factory = {
    .get_info = factory_get_info,
    .can_handle = factory_can_handle,
    .create = factory_create
};
