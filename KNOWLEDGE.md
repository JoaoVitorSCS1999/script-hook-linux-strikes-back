# Linux/Proton Adaptation - Knowledge Base

## Overview
- **Project**: "Script Hook: Linux Strikes Back"
- **Authors**: jedijosh920 (mods), LestatRhodes (ScriptHook), community patches
- **Purpose**: Make script mods work on Linux (Steam + Proton) + controller support
- **Target Game Build**: 11152800 (Steam)

---

## Installation Methods

### 1. All-in-One (Recommended)
```bash
# Download linux-strikes-back-all-in-one.zip
# Extract beside game executable
# Merge scripts folder
# Keep character saves, CustomizerData.dat, settings when upgrading
```
**Steam Launch Options**:
```
WINEDLLOVERRIDES="dinput8=n,b" %command%
```
**Controls**: F2 or View+D-pad Up → 1/Y (characters) or 2/X (JetPack)

### 2. Unified Local Installation (Experimental)
```bash
cd linux
bash build.sh              # Build plugins (needs MinGW-w64)
# Edit unified.ini for module switches
python3 unified.py         # Apply to game folder
# Pass --sources PATH for custom mod locations
# Use --undo to revert
```

### 3. Drag-and-Drop (Experimental)
```bash
bash build.sh drop         # Build drop installer
# Extract linux-strikes-back-drop.zip beside game exe
# No Python/terminal needed by players
```

### 4. Manual Patcher
```bash
python3 patch.py "/path/to/game"
python3 patch.py "/path/to/game" --undo  # Revert
```

---

## Build System (`build.sh`)

### Prerequisites
- **MinGW-w64**: `x86_64-w64-mingw32-gcc`
- **MinHook**: Source at `../minhook` (or set `MINHOOK_DIR`)
- **Python 3**: + `binutils` (as, ld, objcopy)

### Targets
| Target | Output | Description |
|--------|--------|-------------|
| (default) | `dist/plugins/` | Controller plugin (LSWSSPad.dll) |
| `release` | `linux-strikes-back-all-in-one.zip` | All-in-one package |
| `drop` | `linux-strikes-back-drop.zip` | Drag-and-drop installer |

### Build Process
1. Compile `pad/` → `LSWSSPad.dll` (links MinHook statically)
2. Compile `debuglog/` → `LSWSSDebugLog.dll` (optional)
3. Package with patched mod DLLs + ScriptHook + font + INI files

---

## Patching System

### `patch_hook.py` - ScriptHookLSWSS Proton Fixes
**3 Binary Patches**:
1. **Hidden Window**: Replace `GetForegroundWindow` with `CreateWindowExA("STATIC")` for swap chain
2. **Render Target Rebuild**: Recreate RTV every frame in Present hook (fixes resize/alt-tab)
3. **Disable Fade Draw**: NOP full-screen fade call (prevents black screen artifacts)

### `patch_jetpack.py` - JetPack Offset Updates
**4 Patches** for build 11152800:
- Fuel Depletion: 0x450 → 0x460
- Burst Count: 0x468 → 0x478
- Horizontal Speed: 0x454 → 0x464
- Height: 0x3F4 → **Removed** (no matching field)

### `patch_customizer.py` - CharacterCustomizer 10-Row Menus
**26 Patches** + alpha fix:
- Class table: reserve 28 rows (was 20)
- Menu row limits: 3 → 10 (26 locations)
- Panel height, scrolling, wrap logic
- "PRESS [F]" alpha: 255 → 0 (redrawn every few ms)

### `patch.py` - Main Entry Point
```bash
python3 patch.py <game_folder> [--undo]
```
- Validates DLL hashes before patching
- Backs up originals to `.lsw-unified/`
- Applies all three patchers
- Copies controller plugin, font, INI files

---

## Controller Plugin (`pad/`)

### `LSWSSPad.dll` Features
- **XInput Support**: Reads gamepad state via XInput
- **Button Hints**: Reads button icon atlases from `GAME.DAT` at runtime
- **Icon Families**: Xbox, PS4, PS5, Switch Pro, PC (keyboard/mouse)
- **Configuration**: `scripts/LSWSSPad.ini`
- **Loading Notice**: "Loading..." while icons load

