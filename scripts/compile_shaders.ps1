<#
Compiles shaders/*.vert|*.frag to assets/shaders/*.spv with glslc.
  powershell -NoProfile -ExecutionPolicy Bypass -File scripts\compile_shaders.ps1
The .spv files are committed so Android (Gradle) and Windows (CMake) package
identical bytecode without needing glslc at build time. Run this after editing
any shader; build_all.ps1 runs it automatically when glslc is available.
glslc is taken from $env:VULKAN_SDK\Bin, then the NDK shader-tools folder.
#>
param([switch]$Optional)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent

$candidates = @()
$sdk = if ($env:VULKAN_SDK) { $env:VULKAN_SDK } else { [Environment]::GetEnvironmentVariable('VULKAN_SDK','Machine') }
if ($sdk) { $candidates += Join-Path $sdk 'Bin\glslc.exe' }
$sdkRoot = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { [Environment]::GetEnvironmentVariable('ANDROID_HOME','User') }
if ($sdkRoot -and (Test-Path "$sdkRoot\ndk")) {
  $candidates += Get-ChildItem "$sdkRoot\ndk" -Directory | Sort-Object Name -Descending |
    ForEach-Object { Join-Path $_.FullName 'shader-tools\windows-x86_64\glslc.exe' }
}
$glslc = $candidates | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
if (-not $glslc) {
  if ($Optional) { Write-Warning 'glslc not found; using committed assets/shaders/*.spv'; exit 0 }
  throw 'glslc not found. Install the Vulkan SDK (sets VULKAN_SDK) or the Android NDK.'
}

$out = Join-Path $root 'assets\shaders'
New-Item -ItemType Directory -Force $out | Out-Null
foreach ($src in Get-ChildItem (Join-Path $root 'shaders') -File | Where-Object { $_.Extension -in '.vert','.frag' }) {
  $dst = Join-Path $out "$($src.Name).spv"
  & $glslc --target-env=vulkan1.1 -O -o $dst $src.FullName
  if ($LASTEXITCODE -ne 0) { throw "glslc failed on $($src.Name)" }
  Write-Host "  $($src.Name) -> assets/shaders/$($src.Name).spv"
}
