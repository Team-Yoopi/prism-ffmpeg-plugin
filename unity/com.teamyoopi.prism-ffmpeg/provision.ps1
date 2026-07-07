# Provisions the package's native binaries from a built plugin tree.
#
# Copies prism_ffmpeg.dll plus exactly the FFmpeg DLLs it imports (read from the
# binary's import table) into Plugins/Windows/x86_64. Fails if any imported DLL
# is missing from the source — which is precisely the stale-link failure mode
# (plugin built against avcodec-62 while the tree ships avcodec-63).
#
# Usage: .\provision.ps1 [-SourceDir <dir>]
param(
    [string]$SourceDir = (Join-Path $PSScriptRoot '..\..\cmake-build-abi\bin\Release')
)

$ErrorActionPreference = 'Stop'
$SourceDir = (Resolve-Path $SourceDir).Path
$destDir = Join-Path $PSScriptRoot 'Plugins\Windows\x86_64'

$plugin = Join-Path $SourceDir 'prism_ffmpeg.dll'
if (-not (Test-Path $plugin)) { throw "prism_ffmpeg.dll not found in $SourceDir - build the plugin first" }

# Read the FFmpeg DLL names out of the plugin's import table.
$bytes = [IO.File]::ReadAllBytes($plugin)
$text = [Text.Encoding]::ASCII.GetString($bytes)
$imports = [regex]::Matches($text, '(?:avcodec|avformat|avutil|avfilter|avdevice|swscale|swresample)-\d+\.dll') |
    ForEach-Object { $_.Value } | Sort-Object -Unique
if ($imports.Count -eq 0) { throw 'prism_ffmpeg.dll declares no FFmpeg imports - unexpected binary' }

Write-Host "prism_ffmpeg.dll imports: $($imports -join ', ')"

$missing = $imports | Where-Object { -not (Test-Path (Join-Path $SourceDir $_)) }
if ($missing) {
    throw "STALE LINK: plugin imports [$($missing -join ', ')] but the source dir ships different versions. Rebuild with: cmake --build cmake-build-abi --config Release --clean-first (close Unity first)."
}

New-Item -ItemType Directory -Force $destDir | Out-Null
Copy-Item $plugin $destDir -Force
foreach ($dll in $imports) { Copy-Item (Join-Path $SourceDir $dll) $destDir -Force }

Write-Host "Provisioned $($imports.Count + 1) DLL(s) into $destDir"
Get-ChildItem "$destDir\*.dll" | ForEach-Object { Write-Host ("  {0}  {1:N0} bytes" -f $_.Name, $_.Length) }
