<#
Builds Windows and Android from the same tree in one go.
  powershell -NoProfile -ExecutionPolicy Bypass -File scripts\build_all.ps1 [-Config Release] [-SkipWindows] [-SkipAndroid] [-CopyTo <dir>]
Produces dist\windows\UntilTheWorldWakes-<ver>-windows-x64.zip and
dist\android\UntilTheWorldWakes-<ver>-<config>-arm64.apk (debug-signed).
Intermediate files go to $env:UTWW_BUILD_ROOT (default C:\Dev\build\utww) so
OneDrive does not sync them. -CopyTo also copies both deliverables there.
#>
param(
  [ValidateSet('Debug','Release')][string]$Config = 'Release',
  [switch]$SkipWindows,
  [switch]$SkipAndroid,
  [string]$Version = '0.0.1',
  [int]$VersionCode = 1,
  [string]$CopyTo = '',
  [int]$GradleTimeoutMinutes = 40
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$buildRoot = if ($env:UTWW_BUILD_ROOT) { $env:UTWW_BUILD_ROOT } else { 'C:\Dev\build\utww' }
$env:UTWW_BUILD_ROOT = $buildRoot
$env:Path = [Environment]::GetEnvironmentVariable('Path','Machine') + ';' + [Environment]::GetEnvironmentVariable('Path','User')
foreach ($v in 'JAVA_HOME','ANDROID_HOME','ANDROID_SDK_ROOT','ANDROID_NDK_HOME','VULKAN_SDK') {
  if (-not (Get-Item "env:$v" -ErrorAction SilentlyContinue)) {
    $val = [Environment]::GetEnvironmentVariable($v,'User'); if (-not $val) { $val = [Environment]::GetEnvironmentVariable($v,'Machine') }
    if ($val) { Set-Item "env:$v" $val }
  }
}
$env:UTWW_VERSION_NAME = $Version
$env:UTWW_VERSION_CODE = $VersionCode
$sdlSrc = 'C:/Dev/deps/SDL'
$sdlArg = if (Test-Path $sdlSrc) { "-DUTWW_SDL_SOURCE_DIR=$sdlSrc" } else { '' }
$fwd = { param($p) $p -replace '\\','/' }
New-Item -ItemType Directory -Force $buildRoot | Out-Null
$outputs = @()

# Shared SPIR-V for both platforms (committed copies are used if glslc is missing).
& "$PSScriptRoot\compile_shaders.ps1" -Optional

if (-not $SkipWindows) {
  Write-Host '== Windows ==' -ForegroundColor Cyan
  $vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath
  if (-not $vs) { throw 'Visual Studio Build Tools not found' }
  $bin = "$buildRoot\win-$Config"
  $cmd = "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul 2>&1 && cmake -S `"$(& $fwd $root)`" -B `"$(& $fwd $bin)`" -G Ninja -DCMAKE_BUILD_TYPE=$Config $sdlArg && cmake --build `"$(& $fwd $bin)`""
  cmd /c $cmd
  if ($LASTEXITCODE -ne 0) { throw 'Windows build failed' }

  $stage = "$buildRoot\package\UntilTheWorldWakes"
  if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
  New-Item -ItemType Directory -Force $stage | Out-Null
  Copy-Item "$bin\UntilTheWorldWakes.exe" $stage
  Copy-Item "$root\assets" "$stage\assets" -Recurse
  @"
Until The World Wakes - walkable test $Version
Run UntilTheWorldWakes.exe (keep the assets folder next to it).
Requires a Vulkan 1.1 GPU driver; no other runtime needed.

Controls: WASD move, mouse look, Space jump.
Esc frees the mouse (Esc again quits), click to recapture.
Gamepad: left stick move, right stick look, A/South jump.
"@ | Set-Content "$stage\README.txt" -Encoding ASCII
  $out = "$root\dist\windows"; New-Item -ItemType Directory -Force $out | Out-Null
  $zip = "$out\UntilTheWorldWakes-$Version-windows-x64.zip"
  if (Test-Path $zip) { Remove-Item $zip -Force }
  # Entries are added by hand: Compress-Archive and ZipFile.CreateFromDirectory on
  # .NET Framework write '\' separators, which non-Windows unzippers mangle.
  Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
  $archive = [IO.Compression.ZipFile]::Open($zip, [IO.Compression.ZipArchiveMode]::Create)
  try {
    $base = Split-Path $stage -Parent
    foreach ($f in Get-ChildItem $stage -Recurse -File) {
      $name = $f.FullName.Substring($base.Length + 1) -replace '\\','/'
      [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $f.FullName, $name, [IO.Compression.CompressionLevel]::Optimal) | Out-Null
    }
  } finally { $archive.Dispose() }
  $outputs += $zip
  Write-Host "Windows: $zip"
}

if (-not $SkipAndroid) {
  Write-Host '== Android ==' -ForegroundColor Cyan
  if (Test-Path $sdlSrc) { $env:UTWW_SDL_SOURCE_DIR = $sdlSrc }
  $task = if ($Config -eq 'Release') { 'assembleRelease' } else { 'assembleDebug' }
  $log = "$buildRoot\gradle-$task.log"
  # Gradle output goes to a log that is tailed here; a hung step then shows
  # where it stopped instead of blocking silently.
  # Full path: cmd may not search the current directory (NoDefaultCurrentDirectoryInExePath).
  $p = Start-Process -FilePath 'cmd.exe' -WorkingDirectory "$root\android" -NoNewWindow -PassThru `
    -ArgumentList '/s', '/c', "`"`"$root\android\gradlew.bat`" --no-daemon --console=plain $task > `"$log`" 2>&1`""
  $null = $p.Handle # keeps ExitCode readable after exit
  $deadline = (Get-Date).AddMinutes($GradleTimeoutMinutes)
  $shown = 0
  while (-not $p.HasExited) {
    Start-Sleep -Seconds 5
    if (Test-Path $log) {
      $lines = @(Get-Content $log -ErrorAction SilentlyContinue)
      if ($lines.Count -gt $shown) { $lines[$shown..($lines.Count - 1)] | ForEach-Object { Write-Host "  $_" }; $shown = $lines.Count }
    }
    if ((Get-Date) -gt $deadline) { $p.Kill(); throw "Gradle timed out after $GradleTimeoutMinutes min; see $log" }
  }
  $lines = @(Get-Content $log -ErrorAction SilentlyContinue)
  if ($lines.Count -gt $shown) { $lines[$shown..($lines.Count - 1)] | ForEach-Object { Write-Host "  $_" } }
  if ($p.ExitCode -ne 0) { throw "Android build failed (exit $($p.ExitCode)); see $log" }

  $apkDir = "$buildRoot\android\app\outputs\apk\$($Config.ToLower())"
  $apk = Get-ChildItem $apkDir -Filter '*.apk' | Sort-Object LastWriteTime | Select-Object -Last 1
  if (-not $apk) { throw "No APK found in $apkDir" }
  $out = "$root\dist\android"; New-Item -ItemType Directory -Force $out | Out-Null
  $dst = "$out\UntilTheWorldWakes-$Version-$($Config.ToLower())-arm64.apk"
  Copy-Item $apk.FullName $dst -Force
  $outputs += $dst
  Write-Host "Android: $dst"
}

if ($CopyTo) {
  New-Item -ItemType Directory -Force $CopyTo | Out-Null
  foreach ($o in $outputs) { Copy-Item $o $CopyTo -Force }
  Write-Host "Copied deliverables to $CopyTo"
}
Write-Host 'Build complete: dist\' -ForegroundColor Green
