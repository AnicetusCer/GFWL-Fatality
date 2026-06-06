$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root "build"
$out = Join-Path $build "Release"

$cmake = Get-Command cmake.exe -ErrorAction SilentlyContinue
if (-not $cmake) {
    throw "cmake.exe was not found. Install the C++ CMake tools component in Visual Studio 2022 Build Tools."
}

$generators = @("Visual Studio 17 2022", "Ninja")
$configured = $false

foreach ($generator in $generators) {
    try {
        if ($generator -like "Visual Studio*") {
            & $cmake.Source -S $root -B $build -G $generator -A Win32
        } else {
            & $cmake.Source -S $root -B $build -G $generator -DCMAKE_BUILD_TYPE=Release
        }
        if ($LASTEXITCODE -eq 0) {
            $configured = $true
            break
        }
    } catch {
        Write-Host "CMake generator '$generator' was not usable: $_"
    }
}

if (-not $configured) {
    throw "CMake configure failed. Install Visual Studio 2022 Build Tools with the MSVC x86 toolset."
}

& $cmake.Source --build $build --config Release
if ($LASTEXITCODE -ne 0) {
    throw "Build failed with exit code $LASTEXITCODE"
}

$dll = Join-Path $out "xlive.dll"
if (-not (Test-Path -LiteralPath $dll)) {
    throw "Expected output was not found: $dll"
}

Get-FileHash -Algorithm SHA256 $dll | Format-List
