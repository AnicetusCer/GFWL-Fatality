# GFWL Fatality

## I Just want to fight now Quick Start!

1. Download the latest release ZIP from the GitHub Releases page.
2. Extract the ZIP (the important file is xlive.dll)
3. Windows Installer: double-click `install-windows.cmd`.
4. Steam Deck (linux) Installer: double-click `install-steamdeck.desktop` in Desktop Mode.
5. Play the game.

The installers (step 3 & 4) are convenience wrappers. All they do is copy `xlive.dll` next to the game binary:

```text
Mortal Kombat Arcade Kollection/BINARIES/WIN32/xlive.dll
```

Steam Deck setup should also be useful on most Linux distributions running the Windows version of MKAK through Proton or Wine. If Wine/Proton does not pick up the local DLL automatically, set a DLL override for `xlive` to `native,builtin`.

## Why This Exists

One evening I had a hankering for some early Mortal Kombat, only to discover that "Games for Windows - LIVE (GFWL)" had stepped into the arena and was blocking the fight before the first round could begin. Somewhere between the title screen refusing to hear "Enter" and the ghost of a deprecated overlay demanding tribute, Raiden, defender of Earthrealm, clearly had no choice but to charge me with saving the tournament.

This tiny compatibility shim is the result and the Tornament is saved! I probably would have walked away from the whole mini-quest without AI's help, but together we performed the ancient developer ritual: read logs, stare at ordinals, appease the stack, and performed a Fatality on the old GFWL interface so the fighting can continue.

GFWL Fatality is a small `xlive.dll` compatibility shim for **Mortal Kombat Arcade Kollection** on Windows (+Proton or Wine on linux). It replaces the need to install the deprecated GFWL runtime which was blocking access to the game's interface. 

The project is intentionally narrow. It is not a general GFWL replacement and it does not implement online multiplayer, marketplace, achievements sync, or Microsoft account services.

This repo is public-source so other preservation projects can study or fork the approach, for games with similar legacy issues, who knows maybe someone out there will get online services working for a real tornament!

FIGHT!

## Current Target

- Game: Mortal Kombat Arcade Kollection
- Steam default path: `C:\Program Files (x86)\Steam\steamapps\common\Mortal Kombat Arcade Kollection`
- Game executable: `BINARIES\WIN32\MKHDGame.exe`
- Shim install location: `BINARIES\WIN32\xlive.dll`

## What Works

- Starts the game without installing the legacy Microsoft GFWL runtime.
- Presents the game with a local signed-in profile state.
- Allows MKAK's Unreal `OnlineSubsystemLive` startup path to complete far enough for local play. This does not restore online GFWL services.
- Unblocks the title-screen `Press Enter` flow. Without a completed GFWL local-profile/guide handoff, MKAK can reach the title screen but ignore Enter because the game is still waiting for the GFWL profile flow to finish.

## Build Requirements

- Windows 10 or newer
- CMake 3.20 or newer
- Visual Studio 2022 Build Tools
- MSVC v143 C++ toolset with x86 compiler support
- Windows SDK

The DLL must be built as 32-bit x86 because MKAK is a 32-bit game.

The project now builds through CMake. `scripts\build-vs2022.ps1` prefers the Visual Studio 2022 Win32 generator and the CMake project fails early if configured as 64-bit.

## Build

From the repository root:

```powershell
.\scripts\build-vs2022.ps1
```

The output DLL is written to:

```text
build\Release\xlive.dll
```

## Install For Mortal Kombat Arcade Kollection

The Windows installer automatically checks Steam's configured library folders, including libraries on drives other than `C:`. Close the game, then run `scripts\install-windows.cmd` (or `scripts\install-mkak.ps1` from PowerShell).

The installer backs up any existing local `xlive.dll`, then copies the replacement to:

```text
Mortal Kombat Arcade Kollection\BINARIES\WIN32\xlive.dll
```

If automatic detection fails, pass the game's full directory explicitly:

```powershell
.\scripts\install-mkak.ps1 -GamePath "D:\SteamLibrary\steamapps\common\Mortal Kombat Arcade Kollection"
```

Start the game normally from Steam after installation.

If you want to return to the Microsoft GFWL runtime path, remove this local `xlive.dll` from the game folder.

## Logs

The shim writes a diagnostic log next to the game executable:

```text
BINARIES\WIN32\xlive-local-profile.log
```

The game's Unreal log is usually at:

```text
MKHDGame\Logs\Launch.log
```

Healthy startup should not contain:

```text
Failed to init online subsytem
```

It should reach lines similar to:

```text
OnReadProfileSettingsComplete 0
PostLogin
```

## Technical Notes

Mortal Kombat Arcade Kollection imports a broad `xlive.dll` surface by ordinal. The critical startup fix for this title was matching the actual one-argument call shape of `XPresenceInitialize`; an incorrect stdcall signature corrupts the stack and prevents `OnlineSubsystemLive` from initializing.

The shim stubs network, session, storage, profile, notification, and guide calls enough for the game to run with a local profile. It does not connect to GFWL services.

More detail:

- [MKAK compatibility notes](docs/mkak-notes.md)
- [Forking and adapting notes](docs/forking.md)
- [Steam Deck and Proton notes](docs/steam-deck-proton.md)

## License And Attribution

This repository is licensed under the GNU Lesser General Public License version 2.1 only (`LGPL-2.1-only`). See [LICENSE](LICENSE) and [COPYING](COPYING.md).

This project was developed with reference to XLiveLessNess/XLLN's exported `xlive.dll` surface, GFWL behavior, and the archived `jforkster/xliveless` fork. See [NOTICE](NOTICE.md) and [third_party/licenses/XLiveLessNess-LGPL-2.1.md](third_party/licenses/XLiveLessNess-LGPL-2.1.md).
