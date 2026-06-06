# Forking And Adapting Notes

GFWL Fatality is maintained as a dedicated Mortal Kombat Arcade Kollection fix. Other GFWL-era games may need similar preservation work, but they should be treated as separate compatibility targets.

## What To Preserve

Keep these principles if you fork this project:

- Keep the shim local-only unless you intentionally implement and test more.
- Do not ship Microsoft GFWL binaries, game files, Steam files, crash dumps, or user logs.
- Keep the LGPL-2.1-only license and the XLiveLessNess/XLLN and archived xliveless attribution chain.
- Document the exact game executable, install path, and tested game version.
- Prefer narrow game-specific fixes over broad behavior guesses.

## How To Investigate Another Game

Start by answering these questions:

- Which `xlive.dll` exports does the game import, and are they imported by name or ordinal?
- Which GFWL call fails first in the game's own log?
- Does the game require a signed-in local profile, the guide UI flow, profile settings, storage, achievements, sessions, or voice?
- Does the game call any ordinal with a different function signature than old xliveless-style stubs expect?
- Does the game need a fake UI notification/open-close sequence before it gives input back to its own menu?

The MKAK fix is a useful example because the original symptom looked like broken keyboard input. The real issue was that the game was waiting for the GFWL local-profile flow to complete before it accepted the title-screen Enter press.

## Why Vanilla Xliveless Was Not Enough For MKAK

The archived `jforkster/xliveless` code exports `XPresenceInitialize` as a three-argument stdcall function at ordinal `5313`.

MKAK calls ordinal `5313` with one argument. With a three-argument stdcall export, the callee returns with the wrong stack cleanup for this title. That corrupts execution and prevents Unreal's `OnlineSubsystemLive` path from completing correctly.

MKAK also expects enough of the local-profile and guide-notification flow to happen before title-screen input is accepted. GFWL Fatality reports a local signed-in profile, queues the relevant notifications, and performs the small faux guide open/close handoff needed by this game.

## What This Shim Does Not Do

This shim does not provide:

- online GFWL login
- multiplayer services
- marketplace services
- cloud/profile sync
- real achievements sync
- a general compatibility guarantee for other games

Those features should not be implied in release notes or issue responses.
