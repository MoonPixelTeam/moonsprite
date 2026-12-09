param(
  [switch]$Run,
  [switch]$CoreOnly,
  [switch]$Test,
  [string[]]$Targets,
  [ValidateRange(0,4)][int]$Jobs = 0
)
$ErrorActionPreference = 'Stop'
$nativeRoot = Split-Path $PSScriptRoot -Parent
& python (Join-Path $PSScriptRoot 'check-ui-dialog-footers.py')
if ($LASTEXITCODE -ne 0) { throw 'Dialog footer layout check failed.' }
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'Install Visual Studio 2022 Desktop development with C++ and CMake tools.' }
$cmake = Join-Path $vs 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe'
$ctest = Join-Path (Split-Path $cmake -Parent) 'ctest.exe'
$build = Join-Path $nativeRoot $(if($CoreOnly){'build-core'}else{'build'})
# Use spare memory rather than CPU count alone: this editor has large C++ units.
# Explicit -Jobs 1..4 stays authoritative; 0 chooses a bounded machine default.
if ($Jobs -eq 0) {
  # Keep a previously selected concurrency: changing /MP forces a full recompile.
  $existingBuildCache = Join-Path $build 'CMakeCache.txt'
  if (Test-Path -LiteralPath $existingBuildCache) {
    $configuredJobs = [regex]::Match((Get-Content -LiteralPath $existingBuildCache -Raw), '(?m)^MOONSPRITE_COMPILE_JOBS:STRING=([1-4])\r?$')
    if ($configuredJobs.Success) { $Jobs = [int]$configuredJobs.Groups[1].Value }
  }
}
if ($Jobs -eq 0) {
  $freeBuildMemoryGB = (Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory / 1MB
  $memoryJobs = if ($freeBuildMemoryGB -ge 5) { 4 } elseif ($freeBuildMemoryGB -ge 2.5) { 3 } else { 2 }
  $Jobs = [math]::Min($memoryJobs, [Environment]::ProcessorCount)
}

$app = if($CoreOnly){'OFF'}else{'ON'}
New-Item -ItemType Directory -Force -Path $build | Out-Null
# Hold one OS-backed writer lock through configure, compile and tests. Never retry blindly.
try { $buildLock = [IO.File]::Open((Join-Path $build 'moonsprite-build.lock'), 'OpenOrCreate', 'ReadWrite', 'None') }
catch { throw 'Another MoonSprite build owns this build directory. Wait for it to finish.' }
$elapsed = [Diagnostics.Stopwatch]::StartNew()
try {
  if (!$CoreOnly -and !(Test-Path -LiteralPath (Join-Path $nativeRoot 'build/libvpx/x64/Release/vpxmt.lib'))) {
    & (Join-Path $PSScriptRoot 'bootstrap-video.ps1')
  }
  $cachePath = Join-Path $build 'CMakeCache.txt'
  $reuseConfiguration = $false
  if (Test-Path -LiteralPath $cachePath) {
    $cache = Get-Content -LiteralPath $cachePath -Raw
    $reuseConfiguration = $cache.Contains("MOONSPRITE_BUILD_APP:BOOL=$app") -and
      $cache.Contains("MOONSPRITE_COMPILE_JOBS:STRING=$Jobs") -and
      $cache.Contains('CMAKE_GENERATOR:INTERNAL=Visual Studio 17 2022') -and
      $cache.Contains("CMAKE_HOME_DIRECTORY:INTERNAL=$($nativeRoot.Replace('\','/'))") -and
      (Test-Path -LiteralPath (Join-Path $build 'ZERO_CHECK.vcxproj'))
  }
  # ZERO_CHECK tracks CMake inputs and regenerates when needed during the build.
  if (!$reuseConfiguration) {
    & $cmake -S $nativeRoot -B $build -G 'Visual Studio 17 2022' -A x64 '-DCMAKE_BUILD_TYPE=Release' "-DMOONSPRITE_BUILD_APP=$app" "-DMOONSPRITE_COMPILE_JOBS=$Jobs"
    if ($LASTEXITCODE -ne 0) { throw 'Configure failed' }
  }
  $configured = $elapsed.Elapsed.TotalSeconds
  # Default builds the deliverable, not every test executable in the repository.
  $buildArgs = @('--build', $build, '--config', 'Release', '--parallel', '1')
  if ($Targets) { $buildArgs += @('--target') + $Targets }
  elseif (!$Test) { $buildArgs += @('--target', $(if($CoreOnly){'moon-core-tests'}else{'moonsprite-native'})) }
  & $cmake @buildArgs -- /nodeReuse:false /v:minimal
  if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
  $compiled = $elapsed.Elapsed.TotalSeconds
  if ($Test) {
    & $ctest --test-dir $build -C Release --output-on-failure --parallel $Jobs
    if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
  }
  $timing = [ordered]@{ timestamp=(Get-Date).ToString('o'); configureSeconds=[math]::Round($configured,2); buildSeconds=[math]::Round($compiled-$configured,2); totalSeconds=[math]::Round($elapsed.Elapsed.TotalSeconds,2); compilerJobs=$Jobs; targets=$Targets; fullTests=[bool]$Test }
  $timing | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $build 'last-build-timing.json') -Encoding utf8
  Write-Host ("Configure {0:n1}s; build {1:n1}s; total {2:n1}s" -f $configured,($compiled-$configured),$elapsed.Elapsed.TotalSeconds)
} finally { $buildLock.Dispose() }
if ($Run -and !$CoreOnly) { & (Join-Path $nativeRoot 'start-native.bat') }
