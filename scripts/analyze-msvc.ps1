$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root "build"
$obj = Join-Path $build "analyze-xlive.obj"
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"

New-Item -ItemType Directory -Force -Path $build | Out-Null

if (-not (Test-Path -LiteralPath $vswhere)) {
    throw "vswhere.exe was not found. Install Visual Studio 2022 or Visual Studio 2022 Build Tools."
}

$vsInstall = & $vswhere -latest -products * -version "[17.0,18.0)" -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsInstall) {
    throw "Visual Studio 2022 with MSVC x86/x64 tools was not found."
}

$vsDevCmd = Join-Path $vsInstall "Common7\Tools\VsDevCmd.bat"
if (-not (Test-Path -LiteralPath $vsDevCmd)) {
    throw "VsDevCmd.bat was not found at: $vsDevCmd"
}

$command = "`"$vsDevCmd`" -arch=x86 -host_arch=x86 >nul && cl /nologo /analyze /std:c++17 /W4 /permissive- /GR- /sdl /MT /D WIN32_LEAN_AND_MEAN /D NOMINMAX /D _CRT_SECURE_NO_WARNINGS /c `"$root\src\xlive.cpp`" /Fo`"$obj`""
cmd.exe /d /s /c $command
if ($LASTEXITCODE -ne 0) {
    throw "MSVC analysis failed with exit code $LASTEXITCODE"
}
