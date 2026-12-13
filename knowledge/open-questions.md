# Open questions

1. **Crash on entering the creator.** Twice: null link in a list removal at exe+0x2C6DE23 (function at
   0x142C6DDE0, list in `rcx`, node in `rdx`, `node+0x10` = 0), on a game thread, right after state 2. Once
   with the hologram body and once with the default Duros, so the hologram is not proven to be the cause; the
   first also predates the curtain. [guess] the mod calling game functions off the main thread.
   Next: try with `LSWSSPad.dll` removed, then with the original customizer.
2. **Pause detection.** 441 candidates from three snapshots (`pause-candidates.txt`). Run
   `python3 tools/record_pause.py` (writes `rec2.bin`), pause and unpause several times, and keep
   the ones that switch every time.
3. Steam's controller type without `ISteamInput::Init`; PlayStation and Switch icons with real pads.
4. The jetpack's height setting has no known field.
5. The menu crash on loading screens (stale player pointer).
