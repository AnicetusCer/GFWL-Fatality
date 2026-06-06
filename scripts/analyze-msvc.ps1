$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root "build"
$obj = Join-Path $build "analyze-xlive.obj"
$vsDevCmd = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat"

New-Item -ItemType Directory -Force -Path $build | Out-Null

if (-not (Test-Path -LiteralPath $vsDevCmd)) {
    throw "Visual Studio 2022 Build Tools were not found at: $vsDevCmd"
}

$command = "`"$vsDevCmd`" -arch=x86 -host_arch=x86 >nul && cl /nologo /analyze /std:c++17 /W4 /permissive- /GR- /sdl /MT /D WIN32_LEAN_AND_MEAN /D NOMINMAX /D _CRT_SECURE_NO_WARNINGS /c `"$root\src\xlive.cpp`" /Fo`"$obj`""
cmd.exe /d /s /c $command
if ($LASTEXITCODE -ne 0) {
    throw "MSVC analysis failed with exit code $LASTEXITCODE"
}
