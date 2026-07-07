# Third-party notices — com.teamyoopi.prism-ffmpeg

This package redistributes unmodified FFmpeg shared libraries licensed under the
**GNU Lesser General Public License v3.0 or later (LGPL-3.0-or-later)**.

## FFmpeg

- Binaries: `avcodec-*.dll`, `avformat-*.dll`, `avutil-*.dll`, `swscale-*.dll`,
  `swresample-*.dll` under `Plugins/Windows/x86_64/`.
- Provenance: BtbN FFmpeg-Builds, variant `win64-lgpl-shared`
  (https://github.com/BtbN/FFmpeg-Builds). Built WITHOUT `--enable-gpl` and
  WITHOUT `--enable-nonfree`; contains no libx264/libx265.
- FFmpeg source code: https://ffmpeg.org / https://git.ffmpeg.org/ffmpeg.git —
  the exact corresponding source for the shipped build is published alongside
  each BtbN release tag.
- License texts: https://www.gnu.org/licenses/lgpl-3.0.html (see also
  `LICENSE.md` in this package).

### LGPL compliance notes

- FFmpeg is dynamically linked (separate shared DLLs); users can replace the
  FFmpeg libraries with their own compatible builds by swapping the DLLs in
  `Plugins/Windows/x86_64/`, satisfying LGPL §4(d) relinking requirements.
- No FFmpeg source modifications are made. `prism_ffmpeg.dll` is Team Yoopi's
  own plugin that links FFmpeg dynamically via its public API.

## prism_ffmpeg.dll

Team Yoopi's decoder plugin (this product's own code). Licensed under the
Prism commercial license; not part of the FFmpeg distribution.
