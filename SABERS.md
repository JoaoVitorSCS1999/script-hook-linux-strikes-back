# Independent saber colors

For the March 2023 Steam build, ScriptHook 0x64dab915 and patched Character Customization 1.0.1, install the integrated LSWSSPad.dll in scripts. Remove the separate F9 test plugin from scripts after backing it up. No generated prefabs or archive changes are needed. Do not install the old loose variants.

In the creator select Character Class, then a saber class. Choose Default to keep its original palette or pick Blue, Green, Purple, Yellow, Red or White. For Ahsoka and Ventress, select the left hand first, then the right. Back from the right returns to the left selection. Back again cancels. Maul keeps a single color for both ends. Classes without sabers keep their original flow. Ventress requires the Clone Wars DLC. The original class labels still describe the stock color.

Save through the creator. Keep Name.saber beside Name.dat when copying a colored character. The optional file stores one English color name for matching blades or a comma-separated pair in left,right order, such as Yellow,Purple or Default,White. Both defaults create only a native save. Existing single-color files still tint both hands. Older saves and unsupported values use the original appearance. Duplicate names receive matching numbered files. Load via the plugin's character browser in the creator or Free Play.

The main-thread callback checks the current player and visits only saber effects. It retries missing blades for up to ten seconds and stops on player change. It does not follow respawns or change party members. Check ScriptHookPad.log for Saber requested and Saber blades verified. The count reflects core readback. Check glow, reflected light and attack trails visually, especially on the crossguard and Darksaber.

## Build and tests from the linux repository

Set GAME to the Steam game folder, MINHOOK_DIR to the MinHook checkout, and WINEPREFIX to a test prefix. Run in Bash.

```bash
set -e
mkdir -p runtime/scripts
hooks=("$MINHOOK_DIR"/src/{buffer,hook,trampoline,hde/hde64}.c)
x86_64-w64-mingw32-gcc -shared -O2 -s -static-libgcc -I"$MINHOOK_DIR/include" -o runtime/scripts/LSWSSPad.dll pad/pad.c pad/glyphs.c "${hooks[@]}" -ldxguid -lgdi32
python3 test_creator.py "$GAME/scripts/CharacterCustomizer.dll" "$GAME/ScriptHookLSWSS.otf"
x86_64-w64-mingw32-gcc -O2 -Wl,--image-base,0x10000000 test_sabers.c pad/glyphs.c -I"$MINHOOK_DIR/include" "${hooks[@]}" -ldxguid -lgdi32 -o runtime/test.exe
(cd runtime && wine test.exe "$GAME/LEGOSTARWARSSKYWALKERSAGA_DX11.exe")
```

The Wine tests isolate native menus and save behavior, and exercise real RGB setters on simulated dual blades. Live verification requires a full restart. Save a new Ventress character with Yellow and Purple, load in Free Play, check both blades, swing, switch players and confirm no color transfer. For rollback exit the game and restore the two backed-up plugin DLLs. Leave saved characters intact.
