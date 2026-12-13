# Archives and textures

Readers: `tools/ttdat.py`, `tools/inflate.py`; `tools/oodl.c` unpacks Oodle files with the game's DLL.

## `.DAT` (CC40TAD)

- [read] Header: two little-endian u32: table offset (if bit 31 is set: `((v ^ 0xffffffff) << 8) + 0x100`)
  and table size.
- [read] Table (big-endian) from 0x0C: version -13, u32, file count, node count, name blob size; names start
  at 0x20 (NUL-terminated, 2-byte aligned).
- [read] Nodes, 12 bytes each after the names: u16, u16 previous sibling, u32 name offset, u16 parent,
  u16 file index. A leaf is a node no other node names as parent.
- [read] After the nodes: u32 0, version, count, then 16-byte records: type, offset, packed size, size.
- [read] Data is split in chunks `"DFLT"` or `"OODL"` + u32 packed + u32 unpacked (little-endian), 0x8000
  bytes unpacked each; packed == unpacked means stored.
- [read] `DFLT` is raw deflate with the block types renumbered: 0 = dynamic, 1 = fixed, 2 = stored.
- [read] `OODL` is Oodle Kraken: `OodleLZ_Decompress` from the game's `oo2core_8_win64.dll`.

## Textures

- [read] A `.texture` file is a short header (holds the resource path) followed by raw block data; the pixel
  data is the tail of the file. No DDS header.

| Art (all in `GAME.DAT`) | Format | Record offset / packed / size |
|---|---|---|
| `ui/textures/prompts/xone/xbox_dx11` | BC3 2048x2048, 12 mips | 158166289 / 484741 / 5592806 |
| `.../ps4/ps4_dx11` | same | 158651030 / 542611 / 5592802 |
| `.../ps5/ps5_dx11` | same | 159590684 / 497130 / 5592802 |
| `.../switchPro/switchPro_dx11` (capital P) | same | 159193641 / 397043 / 5592826 |
| `.../pc/pc_dx11` (keyboard and mouse) | same | 227514723 / 156924 / 5592798 |
| `ui/scenes/saving loading/textures/splashscreen_dx11` | BC1 1920x1080 | 155785296 / 796876 / 1037192 |

- [tested] Atlases are an 8x8 grid of 256-pixel cells. In all four controller atlases the same cell holds the
  same physical button: (1,0) left, (2,0) bottom, (3,0) right, (4,0) top, (1,6) d-pad up/down.
- [tested] Keyboard atlas: blank key (5,3); Enter at x 1152..1408, y 256..512; Backspace at x 0..384,
  y 0..256. Each atlas has a `.tsh` file next to it with the sprite names.
- [read] Other artwork seen: `dlc_packart` (BC3 2048x1024), `hdrcalibrationscreen` (RGBA 1920x1080),
  `loading_bg`, `h1ntpose` (the H1-NT droid), `gamelogos/<language>`.
