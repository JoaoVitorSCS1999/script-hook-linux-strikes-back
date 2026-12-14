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

### Character Customization 1.0.1 local creator build

Checked with objdump -d -Mintel on the 1.0.1 DLL identified by patch_customizer.py
and test_creator.py under Wine. Addresses below are RVAs.

- [read] 0x2497 and 0x24b2 allocate and bound the 0x500 byte class table at
  0x36520. 0x24ff/0x250d use the owning copy constructor 0x2eb0 twice per
  64-byte row. The last original class uses the Darth Maul prefab.
- [tested] Worker 0x19690 builds the class menu at 0x366e0 before input. Its loop
  at 0x19f15 through 0x1a19f uses a separate vector with 20 rows, capacity 28.
  Each callback 0x1c990 indexes the class table by the active selection at 0x1c9ca.
  Reserve a slot offline and add both entries on the input thread with menus closed.
- [read] CP_CLONEWARS.DAT contains the Asajj Ventress prefab with separate
  left and right saber bindings. File presence alone cannot establish entitlement.
  Live class application and reloading have not been tested.
- [read] 0x1af4/0x1b01 resolve AddDrawRect into 0x363a8. The 0x5c3c..0x5c84
  call draws the free-play heading at x .725, y .04 with width .11, RGB 233/255/255.
  At 0x179f7..0x17a1a the F handler reads the edge and the held bit separately.

- [read] Character Customization 1.0.1 x64, checked with objdump -d -Mintel.
  The save call at 0x1d06b targets 0x165f0. Its epilogue at 0x173d6 calls the
  0x2dd0 string destructor on the by-value argument. MinHook intercepts that
  function and the two browser callbacks at 0x1d0d0 and 0x1e190.