### Icon Atlas Details (from `linux/knowledge/archives.md`)
| Platform | Path in GAME.DAT | Format | Grid |
|----------|------------------|--------|------|
| Xbox | `ui/textures/prompts/xone/xbox_dx11` | BC3 2048x2048 | 8x8 |
| PS4 | `ui/textures/prompts/ps4/ps4_dx11` | BC3 2048x2048 | 8x8 |
| PS5 | `ui/textures/prompts/ps5/ps5_dx11` | BC3 2048x2048 | 8x8 |
| Switch | `ui/textures/prompts/switchPro/switchPro_dx11` | BC3 2048x2048 | 8x8 |
| PC | `ui/textures/prompts/pc/pc_dx11` | BC3 2048x2048 | 8x8 |

**Atlas Layout** (all controller atlases):
- (1,0) = Left, (2,0) = Bottom, (3,0) = Right, (4,0) = Top
- (1,6) = D-pad Up/Down

### `LSWSSPad.ini`
```ini
[ICONS]
FAMILY=auto    # auto, xbox, ps4, ps5, switch
```

---

## Unified Installer (`unified.py`)

### Module Switches (`unified.ini`)
```ini
[MODULES]
SCRIPT_HOOK=1
CHARACTER_CUSTOMIZER=1
JETPACK=1
CONTROLLER_PLUGIN=1
```

### Features
- Combines all mods into single deployment
- Preserves character saves, `CustomizerData.dat`, settings
- Creates `.lsw-unified/` backup for rollback
- `--experimental-customizer` flag for CharacterCustomizer plugin
- `--undo` for clean removal

---

## Deployment (`deploy.py`)

```bash
python3 deploy.py [game_folder]
```
- Copies `drag-and-drop/` folder to game directory
- Game must be closed
- Used for testing drag-and-drop builds

---

## Knowledge Directory (`knowledge/`)

| File | Content |
|------|---------|
| `INDEX.md` | Index of all knowledge files |
| `archives.md` | .DAT format, compression, textures, button icons |
| `game-build.md` | Build info, engine libs, reflection records, jetpack fields, pause |
| `script-hook.md` | ScriptHook internals, globals, draw functions, patches |
| `mods.md` | JetPack & CharacterCustomizer internals, patches |
| `proton.md` | Proton differences, input, overlay, safe deployment |
| `ghidra-and-tools.md` | Ghidra setup, method, scripts in `tools/` |
| `open-questions.md` | Unsolved: creator crash, pause detection, etc. |
| `pause-candidates.txt` | Addresses for pause detection research |

---

## Tools Directory (`tools/`)

