## New in v0.7.0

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
3. In Steam, open **Properties → General → Launch Options** and enter

   `WINEDLLOVERRIDES="dinput8=n,b" %command%`

4. Launch in borderless or windowed mode. After loading, press **F2** or **View + D-pad Up**. Choose **1 / Y** for characters or **2 / X** for JetPack. **F4** and **F3** still open the individual menus.

For Steam on Linux with Proton, game build 11152800. Live gameplay testing of this combined build is pending. Avoid opening menus during loading. Entering the character creator may crash the game.

Original Script Hook by LestatRhodes. Character Customization and JetPack by jedijosh920. This is an unofficial Linux adaptation.
