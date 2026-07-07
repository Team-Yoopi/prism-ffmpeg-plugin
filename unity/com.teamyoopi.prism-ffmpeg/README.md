# Prism Video Player — FFmpeg Decoder Module

Optional **any-codec** module for Prism Video Player (Windows x64). Installing this
package alongside `com.teamyoopi.prism` lets Prism play formats the OS media stack
can't: MKV, WebM, Opus, FLAC, ProRes, DNxHD, and more.

## How it works

The core package's capability registry (`prism_core.dll`) discovers decoder plugin
DLLs at startup. This package ships one such plugin — `prism_ffmpeg.dll` — plus the
LGPL FFmpeg libraries it uses. An editor bootstrap registers this package's plugin
folder with the registry; in player builds Unity merges all native plugins into one
directory, so no bootstrap is needed.

Selection is automatic and score-based: when a source's container/codec/protocol is
handled by this module, `PrismPlayerBackend.Plugin` (the `PrismPluginPlayer`
component) decodes it. Nothing else in your project changes.

## Contents

- `Plugins/Windows/x86_64/prism_ffmpeg.dll` — the decoder plugin
- `Plugins/Windows/x86_64/{avcodec,avformat,avutil,swscale,swresample}-*.dll` —
  FFmpeg LGPL shared libraries (see `THIRD-PARTY-NOTICES.md`)
- `Editor/PrismFfmpegBootstrap.cs` — registers the plugin folder in the editor

## Licensing

The FFmpeg binaries are **LGPL-3.0-or-later** and dynamically linked; see
`THIRD-PARTY-NOTICES.md` for provenance and compliance notes. This module is
excluded from the FFmpeg-free core SKU — install it only if you need any-codec
playback and can accept LGPL redistribution terms.

## Development (repo-internal)

DLLs are not committed to git. Provision them from a built plugin tree with
`provision.ps1` (verifies the plugin's FFmpeg import versions match the shipped
DLLs before copying). CI runs `ci/license-gate.ps1` against the provisioned set.
