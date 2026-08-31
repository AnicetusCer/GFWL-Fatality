param(
    [string]$GamePath = "",
    [string]$DllPath = "",
    [switch]$NoBackup
)

$ErrorActionPreference = "Stop"

$gameName = "Mortal Kombat Arcade Kollection"
$steamAppId = "205350"

function Get-UniqueExistingDirectories {
    param([string[]]$Paths)

    $seen = @{}
    foreach ($path in $Paths) {
        if ([string]::IsNullOrWhiteSpace($path)) {
            continue
        }

        $expandedPath = [Environment]::ExpandEnvironmentVariables($path.Trim())
        if ((Test-Path -LiteralPath $expandedPath -PathType Container) -and -not $seen.ContainsKey($expandedPath)) {
            $seen[$expandedPath] = $true
            $expandedPath
        }
    }
}

function Get-SteamInstallPaths {
    $paths = @()
    $registryLocations = @(
        @{ Path = "HKCU:\Software\Valve\Steam"; Property = "SteamPath" },
        @{ Path = "HKLM:\Software\Valve\Steam"; Property = "InstallPath" },
        @{ Path = "HKLM:\Software\WOW6432Node\Valve\Steam"; Property = "InstallPath" }
    )

    foreach ($location in $registryLocations) {
        try {
            $value = Get-ItemPropertyValue -LiteralPath $location.Path -Name $location.Property -ErrorAction Stop
            if ($value) {
                $paths += $value
            }
        }
        catch {
            # This registry location is not present for every Steam installation.
        }
    }

    if (${env:ProgramFiles(x86)}) {
        $paths += Join-Path ${env:ProgramFiles(x86)} "Steam"
    }
    if ($env:ProgramFiles) {
        $paths += Join-Path $env:ProgramFiles "Steam"
    }

    Get-UniqueExistingDirectories -Paths $paths
}

function ConvertFrom-VdfPath {
    param([string]$Path)

    # Valve's VDF format escapes backslashes and quotation marks.
    $Path.Replace('\\', '\').Replace('\"', '"')
}

function Get-SteamLibraryPaths {
    param([string[]]$SteamInstallPaths)

    $paths = @($SteamInstallPaths)
    foreach ($steamPath in $SteamInstallPaths) {
        $libraryFile = Join-Path $steamPath "steamapps\libraryfolders.vdf"
        if (-not (Test-Path -LiteralPath $libraryFile -PathType Leaf)) {
            continue
        }

        $content = Get-Content -LiteralPath $libraryFile -Raw

        # Current Steam format: numbered objects containing a "path" property.
        foreach ($match in [regex]::Matches($content, '"path"\s*"((?:\\.|[^"])*)"')) {
            $paths += ConvertFrom-VdfPath $match.Groups[1].Value
        }

        # Legacy Steam format: numbered keys whose values are library paths.
        foreach ($match in [regex]::Matches($content, '(?m)^\s*"\d+"\s*"((?:\\.|[^"])*)"')) {
            $paths += ConvertFrom-VdfPath $match.Groups[1].Value
        }
    }

    Get-UniqueExistingDirectories -Paths $paths
}

function Get-MkakGamePath {
    param(
        [string[]]$LibraryPaths,
        [System.Collections.Generic.List[string]]$SearchedPaths
    )

    foreach ($libraryPath in $LibraryPaths) {
        $steamAppsPath = Join-Path $libraryPath "steamapps"
        $installDirectories = @()
        $manifestPath = Join-Path $steamAppsPath "appmanifest_$steamAppId.acf"

        if (Test-Path -LiteralPath $manifestPath -PathType Leaf) {
            $manifest = Get-Content -LiteralPath $manifestPath -Raw
            $installDirMatch = [regex]::Match($manifest, '"installdir"\s*"((?:\\.|[^"])*)"')
            if ($installDirMatch.Success) {
                $installDirectories += ConvertFrom-VdfPath $installDirMatch.Groups[1].Value
            }
        }

        # Also try the known directory name in case the manifest is unavailable.
        $installDirectories += $gameName
        foreach ($installDirectory in ($installDirectories | Select-Object -Unique)) {
            $candidate = Join-Path (Join-Path $steamAppsPath "common") $installDirectory
            $SearchedPaths.Add($candidate)
            if (Test-Path -LiteralPath (Join-Path $candidate "BINARIES\WIN32") -PathType Container) {
                return $candidate
            }
        }
    }

    return $null
}

$root = Split-Path -Parent $PSScriptRoot
if (-not $DllPath) {
    $DllPath = Join-Path $root "build\Release\xlive.dll"
    if (-not (Test-Path -LiteralPath $DllPath)) {
        $bundledDll = Join-Path $PSScriptRoot "xlive.dll"
        if (Test-Path -LiteralPath $bundledDll) {
            $DllPath = $bundledDll
        }
    }
}

if (-not $GamePath) {
    $searchedPaths = [System.Collections.Generic.List[string]]::new()
    $steamPaths = @(Get-SteamInstallPaths)
    $libraryPaths = @(Get-SteamLibraryPaths -SteamInstallPaths $steamPaths)
    $GamePath = Get-MkakGamePath -LibraryPaths $libraryPaths -SearchedPaths $searchedPaths

    if (-not $GamePath) {
        $searchedText = if ($searchedPaths.Count) {
            "`nSearched:`n  " + ($searchedPaths -join "`n  ")
        }
        else {
            "`nNo Steam installation was found in the Windows registry or standard Program Files locations."
        }
        throw "Mortal Kombat Arcade Kollection was not found automatically.$searchedText`nRun this installer with -GamePath followed by the game's full path."
    }

    Write-Host "Found Mortal Kombat Arcade Kollection: $GamePath"
}

$win32Path = Join-Path $GamePath "BINARIES\WIN32"
$target = Join-Path $win32Path "xlive.dll"

if (-not (Test-Path -LiteralPath $DllPath)) {
    throw "Source DLL was not found: $DllPath. Build first with .\scripts\build-vs2022.ps1."
}

if (-not (Test-Path -LiteralPath $win32Path)) {
    throw "MKAK WIN32 folder was not found: $win32Path"
}

$process = Get-Process MKHDGame -ErrorAction SilentlyContinue
if ($process) {
    throw "MKHDGame.exe is running. Close the game before installing."
}

if ((Test-Path -LiteralPath $target) -and -not $NoBackup) {
    $stamp = Get-Date -Format "yyyyMMdd-HHmmss"
    $backup = Join-Path $win32Path "xlive.dll.backup-$stamp"
    Copy-Item -LiteralPath $target -Destination $backup -Force
    Write-Host "Backed up existing xlive.dll to: $backup"
}

Copy-Item -LiteralPath $DllPath -Destination $target -Force

Write-Host "Installed: $target"
Write-Host ""
Write-Host "Installed DLL hash:"
Get-FileHash -Algorithm SHA256 $target | Format-List
