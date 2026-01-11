/*
 * Prism FFmpeg Plugin - Streaming Protocol Tests
 *
 * Test suite for validating FFmpeg decoder with streaming protocols:
 * - HLS (.m3u8)
 * - RTSP
 * - RTMP
 * - Various codecs
 *
 * Usage:
 *   ffmpeg_stream_tests [options] [test-name | url]
 *
 * Options:
 *   --list             List all available tests
 *   --all              Run all tests
 *   --url <url>        Test a specific URL directly
 *   --timeout <sec>    Set test timeout in seconds (default: 60)
 *   --frames <n>       Number of frames to decode per test (default: 100)
 *   --verbose          Enable verbose logging
 *   --json             Output results as JSON
 */

#include "prism_ffmpeg_plugin.h"
#include "test_urls.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <windows.h>
    #define sleep_ms(ms) Sleep(ms)

    static double get_time_ms(void) {
        LARGE_INTEGER freq, counter;
        QueryPerformanceFrequency(&freq);
        QueryPerformanceCounter(&counter);
        return (double)counter.QuadPart * 1000.0 / (double)freq.QuadPart;
    }
#else
    #include <unistd.h>
    #include <sys/time.h>
    #define sleep_ms(ms) usleep((ms) * 1000)

    static double get_time_ms(void) {
        struct timeval tv;
        gettimeofday(&tv, NULL);
        return (double)tv.tv_sec * 1000.0 + (double)tv.tv_usec / 1000.0;
    }
#endif

/* ============================================================================
 * Test Configuration
 * ========================================================================== */

#define MAX_TESTS 32
#define DEFAULT_TIMEOUT_SEC 60   /* Streaming tests need more time */
#define DEFAULT_FRAME_COUNT 100

typedef enum TestCategory {
    TEST_CATEGORY_HLS,
    TEST_CATEGORY_RTSP,
    TEST_CATEGORY_RTMP,
    TEST_CATEGORY_CODEC,
    TEST_CATEGORY_COUNT
} TestCategory;

typedef enum TestResult {
    TEST_RESULT_PASS,
    TEST_RESULT_FAIL,
    TEST_RESULT_SKIP,
    TEST_RESULT_TIMEOUT,
    TEST_RESULT_ERROR
} TestResult;

typedef struct TestCase {
    const char* name;
    const char* description;
    const char* url;
    TestCategory category;
    bool is_live;
    bool skip_by_default;  /* Skip unless explicitly requested (e.g., RTMP) */
} TestCase;

typedef struct TestResults {
    const char* name;
    TestResult result;
    double time_to_open_ms;
    double time_to_first_frame_ms;
    double total_time_ms;
    int frames_decoded;
    int width;
    int height;
    double fps;
    bool is_live;
    char error_message[512];
} TestResults;

typedef struct Config {
    bool list_tests;
    bool run_all;
    bool verbose;
    bool json_output;
    int timeout_sec;
    int frame_count;
    const char* category_filter;
    const char* test_filter;
    const char* direct_url;
} Config;

/* ============================================================================
 * Test Cases
 * ========================================================================== */

static const TestCase g_test_cases[] = {
    /* ===== HLS Tests ===== */
    {
        .name = "hls_apple",
        .description = "Apple HLS test stream (bipbop)",
        .url = PRISM_TEST_HLS_APPLE,
        .category = TEST_CATEGORY_HLS,
        .is_live = false
    },
    {
        .name = "hls_apple_basic",
        .description = "Apple HLS basic stream",
        .url = PRISM_TEST_HLS_APPLE_BASIC,
        .category = TEST_CATEGORY_HLS,
        .is_live = false
    },
    {
        .name = "hls_mux",
        .description = "Mux Video test stream",
        .url = PRISM_TEST_HLS_MUX,
        .category = TEST_CATEGORY_HLS,
        .is_live = false
    },

    /* Note: RTSP tests removed - public test servers are unreliable */

    /* ===== RTMP Tests (skipped by default - requires server) ===== */
    {
        .name = "rtmp_local",
        .description = "Local RTMP server (requires running server)",
        .url = PRISM_TEST_RTMP_LOCAL,
        .category = TEST_CATEGORY_RTMP,
        .is_live = true,
        .skip_by_default = true
    },

    /* ===== Codec/Format Tests ===== */
    {
        .name = "mp4_h264",
        .description = "MP4 H.264 (FFmpeg baseline)",
        .url = PRISM_TEST_MP4_H264,
        .category = TEST_CATEGORY_CODEC,
        .is_live = false
    },
    {
        .name = "mp4_small",
        .description = "Small MP4 test file",
        .url = PRISM_TEST_MP4_SMALL,
        .category = TEST_CATEGORY_CODEC,
        .is_live = false
    },

    /* Sentinel */
    { .name = NULL }
};

