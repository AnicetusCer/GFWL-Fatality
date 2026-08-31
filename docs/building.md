# Building

GFWL Fatality builds as a 32-bit Windows DLL named `xlive.dll`.

## Requirements

- Windows 10 or newer
- CMake 3.20 or newer
- Visual Studio 2022 or Visual Studio 2022 Build Tools
- MSVC v143 C++ toolset with x86 compiler support
- Windows SDK

## Build Script

From the repository root:

```powershell
.\scripts\build-vs2022.ps1
```

The expected output is:

```text
build\Release\xlive.dll
```

## Windows Install Script

After building, install MKAK with:

```powershell
.\scripts\install-mkak.ps1
```

The script finds Steam through the Windows registry, reads Steam's library list, and locates MKAK using its app manifest. This works with Steam and library folders on drives other than `C:`.

If automatic detection fails, use `-GamePath` with the game's directory:

```powershell
.\scripts\install-mkak.ps1 -GamePath "D:\SteamLibrary\steamapps\common\Mortal Kombat Arcade Kollection"
```

The script backs up an existing local `xlive.dll` unless `-NoBackup` is supplied.

For double-click installation on Windows, use:

```text
scripts\install-windows.cmd
```

If the game is installed under `Program Files`, right-click the command file and choose **Run as administrator**.

## Release Bundle

Create a ZIP bundle containing the DLL, Windows installer, Steam Deck/Linux installer, license, and notices:

```powershell
.\scripts\package-release.ps1 -Version "0.1.0"
```

The bundle is written to:

```text
dist\GFWL-Fatality-0.1.0.zip
```

## CMake Presets

You can also build directly with CMake:

```powershell
cmake --preset vs2022-x86
cmake --build --preset release
```

The CMake project fails early if configured as a 64-bit build because MKAK is a 32-bit game and will not load a 64-bit DLL.

## Continuous Integration

The GitHub Actions workflow at `.github/workflows/windows-build.yml` runs on `windows-2022` and performs the same release checks:

- MSVC static analysis
- CMake Release build
- release bundle packaging
- DLL and ZIP artifact upload

## Release Checks

Before publishing a binary release:

- Build from a clean checkout.
- Run `.\scripts\analyze-msvc.ps1`.
- Confirm the DLL is 32-bit x86.
- Confirm `build\Release\xlive.dll` is the only binary being attached.
- Include the source code for the exact release tag.
- Test after uninstalling the legacy Microsoft GFWL redistributable.
