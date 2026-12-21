## New in v0.10.2 (includes v0.10.0 and v0.10.1)

- **"Created Characters" in the game's own Datapad.** The character page has a new button below Extra and above ALL CHARACTERS. Every `.dat` under `scripts/CharacterCustomizer/` (subfolders too) is a slot of its own, shown with its base character's icon and the file name. Pick one and it loads like a game character. Characters are always shown unlocked and nothing about them is written to your save. Drop a file in the folder and it appears, no list to edit. On by default (`[DATAPAD] Enabled=1` in `scripts/LSWSSPad.ini`).
- **The old character menu (F4, F2 then 1 / Y, View+Y) is hidden.** Set `[DEBUG] CharacterMenu=1` in `scripts/LSWSSPad.ini` to bring it back. JetPack (F3, F2 then 2 / X) and the creator are unchanged.
- **Opening the Characters page no longer stalls.** The game's entity registry (about 100,000 entries) used to be read in one frame (4.4 s on the first RB press, then 8 s per retry). It is now read a few milliseconds per frame from game start.
- **Loading a created character is about twice as fast:** 6.1-6.7 s before, 3.1-3.6 s now (2 s of that is the on-screen message, which no longer blocks the next click). The fixed 3 s wait after the character swap ends as soon as the new model exists.
- **Same-base characters load without the extra wait.** Two variants of the same character (for example two Obi-Wan Kenobi) used to wait 600 ms for a model swap that never happens. It now ends in about 30 ms.
- **Files added or removed while the game runs update the lists**, also with the Datapad open.

Settings in `scripts/LSWSSPad.ini`, `[DATAPAD]`: `FastLoad=1` (default) uses the new waits, `0` restores the customizer's original fixed waits. `Timing=1` logs the time of each phase to `ScriptHookPad.log` (off by default).

Checked in the game (build 11152800, Proton): created characters with different bases (Galen Marek, Jacen Solo, Anakin Order 66, Cade Skywalker, Iden Versio, Clone Trooper) and Obi-Wan Kenobi variants with the same base, then Count Dooku: face, hair, hat and colors correct. Adding and removing a .dat while the game runs updates the lists. Not checked: other game builds (the Datapad hooks refuse them, `0x641b2456`).

Upgrading from v0.9.0: replace `LSWSSPad.dll` (the ZIP does it), keep your characters and settings. Back up your save folder before the first run.

## New in v0.9.0

Includes everything that was prepared for the unreleased "v0.7.0" notes below (rotate and zoom, keyboard menu, input blocking).

- **Voice, independent of the class.** The creator has a **Voice** page (28 voices) and a **Helmet Effect** page (Default, None, Stormtrooper, FOTrooper, CloneTrooper, ScoutTrooper). The choice is saved beside the character (`.voice`) and applied when you load it. `LSWSSVoiceSwap.dll` plays the chosen voice instead of the character's own for the player only; NPCs and allies keep their voices. It loads the voice's character model by itself. Helmet Effect `None` removes a trooper filter.
- **Your character's name in subtitles.** `LSWSSSubLog.dll` shows the name of the saved character as the speaker, only while that character is the player. 111 base characters are mapped. Only four names were checked in the game (Obi-Wan Kenobi, Rey, H1-NT, Anakin Skywalker): the rest are guessed from the prefab names and simply do nothing when wrong.
- **Leaving the creator without selecting anything gives your character back.** Entering swaps you into the plain white character and the exit used to leave you as it. Now, if you only enter and press Exit, the character you had returns (a character loaded from a file is loaded again). Any selection other than Exit keeps your choice.
- **Fixed: stutter in the creator menu.** Rotate and zoom asked the Script Hook for the camera on every update, about half a second each time. It is cached now. Alt-tab no longer brings the stutter back.

- **Loose-file mods (new).** `ADatLoader.dll` loads texture, model, animation and music replacements from a `DatLoader` folder beside the EXE, with no QuickBMS and no changes to the DATs. DLC files (`ADDITIONALCONTENT/...`) and paths the game never had are supported. Delete the folder to undo it.

Limits: the subtitle name ends when the level changes (load the character again). Voice and subtitle plugins only run on game build 11152800 and refuse any other. The voice of a character that is not in the level is loaded through its model, which takes a moment the first time.

## Notes prepared for the earlier "v0.7.0" (rotate and zoom, keyboard)


- **Rotate and zoom in the customizer.** Right stick, or Q/E, or hold a mouse button and drag, turns the character. Right stick up/down, the mouse wheel or +/- zoom the camera.
- **Keyboard menu.** W/S move, D/Enter/Space select, A/Backspace go back. The numpad still works.
- **No leaking input.** The game no longer reacts to the controller while a mod menu is open or while the customizer loads. This covers Xbox, PlayStation and Switch Pro pads. WASD, Space and Q/E are blocked in the game while the customizer is open.

## New in v0.5.0

- Browse nested character packs in **scripts/CharacterCustomizer/**. Folder titles resize to fit, and saving a duplicate name creates a numbered copy.
- Press **B** near the hologram to enter the creator. Keyboard users can still press **F**.
- **Dark Side (Asajj Ventress - Two Red Sabers)** adds a 21st class with the Clone Wars DLC. Darth Maul remains available. This is a class, not a preset. Live selection and combat are unverified.

**Restart the game after changing scripts.** Hot reload can disable folder browsing and duplicate-safe saves.

When upgrading, replace **both** CharacterCustomizer.dll and LSWSSPad.dll. Keep your existing .dat and .ini files. Undo the v0.3.0 patch-only installation first if applicable. The ZIP does not delete any of your old folders or presets.

## All-in-one installation

Download **linux-strikes-back-all-in-one.zip**. It includes Script Hook, Character Customization 1.0.1, JetPack 1.2.1 and controller support. Character presets are excluded. Create `scripts/CharacterCustomizer/` for your own packs. No other mod downloads or terminal commands are needed.

1. Close the game. In Steam select **Manage → Browse local files**. Back up existing mod files and the scripts folder outside the game directory.
2. Extract the ZIP beside the game executable. Merge the scripts folder. Replace old mod DLLs, but keep your character saves, CustomizerData.dat and settings when upgrading.
3. **Linux (Proton) only:** in Steam, open **Properties → General → Launch Options** and enter

   `WINEDLLOVERRIDES="dinput8=n,b" %command%`

   **Windows:** skip this step. Windows loads `dinput8.dll` from the game folder by itself.

4. Launch in borderless or windowed mode. After loading, press **F2** or **View + D-pad Up**. Choose **1 / Y** for characters or **2 / X** for JetPack. **F4** and **F3** still open the individual menus.

For the Steam version on Windows and on Linux with Proton, game build 11152800 (the same files on both). Gameplay was tested under Proton; Windows is supported by the same Win32 binaries but has not been live-tested yet. Live gameplay testing of this combined build is pending. Avoid opening menus during loading. Entering the character creator may crash the game.

Original Script Hook by LestatRhodes. Character Customization and JetPack by jedijosh920. This is an unofficial Linux adaptation.
