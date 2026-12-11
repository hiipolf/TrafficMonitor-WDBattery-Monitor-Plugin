# Packages the built plugin into the release zip.
#
#   usage: plugin/package-plugin.ps1 -Version 1.0.0
#
# The zip holds the DLL the host loads at its root, so extracting it into the plugin
# directory of TrafficMonitor is all that is needed. The license of the fork travels with
# the binary, because the plugin is released under it.
param(
    [Parameter(Mandatory = $true)][string]$Version,
    [string]$BuildDir = 'build_plugin',
    [string]$OutDir = 'dist'
)
$ErrorActionPreference = 'Stop'
if ($Version -notmatch '^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$') {
    throw 'Version must be MAJOR.MINOR.PATCH.'
}
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root

$dll = Join-Path $root (Join-Path $BuildDir 'WDBatteryPlugin.dll')
if (-not (Test-Path -LiteralPath $dll)) { throw "Build the plugin first: $dll is missing." }

# The host is a 64-bit program, so the plugin has to be an x64 image. The machine type in
# the PE header is checked here, so a wrong build can never reach a release.
$bytes = [IO.File]::ReadAllBytes($dll)
$peOffset = [BitConverter]::ToInt32($bytes, 0x3C)
$machine = [BitConverter]::ToUInt16($bytes, $peOffset + 4)
if ($machine -ne 0x8664) { throw ("The plugin is not an x64 image (machine type 0x{0:X4})." -f $machine) }

$stage = Join-Path $root (Join-Path $OutDir "stage\WDBatteryPlugin-$Version-x64")
Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $stage | Out-Null
Copy-Item -LiteralPath $dll -Destination (Join-Path $stage 'WDBatteryPlugin.dll')
Copy-Item -LiteralPath (Join-Path $root 'LICENSE') -Destination (Join-Path $stage 'LICENSE.txt')
Copy-Item -LiteralPath (Join-Path $root 'plugin\RELEASE-NOTES.md') -Destination (Join-Path $stage 'README.md')

New-Item -ItemType Directory -Force (Join-Path $root $OutDir) | Out-Null
$zip = Join-Path $root (Join-Path $OutDir "WDBatteryPlugin-$Version-x64.zip")
Compress-Archive -Path "$stage\*" -DestinationPath $zip -Force

$hash = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
"$hash  WDBatteryPlugin-$Version-x64.zip" |
    Set-Content -Encoding ascii -LiteralPath (Join-Path $root (Join-Path $OutDir 'SHA256SUMS.txt'))
Write-Output "Packaged $zip"
Write-Output "SHA256 $hash"