| Script | Purpose |
|--------|---------|
| `ttdat.py` | .DAT archive reader (header, table, nodes, records) |
| `inflate.py` | DFLT/OODL decompression |
| `oodl.c` | Oodle Kraken unpacker (uses game's oo2core_8_win64.dll) |
| `reflection_search.py` | Search game reflection records |
| `record_pause.py` | Record pause menu addresses |
| `minidump.py` | Minidump analysis |
| `saber_colors.py` | Saber color extraction |
| `totex.py` | Texture extraction helper |

---

## Reverse Engineering Methodology

### Ghidra Setup (`ghidra-and-tools.md`)
- **Version**: Ghidra 12.2 (Java 25)
- **Project**: LSWSS_NTT_Engine
- **Analysis**: Auto-analyze main exe + DLLs
- **Scripts**: `ExtractStrings.java`, `ExportFunctions.java`
- **Key Finds**: Reflection records, vtables, struct layouts

### Archive Analysis (`archives.md`)
- **Format**: CC40TAD (.DAT)
- **Header**: 2 u32 (table offset, size) - bit 31 of offset = special encoding
- **Table**: Big-endian, names NUL-terminated at 0x20
- **Nodes**: 12 bytes each (u16, u16 prev, u32 name, u16 parent, u16 file index)
- **Records**: 16 bytes (type, offset, packed size, size)
- **Compression**: DFLT (modified deflate) or OODL (Oodle Kraken)

### Texture Extraction
- `.texture` files: short header + raw block data (no DDS header)
- Button icon atlases: BC3 2048x2048, 12 mips, 8x8 grid

---

## Known Problems (from `open-questions.md`)

1. **Creator Crash**: Entering character creator crashes game (cause unknown)
2. **Pause Detection**: No reliable way to detect game pause state
3. **Hints Persist**: Button hints stay on screen when paused
4. **PS/Switch Icons**: Untested with actual controllers
5. **Game Updates**: Any update breaks patches (patcher validates versions)
6. **Loading Screen Crashes**: CharacterCustomizer + stale player pointer

---

## Controls Reference

| Action | Controller (Xbox) | Keyboard |
|--------|-------------------|----------|
| Character Loader | View + Y | F4 |
| JetPack Menu | View + X | F3 |
| Enter Creator | B (near hologram) | F |
| Move (hold repeat) | D-pad Up/Down | Numpad 8/2 |
| Select | A | Numpad 5 |
| Back / Exit Creator | B | Numpad 0 |
| Save in Creator | A (auto-name) | Type name + Enter |

**Menu Open**: F2 or View + D-pad Up (unified build)

---

## File Reference

| File | Purpose |
|------|---------|
| `build.sh` | Cross-compilation build script |
| `deploy.py` | Drag-and-drop deployment |
| `unified.py` | All-in-one installer |
| `patch_hook.py` | ScriptHook Proton patches |
| `patch_jetpack.py` | JetPack offset patches |
| `patch_customizer.py` | CharacterCustomizer menu patches |
| `patch.py` | Main patcher entry |
| `package_drop.py` | Drop installer packager |
| `package_unified.py` | Unified packager |
| `unified.ini` | Module switches |
| `pad/` | Controller plugin source |
| `debuglog/` | Debug logging plugin |
| `knowledge/` | RE documentation |
| `tools/` | Analysis scripts |

---

*Generated from source analysis and documentation - 2026-12-14*
## Pad input, rotate and zoom (v0.7.0)

- [read] Pad devices fill one record each frame in vtable slot 0 of XInputDevicePC (0x144325e68), PS4PadInputDevicePC (0x144325ea8) and SwitchProControllerInputDevicePC (0x144326e10): +0x10..0x2f sticks and triggers, +0x30 buttons. LSWSSPad patches those three slots (checked against the known function first) and zeroes the record while a menu is open.
- [read] Transform: +0x70 Euler degrees, +0x90 quaternion, +0xa0 position. The hook's SetRotation (slot at hook+0x5cff8, game RVA 0x2de90d0) takes (transform, float[4] degrees), writes +0x70, rebuilds the quaternion and marks the transform dirty. GetRotation is RVA 0x2ddc7a0.
- [tested] The camera entity ("player 1 camera") sits about 1 unit from the player in the creator. Writing its position with SetPosition (game RVA 0x2de92b0) zooms and the game does not overwrite it. Apply it on the world tick, on the game thread, with QueryPerformanceCounter timing; GetTickCount64 is too coarse under Wine.
- [read] ScriptHook BlockKeyboardInput(bool) sets hook+0x5cea7; its window procedure then hands every message to its own handler and does not forward it to the game.
- [tested] Calling game functions from the plugin thread while the creator opens crashed the game once. Wait for the player pointer to stay unchanged for 0.8 s first.

## Creator menu stutter (v0.7.0 follow-up, 2026-12-17)
- [tested] ScriptHook `GetPlayerCamera` takes about 300-470 ms per call (measured with `-DVIEW_PROFILE`, summary every 2 s in ScriptHookPad.log). The rotate/zoom update called it on every run, so the creator menu stuttered. `view_update` now caches the camera transform per player and per menu opening, and asks again only when the player changes or the pointer is unreadable. After the fix: max 78-156 us per update, `GetPlayerCamera` once (300 ms) per opening.
- [tested] `GetPlayerEntity`, game `SetPosition` (about 10 us) and `SetRotation` (about 70 us) are cheap.
- Build flags: `-DVIEW_PROFILE` logs the timings above; `-DNO_VIEW` turns rotate and zoom off.
