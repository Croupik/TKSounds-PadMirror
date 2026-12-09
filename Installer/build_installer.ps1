# Builds the Windows installer of TKSounds PadMirror.
#   .\Installer\build_installer.ps1            build the plugin (build.ps1) and the installer
#   .\Installer\build_installer.ps1 -NoBuild   installer only, from the existing build\ folder
# Needs Inno Setup 6 (https://jrsoftware.org/isinfo.php). Output: Installer\Output\TKSounds_PadMirror_<version>_Setup.exe
param([switch]$NoBuild)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

if (-not $NoBuild) {
    & (Join-Path $root 'build.ps1')
    if ($LASTEXITCODE -ne 0) { throw 'build.ps1 failed' }
}

$vst3 = Join-Path $root 'build\PadMirror_artefacts\Release\VST3\TKSounds PadMirror.vst3'
$exe  = Join-Path $root 'build\PadMirror_artefacts\Release\Standalone\TKSounds PadMirror.exe'
if (-not (Test-Path $vst3) -or -not (Test-Path $exe)) { throw 'No Release build found - run without -NoBuild' }

# version from CMakeLists.txt: project(PADMIRROR VERSION x.y.z ...)
$cm = Get-Content (Join-Path $root 'CMakeLists.txt') -Raw
if ($cm -notmatch 'project\s*\(\s*PADMIRROR\s+VERSION\s+([0-9.]+)') { throw 'Version not found in CMakeLists.txt' }
$version = $Matches[1]

$iscc = @("$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
          "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
          "$env:ProgramFiles\Inno Setup 6\ISCC.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $iscc) { throw 'Inno Setup 6 (ISCC.exe) not found' }

& $iscc "/DAppVersion=$version" (Join-Path $PSScriptRoot 'PadMirror.iss')
if ($LASTEXITCODE -ne 0) { throw 'ISCC failed' }
Get-Item (Join-Path $PSScriptRoot "Output\TKSounds_PadMirror_${version}_Setup.exe")
