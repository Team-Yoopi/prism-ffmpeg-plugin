/*
 * Registration test — proves the plugin registers its decoder factory through
 * the Prism plugin ABI and that prism_find_decoder() selects it for real
 * container/codec/protocol inputs.
 *
 * This is the end-to-end check that prism_plugin_register() (which links the
 * core's prism_register_decoder) actually works, i.e. the plugin contributes
 * decoders once loaded. Loads the built prism_ffmpeg shared library at runtime
 * and drives the ABI exactly as a host would.
 *
 * License: LGPL-2.1
 */
#include <prism/prism_plugin.h>
#include <prism/prism_decoder.h>
#include <stdio.h>

#if defined(_WIN32)
  #include <windows.h>
  #define LIBHANDLE HMODULE
  #define LIBOPEN(p) LoadLibraryA(p)
  #define LIBSYM(h,s) ((void*)GetProcAddress((h),(s)))
  #define PLUGIN_NAME "prism_ffmpeg.dll"
#else
  #include <dlfcn.h>
  #define LIBHANDLE void*
  #define LIBOPEN(p) dlopen((p), RTLD_NOW)
  #define LIBSYM(h,s) dlsym((h),(s))
  #if defined(__APPLE__)
    #define PLUGIN_NAME "libprism_ffmpeg.dylib"
  #else
    #define PLUGIN_NAME "libprism_ffmpeg.so"
  #endif
#endif

typedef const PrismPluginInfo* (PRISM_CALL *get_info_fn)(void);
typedef PrismError            (PRISM_CALL *init_fn)(const char*);
typedef PrismError            (PRISM_CALL *register_fn)(PrismPluginRegistry*);
typedef void                  (PRISM_CALL *shutdown_fn)(void);

int main(int argc, char** argv) {
    const char* plugin_path = (argc > 1) ? argv[1] : PLUGIN_NAME;

    PrismPluginRegistry* reg = prism_plugin_registry_create();
    if (!reg) { printf("FAIL: prism_plugin_registry_create returned NULL\n"); return 1; }

    LIBHANDLE h = LIBOPEN(plugin_path);
    if (!h) { printf("FAIL: could not load plugin '%s'\n", plugin_path); return 1; }

    get_info_fn gi  = (get_info_fn) LIBSYM(h, "prism_plugin_get_info");
    init_fn     ini = (init_fn)     LIBSYM(h, "prism_plugin_init");
    register_fn rf  = (register_fn) LIBSYM(h, "prism_plugin_register");
    if (!gi || !ini || !rf) { printf("FAIL: plugin missing one of the four standard exports\n"); return 1; }

    const PrismPluginInfo* info = gi();
    printf("plugin: %s (%s) license=%s\n", info->name, info->identifier, info->license);

    ini(NULL);
    if (rf(reg) != PRISM_OK) { printf("FAIL: prism_plugin_register did not return PRISM_OK\n"); return 1; }

    const char* inputs[] = {
        "movie.mp4", "clip.mkv", "video.webm", "playlist.m3u8", "manifest.mpd",
        "song.flac", "track.opus", "rtmp://host/app/key", "rtsp://host:554/s",
    };
    int total = (int)(sizeof(inputs)/sizeof(inputs[0])), pass = 0;
    for (int i = 0; i < total; i++) {
        const PrismDecoderFactory* f = prism_find_decoder(reg, inputs[i], NULL);
        if (f) {
            const PrismDecoderInfo* di = f->get_info ? f->get_info() : NULL;
            int score = f->can_handle ? f->can_handle(inputs[i], NULL) : -1;
            printf("  %-24s -> %-8s (score %d)\n", inputs[i], di ? di->name : "?", score);
            pass++;
        } else {
            printf("  %-24s -> NULL\n", inputs[i]);
        }
    }
    printf("RESULT: %d/%d inputs resolved to a decoder via the ABI\n", pass, total);

    prism_plugin_registry_destroy(reg);
    return (pass == total) ? 0 : 2;
}
