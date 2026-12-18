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

## Patches 4-8 (2026-12-18, new section `.shpatch` at RVA 0x6c000; tested offline in wine, not yet in game)

4. [tested offline] `GameMainThreadCallFunc` / per-frame detour (0x3a760, 0x3eb10): the original was a LIFO
   `std::vector` without a lock, one call per frame. Now a 256-entry FIFO ring with a spin lock; every call queued
   at the start of the frame runs in that frame (a call that queues itself runs once per frame). Full ring = dropped.
5. [tested offline] Unload (INSERT, site 0x18004317e): drops the queue and empties the menu (0x5d150), rect (0x5d120)
   and text (0x5d180) vectors BEFORE `FreeLibrary` of the scripts (they pointed into the freed code). The strings of
   the dropped texts leak (small).
6. [tested offline] After the API resolver (site 0x18004314e) every call slot (41 listed in `CALLED`) outside the game
   image (empty, or `base - 0x140000000 + 0` from a miss) points to `xor eax,eax; ret` and is logged as
   `unres slot xxx` (xxx = RVA & 0xfff in the hook) in ScriptHookLSWSS.log. Read that log when a feature is dead.
7. [offline: only "no press -> 0"] INSERT counts only when the foreground window belongs to the game process.
   If `GetForegroundWindow` returns NULL (it did under Proton, see patch 1) the key is accepted.
8. Optional, off by default: `SHL_ADDTOPARTY_P6=1 python3 patch_hook.py ...` makes `AddToParty` pass p6=1 like the game
   (`FUN_141671a60`). Not tested in game; use it if a spawned entity does not join the party.

Measurement for the `Sleep(5000)` question: after the resolver the log gets `api classes NNN` (classes the parser found) and
`unres total NN` (slots left unresolved). `unres total 000` at 5 s means the wait is enough; more means it is too short.

Not patched (decision): fixed `Sleep(5000)` before the resolver (needs a measured readiness signal: log when the
table is complete); `TerminateThread` of the hook thread (only on the DBG_DONT_USE_SCRIPT_HOOK path / process end);
`Log` opening a stream per call (cost is small at plugin rates). Offline test: `tests/hook_patch/run.sh` in the workspace.
`hook_api.h` has the plugin-side helpers (short MSVC strings, wait for APIParserDone).

## INSERT (reload scripts) is unsafe with our plugins (2026-12-18, seen in game)
INSERT passed the focus check under Proton and unloaded 6 plugins, then the game crashed: the game thread called into the freed
`LSWSSGuard.dll` (its game hook stays installed after `FreeLibrary`) and the `LSWSSPad.dll` thread read the freed
`CharacterCustomizer.dll` (cached pointer to `CCMenuVisible`). Neither address is in `.shpatch`; the original hook also
calls `FreeLibrary` on every script (not re-tested with the original). Decision: `RELOAD_SCRIPTS_KEY=0` in
`ScriptHookLSWSS.ini` (45 = INSERT to re-enable). Patches 5 and 7 only matter if plugins learn to unhook on unload.

## Log of the patches: `ScriptHookPatch.log` (game folder)
One line per event, `HH:MM:SS.mmm [shpatch] ...`, written by our own code (the hook's `Log` export cannot take long strings):
- `patch: ... active (call queue: FIFO, 256 slots; reload key code N, 0 = disabled)` once per boot, right before the API resolver runs.
- `script: loaded <path>` / `script: FAILED to load <path> (Windows error N; ...)` for every plugin the hook loads.
- `api: UNRESOLVED '<API name>' (hook slot rva xxxxx)` for each call slot the hook could not resolve (calls return 0), then
  `api: N classes parsed; M of 41 API call slots unresolved` (M = 0 is the healthy case; N is the real count, not capped).
- `queue: N GameMainThreadCallFunc calls dropped so far ...` (at most once per second) if 256 calls were waiting at once.
- `reload key: dropped N queued calls, ...` and `reload key ignored: the game window does not have the focus`.
This replaces the earlier `api classes 999` / `unres slot xxx` lines in `ScriptHookLSWSS.log`.
