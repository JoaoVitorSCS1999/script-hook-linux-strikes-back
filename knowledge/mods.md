# The mods

## JetPack 1.2.1 (stamp 0x62996574)

- [read] Detour on `EP9JetpackContext::OnEnter` (0x14086CCD0) writes the context fields; callback at
  0x1800071A0. Globals: 0xF98C infinite flag, 0xF988 hook installs, 0xF9E0 open menu, 0xF9F0 hidden menu.
- [tested] `patch_jetpack.py` moves 0x450 -> 0x460, 0x454 -> 0x464, 0x468 -> 0x478 and removes the height
  write (+0x3F4, no matching field).
- [read] It draws its menu with the hook's rectangles and texts, not the ImGui menus.

## Character Customization 1.0.1 (stamp 0x629A93A9)

- [read] State machine `FUN_180017410`; state at 0x35F60: 0 idle, 1 near, 2 inside, 3 leaving.
- [read] Open menu: creator 0x36340, loader 0x364C0. Typing a name: 0x35160.
- [read] Menu object: +0x08 title, +0x28 selection, +0x30/+0x38 item vector (stride 0x28, callback +0x20),
  +0x48 first row, +0x4C end row, +0x50 parent.
- [tested] Keys come from the `.ini` through `GetAsyncKeyState`; `F` enters the creator; the root page has no
  "back": the exit is its last item, "Exit Customizer".
- [read] It calls game functions from its own thread.
- [tested] `patch_customizer.py`: 10 rows instead of 3 (26 copies of the limit), and alpha 0 for the "PRESS
  [F]" text (it is re-added every few milliseconds, so moving it away was not enough).
- [tested] It can crash on a loading screen with a stale player pointer (`GetTransform` -> `GetPosition`).