static const char* g_category_names[] = {
    "hls",
    "rtsp",
    "rtmp",
    "codec"
};

/* ============================================================================
 * Test Execution
 * ========================================================================== */

static const char* result_to_string(TestResult result) {
    switch (result) {
        case TEST_RESULT_PASS:    return "PASS";
        case TEST_RESULT_FAIL:    return "FAIL";
        case TEST_RESULT_SKIP:    return "SKIP";
        case TEST_RESULT_TIMEOUT: return "TIMEOUT";
        case TEST_RESULT_ERROR:   return "ERROR";
        default:                  return "UNKNOWN";
    }
}

static TestResults run_single_test(const TestCase* test, const Config* config) {
    TestResults results = {0};
    results.name = test->name;

    double start_time = get_time_ms();

    /* Get FFmpeg decoder factory */
    const PrismDecoderFactory* factory = prism_ffmpeg_get_factory();
    if (!factory) {
        results.result = TEST_RESULT_ERROR;
        snprintf(results.error_message, sizeof(results.error_message),
                 "Failed to get FFmpeg decoder factory");
        return results;
    }

    /* Create decoder instance */
    PrismDecoder* decoder = factory->create();
    if (!decoder) {
        results.result = TEST_RESULT_ERROR;
        snprintf(results.error_message, sizeof(results.error_message),
                 "Failed to create decoder instance");
        return results;
    }

    if (config->verbose) {
        printf("  [DEBUG] Decoder created\n");
    }

    /* Set up options */
    PrismDecoderOpenOptions options;
    prism_decoder_options_init(&options);
    options.timeout_ms = config->timeout_sec * 1000;
    options.enable_video = true;
    options.enable_audio = true;

    /* Open media */
    PrismError err = decoder->vtable->open(decoder, test->url, &options);
    if (err != PRISM_OK) {
        results.result = TEST_RESULT_FAIL;
        const char* error_msg = decoder->vtable->get_error_message(decoder);
        snprintf(results.error_message, sizeof(results.error_message),
                 "Open failed: %s", error_msg ? error_msg : "Unknown error");
        decoder->vtable->destroy(decoder);
        results.total_time_ms = get_time_ms() - start_time;
        return results;
    }

    double open_complete_time = get_time_ms();
    results.time_to_open_ms = open_complete_time - start_time;

    if (config->verbose) {
        printf("  [DEBUG] Media opened (%.1fms)\n", results.time_to_open_ms);
    }

    /* Get video info */
    PrismVideoInfo video_info;
    if (decoder->vtable->get_video_info(decoder, &video_info)) {
        results.width = video_info.width;
        results.height = video_info.height;
        results.fps = video_info.fps;
        if (config->verbose) {
            printf("  [DEBUG] Video: %dx%d @ %.2f fps\n",
                   video_info.width, video_info.height, video_info.fps);
        }
    }

    results.is_live = decoder->vtable->is_live(decoder);

    /* Start playback */
    err = decoder->vtable->play(decoder);
    if (err != PRISM_OK) {
        results.result = TEST_RESULT_FAIL;
        snprintf(results.error_message, sizeof(results.error_message),
                 "Play failed");
        decoder->vtable->close(decoder);
        decoder->vtable->destroy(decoder);
        results.total_time_ms = get_time_ms() - start_time;
        return results;
    }

    if (config->verbose) {
        printf("  [DEBUG] Playback started\n");
    }

    /* Decode frames */
    int frames_decoded = 0;
    bool got_first_frame = false;
    double timeout_ms = config->timeout_sec * 1000.0;

    while (frames_decoded < config->frame_count) {
        double elapsed = get_time_ms() - start_time;
        if (elapsed > timeout_ms) {
            results.result = TEST_RESULT_TIMEOUT;
            snprintf(results.error_message, sizeof(results.error_message),
                     "Timeout after %.1f seconds (decoded %d frames)",
                     elapsed / 1000.0, frames_decoded);
            break;
        }

        /* Update decoder */
        int update_result = decoder->vtable->update(decoder, 0.016);

        /* Check state */
        PrismState state = decoder->vtable->get_state(decoder);
        if (state == PRISM_STATE_ERROR) {
            results.result = TEST_RESULT_FAIL;
            const char* error_msg = decoder->vtable->get_error_message(decoder);
            snprintf(results.error_message, sizeof(results.error_message),
                     "Playback error: %s", error_msg ? error_msg : "Unknown");
            break;
        } else if (state == PRISM_STATE_END_OF_FILE) {
            if (!test->is_live && frames_decoded > 0) {
                results.result = TEST_RESULT_PASS;
            } else {
                results.result = TEST_RESULT_FAIL;
                snprintf(results.error_message, sizeof(results.error_message),
                         "Unexpected end of file after %d frames", frames_decoded);
            }
            break;
        }

        if (update_result > 0) {
            /* Get video frame */
            const PrismVideoFrame* frame = decoder->vtable->get_video_frame(decoder);
            if (frame && frame->data) {
                frames_decoded++;

                if (!got_first_frame) {
                    got_first_frame = true;
                    results.time_to_first_frame_ms = get_time_ms() - start_time;
                    results.width = frame->width;
                    results.height = frame->height;

                    if (config->verbose) {
                        printf("  [DEBUG] First frame: %dx%d (%.1fms)\n",
                               frame->width, frame->height, results.time_to_first_frame_ms);
                    }
                }
            }
        }

        sleep_ms(10);
    }

    /* Set final result if not already set */
    if (results.result == 0 && frames_decoded >= config->frame_count) {
        results.result = TEST_RESULT_PASS;
    } else if (results.result == 0 && frames_decoded > 0) {
        results.result = TEST_RESULT_PASS;
    } else if (results.result == 0) {
        results.result = TEST_RESULT_FAIL;
        snprintf(results.error_message, sizeof(results.error_message),
                 "No frames decoded");
    }

    results.frames_decoded = frames_decoded;
    results.total_time_ms = get_time_ms() - start_time;

    /* Cleanup */
    decoder->vtable->stop(decoder);
    decoder->vtable->close(decoder);
    decoder->vtable->destroy(decoder);

    if (config->verbose) {
        printf("  [DEBUG] Decoder destroyed\n");
    }

    return results;
}

