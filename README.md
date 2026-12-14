# Script Hook: Linux Strikes Back

Makes the *LEGO Star Wars: The Skywalker Saga* script mods work on Linux (Steam + Proton), and adds
controller support with the game's own button icons.

This project ships **no game files and no other author's mods**. You download the Script Hook and the mods
from their authors; `patch.py` fixes your own copies, and a small plugin of ours is added next to them.

Tested with Proton 11 and game build 11152800 (`LEGOSTARWARSSKYWALKERSAGA_DX11.exe`). Not tested on Windows.

## Drag-and-drop installation (experimental)

Download `linux-strikes-back-drop.zip` and follow [INSTALL.txt](INSTALL.txt). No terminal or Python is needed by players. Live Proton testing of this loader is pending. This replaces the original loader and applies the same fixes on disk at launch. Use only one installation method. Developers can run `bash build.sh drop` with the original extracted folders beside this repository, Python 3, GNU binutils and MinGW-w64.
## Requirements

- The game on Steam, run with Proton.
- From Nexus Mods, by their authors:
  - **Script Hook** for The Skywalker Saga (LestatRhodes / jedijosh920),
  - [Character Customization](https://nexusmods.com/legostarwarstheskywalkersaga/mods/114) 1.0.1 (jedijosh920),
  - **JetPack Mod** 1.2.1 (jedijosh920).
- `python3` and `binutils` (`as`, `ld`, `objcopy`) to run the patcher.

No DirectX SDK or Visual C++ Redistributable install is needed: Proton and DXVK provide those libraries.

## Install

1. Copy the Script Hook into the game folder and each mod into its `scripts/` folder, as their pages say.
2. Download `script-hook-linux-strikes-back.zip` from the Releases page and extract it anywhere.
3. With the game closed:
   ```sh
   python3 patch.py "$HOME/.local/share/Steam/steamapps/common/LEGO Star Wars - The Skywalker Saga"
   ```
4. In Steam, set the game's launch options to `WINEDLLOVERRIDES="dinput8=n,b" %command%`.
5. Play in **borderless** or windowed mode.

To go back: `python3 patch.py "<game folder>" --undo`.

## Controls

| Action | Controller (Xbox names) | Keyboard |
|---|---|---|
| Character loader | View + Y | F4 |
| JetPack menu | View + X | F3 |
| Enter the character creator | X, near the hologram | F |
| Move (hold to repeat) | D-pad up / down | Numpad 8 / 2 |
| Select | A | Numpad 5 |
| Back; leave the creator from its first page | B | Numpad 0 |
| Save in the creator with an automatic name (`PAD xx`) | A | type a name, Enter |

While a mod menu is open the game gets no controller input. A tap on View still opens the game's own screen.
The hints follow what you used last (keyboard and mouse, or controller).

Icon family: asked from Steam, or set in `scripts/LSWSSPad.ini` (`auto`, `xbox`, `ps4`, `ps5`, `switch`).

## What is fixed

Script Hook (`patch_hook.py`):

- no on-screen notice or menus under Proton (the overlay was tied to the foreground window);
- menus lost after a resolution change or alt-tab (stale render target);
- the long black screen on character changes, which did not cover the whole window.

JetPack (`patch_jetpack.py`):

- infinite flight and speed did nothing: the game update moved those fields. "Increase Jetpack Height" is
  disabled, its field was not found.

Character Customization (`patch_customizer.py`):

- 10 rows in every creator menu instead of 3;
- the "PRESS [F]" line in the middle of the screen is replaced by a button hint.

Plugin (`pad/`): controller input, button hints with the icons read at run time from your `GAME.DAT`, and a
"Loading..." notice.

## Known problems

- With the game paused, the hints can stay on screen and `X` / `F` can still enter the creator.
- Entering and leaving the creator are hidden behind the game's own splash art, read from your `GAME.DAT` (the mod's
  character swap would be visible otherwise).
- The Character Customization mod can crash on a loading screen (a stale player pointer in the Script Hook).
- PlayStation and Switch icons, and Steam's controller detection, have not been tried with those controllers.
- Entering the character creator has crashed the game twice; the cause is not known yet.
- A game update can break any of this. The patcher refuses files that are not the versions above.

## Notes

`knowledge/` records what was learned about the game, the hook and the mods (start at
`knowledge/INDEX.md`); `tools/` holds the scripts used to find it.

## Building

```sh
./build.sh            # dist/plugins/  (needs x86_64-w64-mingw32-gcc)
./build.sh release    # also the release zip
```

`debuglog/` is a developer plugin (`dist/plugins/LSWSSDebugLog.dll`, not in the release). Copied into
`scripts/`, it writes `ScriptHookDebug.log`: menus, mod states, exceptions and the keys pressed while the
game has focus. Do not share a log without reading it.

`deploy.py` copies a local `drag-and-drop/` folder into the game while it is closed.

## Credits

The Script Hook and both mods are the work of their authors. LEGO and Star Wars are trademarks of their
owners. This is an unofficial fan project, not affiliated with any of them.
