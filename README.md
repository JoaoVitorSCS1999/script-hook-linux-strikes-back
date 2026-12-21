# Script Hook: Linux Strikes Back

Makes the *LEGO Star Wars: The Skywalker Saga* script mods work on Linux (Steam + Proton) and Windows, and adds
controller support with the game's own button icons.

## Building the controller plugin

Set `MINHOOK_DIR` to the source directory of [MinHook](https://github.com/TsudaKageyu/minhook) with its include, src and LICENSE.txt files. It defaults to `../minhook`. The build links MinHook into the controller DLL. Players need no extra installation.

## Independent lightsaber colors

In the character creator, select **Character Class → a saber class → Saber Color**. Choose Default, Blue, Green, Purple, Yellow, Red or White. The original class determines abilities and fighting style. For Ahsoka or Ventress, choose **Left Saber Color**, then **Right Saber Color**. Each hand can keep its class default. Maul uses one color for both ends.

For example, select Ventress and choose Yellow on the left and Purple on the right. Her class label still describes the default red blades. Save normally and keep the matching `.saber` file beside the `.dat` when moving or sharing a character. Existing saves without a color file retain their original appearance.

[Download the all-in-one ZIP](https://github.com/JoaoVitorSCS1999/script-hook-linux-strikes-back/releases/latest/download/linux-strikes-back-all-in-one.zip) · [Compatibility and test notes](SABERS.md)

## All-in-one installation

Download **linux-strikes-back-all-in-one.zip**. It includes Script Hook, Character Customization 1.0.1, JetPack 1.2.1 and controller support. Character presets are excluded. Create `scripts/CharacterCustomizer/` for your own packs. No other mod downloads or terminal commands are needed.

1. Close the game. In Steam select **Manage → Browse local files**. Back up existing mod files and the scripts folder outside the game directory.
2. Extract the ZIP beside the game executable. Merge the scripts folder. Replace old mod DLLs, but keep your character saves, CustomizerData.dat and settings when upgrading.
3. **Linux (Proton) only:** in Steam, open **Properties → General → Launch Options** and enter

   `WINEDLLOVERRIDES="dinput8=n,b" %command%`

   **Windows:** skip this step. Windows loads `dinput8.dll` from the game folder by itself.

4. Launch in borderless or windowed mode. After loading, press **F2** or **View + D-pad Up**. Choose **2 / X** for JetPack (**F3** opens it directly). Characters are picked in the Datapad's "Created Characters" filter; the old F4 menu is hidden (see below).

For the Steam version on Windows and on Linux with Proton, game build 11152800 (the same files on both). Gameplay was tested under Proton; Windows is supported by the same Win32 binaries but has not been live-tested yet. Live gameplay testing of this combined build is pending. Avoid opening menus during loading. Entering the character creator may crash the game.

Original Script Hook by LestatRhodes. Character Customization and JetPack by jedijosh920. This is an unofficial Linux adaptation.

Build the combined archive with `bash build.sh unified` using the original extracted
mod folders beside the repository and both modules enabled in `unified.ini`.
The following alternative installation methods are for separate copies of the mods.
Use only one installation method.

## Drag-and-drop installation (experimental)

For the older patch-only method, use `linux-strikes-back-drop.zip` from v0.3.0 and follow [INSTALL.txt](INSTALL.txt). No terminal or Python is needed by players. Live Proton testing of this loader is pending. This replaces the original loader and applies the same fixes on disk at launch. Use only one installation method. Developers can run `bash build.sh drop` with the original extracted folders beside this repository, Python 3, GNU binutils and MinGW-w64.


## Unified local installation (experimental)

Run `bash build.sh` with MinGW-w64 installed. Keep the original extracted mod folders beside this repository, or supply their parent with `--sources PATH`. Edit `unified.ini` and run `python3 unified.py` with the game closed. Pass the game folder explicitly for other Steam libraries. Use this instead of the manual installation below. Set Steam launch options to `WINEDLLOVERRIDES="dinput8=n,b" %command%`.

F2 or View + D-pad Up toggles the menu. Choose 2 or X for jetpack, B to close. The F3 shortcut still works; the character menu (F4) is hidden unless `[DEBUG] CharacterMenu=1`. Avoid loading screens. Entering the character creator can crash the game on this build.

Reapply after changing the module switches. This replaces the two module DLLs, loader, hook, font and pad plugin, keeping the first originals in `.lsw-unified`. Run `python3 unified.py --undo` before installing other versions. Settings and character files stay in place.

## Created Characters in the Datapad

The Datapad's character page gets a new filter button, below "Extra" and above "ALL CHARACTERS", that lists every character file under
`scripts/CharacterCustomizer/` (subfolders too). A file you drop in the folder shows up the next time the page opens, with no list to edit.
Choosing one loads it with the free-play loader. It replaces the old F4 character menu, which is hidden.

On by default. Settings in `scripts/LSWSSPad.ini`:

```
[DATAPAD]
Enabled=1                    ; 0 turns the Datapad filter off
; DefaultDonor=BattleDroid   (icon used when the file's base character is not in the game's table)
; Diagnostics=1              (logs how a custom row differs from its template, in ScriptHookPad.log)
[DEBUG]
CharacterMenu=0              ; 1 brings back the old F4 / F2 + 1 character menu (debugging only)
```

How it looks and behaves:
- Each file is a slot of its own. The icon is the base character's (the file's first field, e.g. `Anakin_Padawan`), the name shown is the file name.
- The button is a copy of "Extra" (same icon) labelled "Created Characters". Its count badge is hidden, since the game would show Extra's number.
- Characters are always shown unlocked. Nothing about them is written to your save (only the game's usual autosave).
- Game build `0x641b2456` only: every address and prologue is checked first, and the hooks stay off for any other build.

Back up the save folder before the first run (`.../SAVEDGAMES`); the rows are memory only, but the table they join is the one the game saves.
Design, measurements and the tests are in the workspace's `docs/research/datapad-character-grid.md`.

## Character folders

Restart the game after changing scripts. Hot reload can disable folder browsing and duplicate-safe saves.

With CharacterCustomizer 1.0.1 and LSWSSPad enabled, place character files under
`scripts/CharacterCustomizer/`. For example, `Luke.dat`, `Jedi/Luke.dat` and
`TV/Season 2/Luke.dat` can coexist. Open a folder marked with a trailing slash
using Select and return with Back. Both load menus scan each folder as you enter it.
Keep the game's `CustomizerData.dat` directly under `scripts/`.

In the creator, saves go into the loaded character's folder or the root for a
fresh session. Existing files stay intact. Saving Luke again creates
`Luke (2).dat`, then `Luke (3).dat`. Use a simple name without path separators.
Keep paths within the game's narrow Windows path limit (259 bytes including
the relative prefix and extension). Linked folders and files are skipped.
The Wine harness checks navigation and file isolation. Live gameplay is unverified.

## Manual patcher requirements

- The game on Steam, run with Proton.
- From Nexus Mods, by their authors:
  - **Script Hook** for The Skywalker Saga (LestatRhodes / jedijosh920),
  - [Character Customization](https://nexusmods.com/legostarwarstheskywalkersaga/mods/114) 1.0.1 (jedijosh920),
  - **JetPack Mod** 1.2.1 (jedijosh920).
- `python3` and `binutils` (`as`, `ld`, `objcopy`) to run the patcher.

No DirectX SDK or Visual C++ Redistributable install is needed: Proton and DXVK provide those libraries.

## Manual patcher installation

1. Copy the Script Hook into the game folder and each mod into its `scripts/` folder, as their pages say.
2. Download `script-hook-linux-strikes-back.zip` from the v0.2.0 release and extract it anywhere.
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
| Enter the character creator | B, near the hologram | F |
| Move (hold to repeat) | D-pad up / down | Numpad 8 / 2 |
| Select | A | Numpad 5 |
| Back; leave the creator from its first page | B | Numpad 0 |
| Save in the creator with an automatic name (`PAD xx`) | A | type a name, Enter |

While a mod menu is open the game gets no controller input. A tap on View still opens the game's own screen.
The hints follow what you used last (keyboard and mouse, or controller).

Icon family: asked from Steam, or set in `scripts/LSWSSPad.ini` (`auto`, `xbox`, `ps4`, `ps5`, `switch`).

## Voice, subtitle names and leaving the creator

- **Voice and Helmet Effect** pages on the creator's first page, independent of the class. Saved beside the character as a `.voice` file.
  `LSWSSVoiceSwap.dll` hooks the game's sound playback (build 11152800 only) and swaps the player's own reactions
  (jump, combat, pain and so on) for the chosen voice. Rules are in `scripts/voiceswap.txt`, written by the pad; a log is
  in `scripts/voiceswap.log`. Delete the DLL to turn it off.
- **Subtitle speaker names.** `LSWSSSubLog.dll` replaces the speaker of subtitles with the saved character's name while
  that character is the player (`scripts/subname.txt`, `Speaker=Name|entity`). The table of base characters is in
  `pad/voice_menu.h`; entries not seen in the game are guesses and do nothing when wrong. `scripts/sublog.log` records every
  subtitle, which is how to find the real speaker string.
- **Leaving the creator.** Entering swaps you into `Character Customizer Player` (a white civilian) through the game's
  change-identity call. The pad remembers who you were while idle in the hub and, if you leave without selecting
  anything but Exit, asks for that prefab again (`pad/prefab_paths.h`), or loads the character file again if it came from
  one. See `scripts/ScriptHookPad.log` (`creator closed`, `original character restored`).
- Diagnostics: build the pad with `-DVIEW_PROFILE` to log the timings of rotate and zoom, or `-DNO_VIEW` to turn them off.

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

- With the game paused, the hints can stay on screen and `B` / `F` can still enter the creator.
- Entering and leaving the creator are hidden behind the game's own splash art, read from your `GAME.DAT` (the mod's
  character swap would be visible otherwise).
- The Character Customization mod can crash on a loading screen (a stale player pointer in the Script Hook).
- PlayStation and Switch icons, and Steam's controller detection, have not been tried with those controllers.
- Entering the character creator has crashed the game twice; the cause is not known yet.
- A game update can break any of this. The patcher refuses files that are not the versions above.

## Loose files (DatLoader)

`ADatLoader.dll` replaces game files without touching the DATs. Put the files in `DatLoader/` beside the game EXE, with the
same tree the game uses (`CHARS/...`, `ADDITIONALCONTENT/CP_REBELS/CHARS/...`, `AUDIO/STREAMS/...`). Case does not matter and a
file can be bigger or smaller than the original. It swaps the entries' records in memory and serves the bytes from the file.
A path the game does not have (a mod texture the game never shipped) is served by hooking the engine's path resolver
(`exe+0x33f7ac0`); `AUDIO/STREAMS/...` is mapped to `AUDIO/PC/STREAMS/...`. `DatLoader.log` shows each swap. Details:
`datloader/README.md`. Delete the DLL or the `DatLoader` folder to turn it off. Verified on game build 11152800 only (the path resolver hook refuses other builds).

## Notes

`knowledge/` records what was learned about the game, the hook and the mods (start at
`knowledge/INDEX.md`); `tools/` holds the scripts used to find it.

## Building

```sh
./build.sh            # dist/plugins/  (needs x86_64-w64-mingw32-gcc)
./build.sh release    # all-in-one ZIP, requires the three extracted sibling mods
```

`debuglog/` is a developer plugin (`dist/plugins/LSWSSDebugLog.dll`, not in the release). Copied into
`scripts/`, it writes `ScriptHookDebug.log`: menus, mod states, exceptions and the keys pressed while the
game has focus. Do not share a log without reading it.

`deploy.py` copies a local `drag-and-drop/` folder into the game while it is closed.

## Credits

The Script Hook and both mods are the work of their authors. LEGO and Star Wars are trademarks of their
owners. This is an unofficial fan project, not affiliated with any of them.

## Optional independent editor build

Build the sibling CharacterCustomizer project with its Windows instructions,
then rebuild the pad. With the game closed, use
`python3 unified.py --experimental-customizer` for the development version.
Run the normal installer to switch back. This mode supports file editing and
an experimental base change. It does not apply custom parts or animations
to the live player. The original version remains the default.

## Character creator

Press B near the Tipoca hologram to enter. Release before pressing B again to go back.
The Characters title background follows the displayed folder name. Very long headings
end in an ellipsis without changing the path.

With the Clone Wars DLC installed, the patched 1.0.1 DLL and matching controller
plugin add **Dark Side (Asajj Ventress - Two Red Sabers)** to Character Class.
The existing Darth Maul class remains available. This uses the DLC character as
a class and creates no preset file. Ventress with yellow blades was confirmed in game. Other blade layouts have not all been tested in gameplay.

Run `python3 test_creator.py /path/to/patched/CharacterCustomizer.dll /path/to/ScriptHookLSWSS.otf`
to test the native class builder, folder navigation and input under Wine.