/* ============================================================================
 * Output Formatting
 * ========================================================================== */

static void print_results_text(const TestResults* results) {
    printf("  [%s] %s", result_to_string(results->result), results->name);

    if (results->result == TEST_RESULT_PASS) {
        printf(" (%d frames, %.1fms to first frame, %dx%d)\n",
               results->frames_decoded,
               results->time_to_first_frame_ms,
               results->width,
               results->height);
    } else {
        printf("\n");
        if (results->error_message[0]) {
            printf("    Error: %s\n", results->error_message);
        }
    }
}

static void print_results_json(const TestResults* results, bool last) {
    printf("    {\n");
    printf("      \"name\": \"%s\",\n", results->name);
    printf("      \"result\": \"%s\",\n", result_to_string(results->result));
    printf("      \"time_to_open_ms\": %.2f,\n", results->time_to_open_ms);
    printf("      \"time_to_first_frame_ms\": %.2f,\n", results->time_to_first_frame_ms);
    printf("      \"total_time_ms\": %.2f,\n", results->total_time_ms);
    printf("      \"frames_decoded\": %d,\n", results->frames_decoded);
    printf("      \"width\": %d,\n", results->width);
    printf("      \"height\": %d,\n", results->height);
    printf("      \"is_live\": %s,\n", results->is_live ? "true" : "false");
    printf("      \"error\": \"%s\"\n", results->error_message);
    printf("    }%s\n", last ? "" : ",");
}

