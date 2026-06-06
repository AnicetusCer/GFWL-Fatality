# Steam Deck And Proton Notes

Steam Deck/Proton support is plausible but currently unverified for GFWL Fatality.

MKAK is a 32-bit Windows game and GFWL Fatality is a 32-bit Windows `xlive.dll`. In principle, Proton/Wine should load the local DLL from the game's `BINARIES/WIN32` folder before looking elsewhere, the same way Windows does.

The same installer approach should be useful on most Linux distributions when the Windows version of MKAK is run through Proton or Wine. If Wine/Proton does not load the local `xlive.dll` automatically, set a DLL override for `xlive` to `native,builtin`.

## Current Evidence

Public compatibility data suggests MKAK can run under Proton with local GFWL replacement DLLs, but that does not prove this exact shim has been tested.

Relevant public references:

- SteamDB lists app `205350` with game directory `Mortal Kombat Arcade Kollection` and a Proton runtime recommendation.
- ShareDeck has a page for `Mortal Kombat Kollection` app `205350`.
- Steam Deck community posts describe MKAK working when GFWL is replaced locally.

## Test Plan

On Steam Deck desktop mode:

1. Copy the release bundle to the Steam Deck.
2. Extract it in Desktop Mode.
3. Try opening `install-steamdeck.desktop`.

If SteamOS asks, mark the launcher trusted/executable first.

You can also run:

```bash
bash ./install-steamdeck.sh
```

The script tries the common Steam and Flatpak Steam library paths. If MKAK is installed elsewhere, pass the game path explicitly:

```bash
bash ./install-steamdeck.sh "$HOME/.steam/steam/steamapps/common/Mortal Kombat Arcade Kollection"
```

The installer copies `xlive.dll` into:

```text
Mortal Kombat Arcade Kollection/BINARIES/WIN32/xlive.dll
```

Then:

1. Start the game through Steam using Proton.
2. Confirm the game reaches the title screen.
3. Press Enter or the mapped controller confirm button.
4. Confirm the game proceeds into the menu.

If the game still tries to install GFWL before launch, check the Steam install script/VDF behavior for this title. That is separate from whether the local DLL works once the game executable starts.

## Expected Limitations

This shim still does not implement online GFWL services. A successful Proton test should only claim local play/menu access unless more behavior is specifically tested.
