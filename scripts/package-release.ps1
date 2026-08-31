param(
    [string]$Version = "dev"
)

$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$dll = Join-Path $root "build\Release\xlive.dll"
$dist = Join-Path $root "dist"
$bundleName = "GFWL-Fatality-$Version"
$bundle = Join-Path $dist $bundleName
$zip = Join-Path $dist "$bundleName.zip"

if (-not (Test-Path -LiteralPath $dll)) {
    throw "Release DLL was not found: $dll. Build first with .\scripts\build-vs2022.ps1."
}

if (Test-Path -LiteralPath $bundle) {
    Remove-Item -LiteralPath $bundle -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $bundle | Out-Null

Copy-Item -LiteralPath $dll -Destination (Join-Path $bundle "xlive.dll") -Force
Copy-Item -LiteralPath (Join-Path $PSScriptRoot "install-mkak.ps1") -Destination (Join-Path $bundle "install-mkak.ps1") -Force
Copy-Item -LiteralPath (Join-Path $PSScriptRoot "install-windows.cmd") -Destination (Join-Path $bundle "install-windows.cmd") -Force
Copy-Item -LiteralPath (Join-Path $PSScriptRoot "install-steamdeck.sh") -Destination (Join-Path $bundle "install-steamdeck.sh") -Force
Copy-Item -LiteralPath (Join-Path $PSScriptRoot "install-steamdeck.desktop") -Destination (Join-Path $bundle "install-steamdeck.desktop") -Force
Copy-Item -LiteralPath (Join-Path $root "LICENSE") -Destination (Join-Path $bundle "LICENSE.txt") -Force
Copy-Item -LiteralPath (Join-Path $root "COPYING.md") -Destination (Join-Path $bundle "COPYING.md") -Force
Copy-Item -LiteralPath (Join-Path $root "NOTICE.md") -Destination (Join-Path $bundle "NOTICE.md") -Force

@"
GFWL Fatality $Version

I Just want to fight now Quick Start!

1. Extract this ZIP.
2. Windows: double-click install-windows.cmd.
3. Steam Deck: double-click install-steamdeck.desktop in Desktop Mode.

The installers are convenience wrappers. All they really do is copy xlive.dll next to the game binary:
  Mortal Kombat Arcade Kollection/BINARIES/WIN32/xlive.dll

Steam Deck setup should also be useful on most Linux distributions running the Windows version of MKAK through Proton or Wine. If Wine/Proton does not pick up the local DLL automatically, set a DLL override for xlive to native,builtin.

Target:
  Mortal Kombat Arcade Kollection

Windows:
  Steam libraries are detected automatically, including libraries on other drives.
  Right-click install-windows.cmd and choose Run as administrator if the game is under Program Files.
  If detection fails, run install-mkak.ps1 with -GamePath and the game's full path.

Steam Deck / Linux:
  Copy this folder to the Deck.
  In Desktop Mode, try opening install-steamdeck.desktop.
  If SteamOS asks, mark it trusted/executable first.
  You can also run:
    bash ./install-steamdeck.sh

The installer copies xlive.dll into:
  Mortal Kombat Arcade Kollection/BINARIES/WIN32/xlive.dll

This is an unofficial local-profile compatibility shim. It does not provide online GFWL services.
"@ | Set-Content -LiteralPath (Join-Path $bundle "README.txt") -Encoding ASCII

if (Test-Path -LiteralPath $zip) {
    Remove-Item -LiteralPath $zip -Force
}
$bundleContents = Get-ChildItem -LiteralPath $bundle
Compress-Archive -LiteralPath $bundleContents.FullName -DestinationPath $zip -Force

Write-Host "Created: $zip"
Get-FileHash -Algorithm SHA256 $zip | Format-List