static void print_summary(int total, int passed, int failed, int skipped, int timeout, double total_time) {
    printf("\n");
    printf("=== Test Summary ===\n");
    printf("  Total:   %d\n", total);
    printf("  Passed:  %d\n", passed);
    printf("  Failed:  %d\n", failed);
    printf("  Skipped: %d\n", skipped);
    printf("  Timeout: %d\n", timeout);
    printf("  Time:    %.2f seconds\n", total_time / 1000.0);
    printf("\n");
}

/* ============================================================================
 * Command Line Parsing
 * ========================================================================== */

static void print_usage(const char* program) {
    printf("\n");
    printf("Prism FFmpeg Plugin - Streaming Protocol Tests\n");
    printf("Tests HLS, RTSP, RTMP and various codecs using FFmpeg.\n");
    printf("\n");
    printf("Usage: %s [options] [test-name | url]\n", program);
    printf("\n");
    printf("Options:\n");
    printf("  --list             List all available tests\n");
    printf("  --all              Run all tests (except skipped)\n");
    printf("  --category <name>  Run tests in category: hls, rtsp, rtmp, codec\n");
    printf("  --url <url>        Test a specific URL directly\n");
    printf("  --timeout <sec>    Set test timeout (default: %d)\n", DEFAULT_TIMEOUT_SEC);
    printf("  --frames <n>       Frames to decode per test (default: %d)\n", DEFAULT_FRAME_COUNT);
    printf("  --verbose          Enable verbose logging\n");
    printf("  --json             Output results as JSON\n");
    printf("  --help             Show this help\n");
    printf("\n");
    printf("Examples:\n");
    printf("  %s --list\n", program);
    printf("  %s --all --verbose\n", program);
    printf("  %s --category hls\n", program);
    printf("  %s hls_apple\n", program);
    printf("  %s --url \"https://example.com/stream.m3u8\"\n", program);
    printf("\n");
}

static void list_all_tests(void) {
    printf("\n");
    printf("=== Available Tests ===\n");
    printf("\n");

    TestCategory current_category = -1;

    for (int i = 0; g_test_cases[i].name; i++) {
        if (g_test_cases[i].category != current_category) {
            current_category = g_test_cases[i].category;
            printf("\n[%s]\n", g_category_names[current_category]);
        }

        printf("  %-20s %s%s\n",
               g_test_cases[i].name,
               g_test_cases[i].description,
               g_test_cases[i].skip_by_default ? " (skipped by default)" : "");
    }

    printf("\n");
}

static Config parse_args(int argc, char* argv[]) {
    Config config = {
        .timeout_sec = DEFAULT_TIMEOUT_SEC,
        .frame_count = DEFAULT_FRAME_COUNT
    };

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--list") == 0) {
            config.list_tests = true;
        } else if (strcmp(argv[i], "--all") == 0) {
            config.run_all = true;
        } else if (strcmp(argv[i], "--verbose") == 0 || strcmp(argv[i], "-v") == 0) {
            config.verbose = true;
        } else if (strcmp(argv[i], "--json") == 0) {
            config.json_output = true;
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            exit(0);
        } else if (strcmp(argv[i], "--category") == 0) {
            if (i + 1 < argc) {
                config.category_filter = argv[++i];
            }
        } else if (strcmp(argv[i], "--url") == 0) {
            if (i + 1 < argc) {
                config.direct_url = argv[++i];
            }
        } else if (strcmp(argv[i], "--timeout") == 0) {
            if (i + 1 < argc) {
                config.timeout_sec = atoi(argv[++i]);
            }
        } else if (strcmp(argv[i], "--frames") == 0) {
            if (i + 1 < argc) {
                config.frame_count = atoi(argv[++i]);
            }
        } else if (argv[i][0] != '-') {
            if (strstr(argv[i], "://") != NULL) {
                config.direct_url = argv[i];
            } else {
                config.test_filter = argv[i];
            }
        }
    }

    return config;
}

static bool should_run_test(const TestCase* test, const Config* config) {
    /* Skip tests marked as skip_by_default unless explicitly requested */
    if (test->skip_by_default && config->run_all && !config->test_filter && !config->category_filter) {
        return false;
    }

    if (config->run_all) return true;

    if (config->category_filter) {
        const char* cat_name = g_category_names[test->category];
        if (strcmp(config->category_filter, cat_name) != 0) {
            return false;
        }
        return true;
    }

    if (config->test_filter) {
        return strcmp(config->test_filter, test->name) == 0;
    }

    return false;
}

