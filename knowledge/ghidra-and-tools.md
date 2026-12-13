# Ghidra and tools

## Method

- Ghidra 12.x headless, one project for the four plugin DLLs (`dinput8`, Script Hook, both mods), about
  20 MB. Import: `analyzeHeadless <dir> LEGO -import <folder with the dlls>`; files land in a sub-folder, so
  later runs use `-process <name>` on `LEGO/<sub-folder>` with `-noanalysis -readOnly`.
- Project paths with a folder starting with `.` are refused: reach them through a symlink.
- The 100 MB game executable was not imported: the reflection reader on the running game and `objdump
  --start-address` on single functions were enough.
- Find code from strings (references), exports, and the names mods pass to `GetProcAddress`.
- In the mods, decompile the callers of the `GetAsyncKeyState` import to find menus and state.

## `tools/`

| Script | Use |
|---|---|
| `ttdat.py`, `inflate.py` | read `.DAT` archives: names, records, `DFLT` chunks |
| `oodl.c` | unpack `OODL` files with the game's `oo2core` (run under Wine/Proton) |
| `totex.py` | BC3 atlas to image (Pillow) |
| `reflection_search.py <regex>` | classes, fields and methods from the running game |
| `minidump.py <file.DMP>` | exception, registers, stack modules from the game's crash dump |

Crash dumps are in the game's prefix, under `AppData/Roaming/Warner Bros. Interactive Entertainment/.../CRASHDATA/`.
The plugin `debuglog/` logs menus, states, exceptions and keys.
