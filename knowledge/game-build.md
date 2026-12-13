# Game build

- [read] `LEGOSTARWARSSKYWALKERSAGA_DX11.exe`, Steam app 920210, build id 11152800, PE date 2023-03-22,
  about 100 MB, image base 0x140000000 (globals kept the same address across runs).
- [read] Imports `XINPUT1_3.dll` by ordinal (2 = `XInputGetState`), `DINPUT8.dll`, `dxgi.dll`,
  `D3DCOMPILER_47.dll`, `steam_api64.dll`, `oo2core_8_win64.dll` (Oodle).
- [read] `steam_api64.dll` exports `SteamAPI_SteamInput_v001` and the flat `ISteamInput` functions. Without
  `ISteamInput::Init` the controller type came back 0 (unknown).

## Reflection records

The engine registers its classes with names, methods and fields.

- [read] Registration sites match `E8 ?? ?? ?? ?? 48 89 05 ?? ?? ?? ?? C7 40 6C` (8168 matches). The pointer
  stored by the `mov` (match + 12 + disp32 at match + 8) is the class record; about 7690 distinct records.
- [read] Record: `+0x48` name, `+0x50` parent, `+0xB0` first field, `+0x110` null-ended method array.
- [read] Field: `+0x40` next, `+0x50` name, `+0x70` offset (-1 = none), `+0x78` type name.
- [read] Method: `+0x40` name, `+0x70` function.
- Reader: `tools/reflection_search.py <regex>` (game running; read-only).

## Jetpack classes

- [read] `JetpackContext`: `Max Jetpack Speed` +0x1F8, `Max Jetpack Time` +0x1FC.
- [tested] `EP9JetpackContext`: `Max fuel capacity` +0x44C, `ADS Fuel Depletion Multiplier` +0x450,
  `ADS Fall Speed Multiplier` +0x454, `Max Fall Speed` +0x458, `Fall Speed acceleration per second` +0x45C,
  `Fuel Depletion Multiplier` +0x460, `Horizontal Burst Speed` +0x464, `Vertical Burst Speed` +0x468,
  `Vertical Hover Speed` +0x46C, `Max Fall Time` +0x470, `Amount of Bursts` +0x478.
  Infinite flight works by writing 0 to +0x460 and a large count to +0x478 (tried with Boba and Jango Fett).

## Pause

- [read] Names present: `AnimationComponent.GetIsPaused`, `EntitySelectorComponent.IsPaused`,
  `SpawnerComponent.IsPaused`, `TtGui.PauseMenuResume` (0x1412F4FF0), `TtGui.PauseMenuGoToLevel`
  (0x1412F4E60), class `TtGuiSystemPauseGame`, `FrameworkEnvironment::m_PausedStateChangedEvent`. None of the
  functions read gave a global "is paused" flag.
- [tested] `PlayerObserverWorldSystemFunc` keeps running in the pause menu, so it cannot signal a pause.
- [read] Comparing writable memory paused / playing / paused left 441 byte candidates (isolated ones include
  0x14522BD59 and 0x1488CC0E8, both 1 paused and 0 playing). Not yet narrowed down.

## Other names

- [read] Base body of the creator's "Civilian (Unarmed)" class: `Civ_Coruscant_Duros_A.prefab_baked`.
- [tested] `Chars/Minifig/Hologram/Hologram.prefab_baked` is a marker figure, not tried successfully as a
  playable body (one crash, cause not proven, see open-questions).
