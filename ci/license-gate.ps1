# License gate for shipped FFmpeg binaries (redesign plan §3.2).
#
# Fails (exit 1) when the FFmpeg DLL set in -Dir is not legally shippable in the
# paid product, or when prism_ffmpeg.dll's imports don't match the DLLs present
# (the stale-link failure mode). Intended for CI and as a pre-ship check.
#
# Checks:
#   1. Build configuration flags: --enable-gpl, --enable-nonfree,
#      --enable-libx264/libx265/libxvid in the embedded configuration -> FAIL.
#      (Flag form only: bare "libx264"/"xvid" substrings occur legitimately in
#      LGPL builds' codec descriptor tables and SEI parsers.)
#   2. Embedded license string: any "...GPL version N..." marker that is not
#      "LGPL version N" -> FAIL (catches av_license() = "GPL version 3").
#   3. Import consistency: every FFmpeg DLL prism_ffmpeg.dll imports must exist
#      in the same directory (version-suffix match) -> else FAIL.
#
# Usage: .\license-gate.ps1 [-Dir <dll dir>]
param(
    [string]$Dir = (Join-Path $PSScriptRoot '..\unity\com.teamyoopi.prism-ffmpeg\Plugins\Windows\x86_64')
)

$ErrorActionPreference = 'Stop'
$Dir = (Resolve-Path $Dir).Path
$failures = @()

$ffmpegDlls = Get-ChildItem "$Dir\*.dll" | Where-Object {
    $_.Name -match '^(avcodec|avformat|avutil|avfilter|avdevice|swscale|swresample|postproc)-\d+\.dll$'
}
if ($ffmpegDlls.Count -eq 0) { Write-Host "FAIL: no FFmpeg DLLs found in $Dir"; exit 1 }

$forbiddenConfig = @('--enable-gpl', '--enable-nonfree', '--enable-libx264', '--enable-libx265', '--enable-libxvid')

foreach ($dll in $ffmpegDlls) {
    $text = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($dll.FullName))

    foreach ($marker in $forbiddenConfig) {
        if ($text.Contains($marker)) {
            $failures += "$($dll.Name): forbidden build marker '$marker'"
        }
    }

    # av_license() strings: accept "LGPL version N", reject bare "GPL version N"
    # and the nonfree marker.
    $gplHits = [regex]::Matches($text, '(?<![A-Z])GPL version \d') | ForEach-Object { $_.Value } | Sort-Object -Unique
    if ($gplHits) { $failures += "$($dll.Name): embedded license string '$($gplHits -join ', ')'" }
    if ($text.Contains('nonfree and unredistributable')) {
        $failures += "$($dll.Name): 'nonfree and unredistributable' license string"
    }
}

# Import-consistency (stale-link) check when the plugin is present.
$plugin = Join-Path $Dir 'prism_ffmpeg.dll'
if (Test-Path $plugin) {
    $text = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($plugin))
    $imports = [regex]::Matches($text, '(?:avcodec|avformat|avutil|avfilter|avdevice|swscale|swresample)-\d+\.dll') |
        ForEach-Object { $_.Value } | Sort-Object -Unique
    foreach ($import in $imports) {
        if (-not (Test-Path (Join-Path $Dir $import))) {
            $failures += "prism_ffmpeg.dll imports '$import' but the directory does not ship it (stale link - rebuild --clean-first)"
        }
    }
    Write-Host "prism_ffmpeg.dll imports: $($imports -join ', ')"
}

Write-Host "Scanned $($ffmpegDlls.Count) FFmpeg DLL(s) in $Dir"
if ($failures.Count -gt 0) {
    Write-Host "LICENSE GATE: FAIL"
    $failures | ForEach-Object { Write-Host "  - $_" }
    exit 1
}
Write-Host 'LICENSE GATE: PASS (no GPL/nonfree markers, imports consistent)'
exit 0
