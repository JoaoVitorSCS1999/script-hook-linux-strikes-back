# Script Hook (`ScriptHookLSWSS.dll`, PE stamp 0x64DAB915, image base 0x180000000)

- [read] `dinput8.dll` is a proxy that loads it; it loads every plugin in `scripts/`.
- [read] It finds the game's API by scanning for the registration pattern (`FUN_180039a40`, scanner
  `FUN_1800384f0`); no fixed game address was seen.
- [read] It detours `PlayerObserverWorldSystemFunc` (detour at 0x18003EAF0) to capture the player
  (`[[this+0xD0]]`).
- [read] Mods resolve its exports by name at run time.

## Globals (offsets from the module base)

| Offset | Meaning |
|---|---|
| 0x5CF40 | player entity |
| 0x5D0B0 / 0x5D088 | Present trampoline / Present detour |
| 0x5D068 | trampoline of the player observer detour |
| 0x5D098, 0x5D0B8 | D3D11 context, device |
| 0x5D090 | overlay render target view |
| 0x5D120..0x5D128 | rectangles drawn (stride 0x128; id at +0x24) |
| 0x5D180..0x5D188 | texts drawn (stride 0x150; std::string at +0, x +0x20, y +0x24, scale +0x28) |
| 0x5D150..0x5D158 | ImGui menus (stride 0x40) |
| 0x5C04C | fade state (-1 none, 0 out, 1 black, 2 in) |
| 0x5D050 | fade level 0..255 |

## Draw exports

- [tested] `AddDrawRect(float x, y, w, h, int r, g, b, a, bool)`; positions are fractions of the screen.
- [tested] `AddDrawText(std::string*, float x, y, scale, int font, int align, int r, g, b, a, bool)`; align 2 =
  centred. The callee destroys the string: keep it 15 characters or less when calling from another compiler.
- [tested] `RemoveDrawRect(id)`, `RemoveDrawText(id)`. Rectangles are drawn before texts.
- [read] `GetTransform(entity)` returns `*(entity+0x88)`; `GetPosition` reads transform +0xA0.

## Our patches (`patch_hook.py`)

1. [tested] 0x180042EE4: the dummy swap chain used `GetForegroundWindow()` and failed under Proton (no
   overlay at all). It now creates a hidden window.
2. [tested] 0x180042A01..0x180042A1F: the render target was made once and went stale after resize or
   alt-tab; now rebuilt every frame (`rsi` = swap chain there).
3. [tested] 0x1800428F1: the full-screen fade rectangle is not drawn (it also did not cover the window).

New code goes in the zero padding at the end of `.text`.
