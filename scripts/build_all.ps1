<#
Builds Windows and Android in one go.
  powershell -ExecutionPolicy Bypass -File scripts\build_all.ps1 [-Config Release] [-SkipWindows] [-SkipAndroid]
Output goes to dist\windows and dist\android. Intermediate files go to $env:UTWW_BUILD_ROOT
(default C:\Dev\build\utww) so OneDrive does not sync them.
#>
param(
  [ValidateSet('Debug','Release')][string]$Config = 'Release',
  [switch]$SkipWindows,
  [switch]$SkipAndroid,
  [string]$Version = '0.0.1',
  [int]$VersionCode = 1
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$buildRoot = if ($env:UTWW_BUILD_ROOT) { $env:UTWW_BUILD_ROOT } else { 'C:\Dev\build\utww' }
$env:UTWW_BUILD_ROOT = $buildRoot
$env:Path = [Environment]::GetEnvironmentVariable('Path','Machine') + ';' + [Environment]::GetEnvironmentVariable('Path','User')
foreach ($v in 'JAVA_HOME','ANDROID_HOME','ANDROID_SDK_ROOT','ANDROID_NDK_HOME','VULKAN_SDK') {
  if (-not (Get-Item "env:$v" -ErrorAction SilentlyContinue)) {
    $val = [Environment]::GetEnvironmentVariable($v,'User'); if (-not $val) { $val = [Environment]::GetEnvironmentVariable($v,'Machine') }
    Set-Item "env:$v" $val
  }
}
$env:UTWW_VERSION_NAME = $Version
$env:UTWW_VERSION_CODE = $VersionCode
$sdlSrc = 'C:/Dev/deps/SDL'
$sdlArg = if (Test-Path $sdlSrc) { "-DUTWW_SDL_SOURCE_DIR=$sdlSrc" } else { '' }

if (-not $SkipWindows) {
  Write-Host '== Windows ==' -ForegroundColor Cyan
  $vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath
  $bin = "$buildRoot\win-$Config"
  # Run configure+build inside a vcvars64 environment.
  $cmd = "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && cmake -S `"$root`" -B `"$bin`" -G Ninja -DCMAKE_BUILD_TYPE=$Config $sdlArg && cmake --build `"$bin`""
  cmd /c $cmd
  if ($LASTEXITCODE -ne 0) { throw 'Windows build failed' }
  $out = "$root\dist\windows"; New-Item -ItemType Directory -Force $out | Out-Null
  Copy-Item "$bin\UntilTheWorldWakes.exe" $out -Force
  Get-ChildItem $bin -Filter *.dll | Copy-Item -Destination $out -Force
}

if (-not $SkipAndroid) {
  Write-Host '== Android ==' -ForegroundColor Cyan
  Push-Location "$root\android"
  try {
    $task = if ($Config -eq 'Release') { 'assembleRelease' } else { 'assembleDebug' }
    $gArgs = @($task)
    if (Test-Path $sdlSrc) { $env:UTWW_SDL_SOURCE_DIR = $sdlSrc }
    & .\gradlew.bat @gArgs
    if ($LASTEXITCODE -ne 0) { throw 'Android build failed' }
  } finally { Pop-Location }
  $apk = Get-ChildItem "$buildRoot\android\app" -Recurse -Filter '*.apk' | Sort-Object LastWriteTime | Select-Object -Last 1
  $out = "$root\dist\android"; New-Item -ItemType Directory -Force $out | Out-Null
  Copy-Item $apk.FullName "$out\UntilTheWorldWakes-$Version-$($Config.ToLower()).apk" -Force
}
Write-Host 'Build complete: dist\' -ForegroundColor Green