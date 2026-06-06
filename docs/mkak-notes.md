# Mortal Kombat Arcade Kollection Notes

## Problem

Mortal Kombat Arcade Kollection can launch without a local `xlive.dll`, but the title-screen `Press Enter` flow depends on the Games for Windows - LIVE profile path. With the original Microsoft runtime installed, pressing Enter opens the GFWL profile UI; after a local profile is selected, the game accepts menu input.

## Compatibility Approach

The shim reports a local profile to the game's GFWL integration and provides enough exported `xlive.dll` functions for Unreal's `OnlineSubsystemLive` to initialize.

The most important startup behavior is:

- `XLiveInitializeEx` returns success.
- `XNetStartup` and `XOnlineStartup` return success.
- `XHVCreateEngine` returns a lightweight dummy voice engine.
- `XUserGetSigninInfo` reports local user `Player1`.
- `XUserGetSigninState` reports local sign-in state.
- `XPresenceInitialize` uses the one-argument stdcall signature used by this game.

The shim also emulates the important part of the old guide/profile handoff. On the real Microsoft runtime, pressing Enter at the title screen opens the GFWL profile UI until a local profile is selected. After the profile UI closes, MKAK starts accepting title-screen input. GFWL Fatality makes that flow complete locally without showing the deprecated overlay.

## Key Discovery

The visible symptom was that Enter appeared to stop working on the title screen. The underlying issue was not the keyboard path by itself. The game was waiting for the GFWL local-profile state and guide notifications before handing input back to the game menu.

The older xliveless-style `XPresenceInitialize` signature also mattered. MKAK calls ordinal `5313` with one argument, so a three-argument stdcall export corrupts the stack for this title.

## Known Scope

This shim is for local play preservation. It does not implement real GFWL online services.

## Tested Install Path

```text
C:\Program Files (x86)\Steam\steamapps\common\Mortal Kombat Arcade Kollection\BINARIES\WIN32\xlive.dll
```

## Useful Logs

Shim log:

```text
BINARIES\WIN32\xlive-local-profile.log
```

Unreal log:

```text
MKHDGame\Logs\Launch.log
```
