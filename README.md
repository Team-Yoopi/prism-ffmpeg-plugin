# Prism FFmpeg Plugin

FFmpeg-based decoder plugin for [Prism Video Player](https://github.com/Team-Yoopi/prism-video).

## Features

- Broad codec support: H.264, HEVC, VP8, VP9, AV1, MPEG-4, ProRes, DNxHD
- Audio codecs: AAC, MP3, Opus, Vorbis, FLAC, AC3, E-AC3, DTS
- Container formats: MP4, MKV, WebM, AVI, MOV, FLV, TS
- Streaming protocols: HTTP/HTTPS, RTMP/RTMPS, RTSP, HLS, DASH
- Hardware acceleration support (where available)
- Custom HTTP headers for authenticated streams
- Seeking and playback speed control

## License

This plugin is licensed under **LGPL-2.1** due to FFmpeg dependency.

## Building

### Prerequisites

- CMake 3.16+
- C11 compiler
- FFmpeg development libraries (or bundled FFmpeg)
- [prism-video](https://github.com/Team-Yoopi/prism-video) core headers

### Build Steps

```bash
mkdir build && cd build
cmake .. -DPRISM_USE_SYSTEM_FFMPEG=ON
cmake --build .
cmake --install .
```

### CMake Options

| Option | Default | Description |
|--------|---------|-------------|
| `PRISM_USE_SYSTEM_FFMPEG` | OFF | Use system FFmpeg instead of bundled |
| `PRISM_CORE_DIR` | `../prism-video/Native` | Path to Prism core headers |
| `FFMPEG_ROOT` | Platform-specific | Path to bundled FFmpeg |

## Usage

Place the built plugin (`prism_ffmpeg.dll` / `libprism_ffmpeg.so` / `libprism_ffmpeg.dylib`) in the same directory as `prism_core` or in a `plugins/` subdirectory. The plugin will be automatically discovered and loaded.

## Supported Capabilities

- `PRISM_DECODER_CAP_VIDEO` - Video decoding
- `PRISM_DECODER_CAP_AUDIO` - Audio decoding
- `PRISM_DECODER_CAP_FILE` - Local file playback
- `PRISM_DECODER_CAP_HTTP` - HTTP/HTTPS streaming
- `PRISM_DECODER_CAP_RTMP` - RTMP/RTMPS streaming
- `PRISM_DECODER_CAP_RTSP` - RTSP streaming
- `PRISM_DECODER_CAP_HLS` - HLS adaptive streaming
- `PRISM_DECODER_CAP_DASH` - DASH adaptive streaming
- `PRISM_DECODER_CAP_SEEK` - Seeking support
- `PRISM_DECODER_CAP_SPEED` - Playback speed control
- `PRISM_DECODER_CAP_LOOP` - Loop playback
- `PRISM_DECODER_CAP_HTTP_HEADERS` - Custom HTTP headers