/* ============================================================================
 * Main
 * ========================================================================== */

int main(int argc, char* argv[]) {
    Config config = parse_args(argc, argv);

    if (config.list_tests) {
        list_all_tests();
        return 0;
    }

    if (!config.run_all && !config.category_filter && !config.test_filter && !config.direct_url) {
        print_usage(argv[0]);
        return 2;
    }

    printf("\n");
    printf("Prism FFmpeg Plugin Tests\n");
    printf("FFmpeg:   %s\n", prism_ffmpeg_get_version());
    printf("Timeout:  %d seconds\n", config.timeout_sec);
    printf("Frames:   %d per test\n", config.frame_count);
    printf("\n");

    TestResults all_results[MAX_TESTS];
    int test_count = 0;
    int passed = 0, failed = 0, skipped = 0, timeout = 0;
    double total_start = get_time_ms();

    if (config.json_output) {
        printf("{\n");
        printf("  \"plugin\": \"FFmpeg\",\n");
        printf("  \"version\": \"%s\",\n", prism_ffmpeg_get_version());
        printf("  \"tests\": [\n");
    } else {
        printf("=== Running Tests ===\n\n");
    }

    /* Handle direct URL testing */
    if (config.direct_url) {
        TestCase direct_test = {
            .name = "direct_url",
            .description = "Direct URL test",
            .url = config.direct_url,
            .category = TEST_CATEGORY_HLS,
            .is_live = false
        };

        if (!config.json_output) {
            printf("Testing: direct URL\n");
            printf("  URL: %s\n", config.direct_url);
        }

        TestResults results = run_single_test(&direct_test, &config);
        all_results[test_count++] = results;

        switch (results.result) {
            case TEST_RESULT_PASS:    passed++; break;
            case TEST_RESULT_FAIL:    failed++; break;
            case TEST_RESULT_SKIP:    skipped++; break;
            case TEST_RESULT_TIMEOUT: timeout++; break;
            default:                  failed++; break;
        }

        if (config.json_output) {
            print_results_json(&results, true);
        } else {
            print_results_text(&results);
            printf("\n");
        }
    } else {
        /* Run predefined tests */
        for (int i = 0; g_test_cases[i].name && test_count < MAX_TESTS; i++) {
            if (!should_run_test(&g_test_cases[i], &config)) {
                continue;
            }

            if (!config.json_output) {
                printf("Testing: %s\n", g_test_cases[i].name);
                if (config.verbose) {
                    printf("  URL: %s\n", g_test_cases[i].url);
                }
            }

            TestResults results = run_single_test(&g_test_cases[i], &config);
            all_results[test_count++] = results;

            switch (results.result) {
                case TEST_RESULT_PASS:    passed++; break;
                case TEST_RESULT_FAIL:    failed++; break;
                case TEST_RESULT_SKIP:    skipped++; break;
                case TEST_RESULT_TIMEOUT: timeout++; break;
                default:                  failed++; break;
            }

            if (config.json_output) {
                bool is_last = !g_test_cases[i + 1].name ||
                              !should_run_test(&g_test_cases[i + 1], &config);
                print_results_json(&results, is_last);
            } else {
                print_results_text(&results);
                printf("\n");
            }
        }
    }

    double total_time = get_time_ms() - total_start;

    if (config.json_output) {
        printf("  ],\n");
        printf("  \"summary\": {\n");
        printf("    \"total\": %d,\n", test_count);
        printf("    \"passed\": %d,\n", passed);
        printf("    \"failed\": %d,\n", failed);
        printf("    \"skipped\": %d,\n", skipped);
        printf("    \"timeout\": %d,\n", timeout);
        printf("    \"total_time_ms\": %.2f\n", total_time);
        printf("  }\n");
        printf("}\n");
    } else {
        print_summary(test_count, passed, failed, skipped, timeout, total_time);
    }

    return (failed > 0 || timeout > 0) ? 1 : 0;
}
