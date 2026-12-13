# Proton notes

- [tested] Launch options: `WINEDLLOVERRIDES="dinput8=n,b" %command%`. VC++ runtime, D3D and XInput come from
  Proton/DXVK.
- [tested] Menus are lost in exclusive fullscreen or after alt-tab without the render target patch.
- [tested] Controller support without touching the mods: redirect their `GetAsyncKeyState` import, and the
  game's `XInputGetState` import (ordinal 2) to silence the pad while a menu is open.
- [tested] Overlays of our own: swap the hook's Present trampoline pointer and draw after its ImGui pass.
- [tested] Watch keys with low-level hooks: calling `GetAsyncKeyState` yourself consumes presses the mods
  are waiting for.
- [tested] Never copy over a `.dll` while the game runs. Detect the game by the hook in `/proc/*/maps` (a
  `pgrep` on the game name matches the shell that runs it) and replace files by rename (`deploy.py`).
