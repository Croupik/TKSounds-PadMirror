# Buduje TKSounds PadMirror (VST3 + Standalone) i testy jednostkowe.
#   .\build.ps1            -> Release
#   .\build.ps1 -Debug     -> Debug
#   .\build.ps1 -NoTests   -> bez uruchamiania testów
param([switch]$Debug, [switch]$NoTests)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$config = if ($Debug) { 'Debug' } else { 'Release' }

$cmake = (Get-Command cmake -ErrorAction SilentlyContinue).Source
if (-not $cmake) {
    $vsCmake = 'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
    if (Test-Path $vsCmake) { $cmake = $vsCmake } else { throw 'Nie znaleziono cmake (zainstaluj CMake albo Visual Studio z obsługą CMake).' }
}

$build = Join-Path $root 'build'
& $cmake -S $root -B $build -G 'Visual Studio 18 2026' -A x64
if ($LASTEXITCODE -ne 0) { throw 'cmake configure failed' }

& $cmake --build $build --config $config --parallel --target PadMirror_VST3 PadMirror_Standalone PadMirrorTests
if ($LASTEXITCODE -ne 0) { throw 'build failed' }

$artefacts = Join-Path $build "PadMirror_artefacts\$config"
Write-Host ''
Write-Host "VST3:       $artefacts\VST3\TKSounds PadMirror.vst3"
Write-Host "Standalone: $artefacts\Standalone\TKSounds PadMirror.exe"

if (-not $NoTests) {
    $tests = Join-Path $build "PadMirrorTests_artefacts\$config\PadMirrorTests.exe"
    & $tests
    if ($LASTEXITCODE -ne 0) { throw 'unit tests failed' }
}
