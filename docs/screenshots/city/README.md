# Night Shift · host-driven prototype

For the standalone Partner G version, [run CITY.COM or watch the Z80 recording](partner/README.md). The files below document the earlier host-driven animation.

[![Moonlit green skyline with drifting clouds, staggered pillars and sand](preview.gif)](night-shift.mp4)

[Watch the 1080 × 624 movie at 50 fps](night-shift.mp4) · [Scene generator](city.hpp)

The moon and stars stay fixed while five layers scroll to the left. The 768-frame loop lasts 15.36 seconds. The GIF shows the same loop at half size and 25 fps.

Layer | Average display dots per second
--- | ---:
Clouds | 50
Distant buildings | 75
Near buildings | 100
Pillars | 200
Sand | 300

## How the emulator draws it

The Partner G runs in 132 × 24 text mode with 8 × 12 cells, a 24 MHz dot clock and flat green output. Each field uses up to 128 UDGs and 3,168 bytes in each of the separate 4 KiB character and attribute planes. The EF9367 graphics output stays blank.

The host generates new text, attributes and glyphs during vertical blanking. The emulator then scans those bytes through its AVDC and monitor. This is an offline animation. It does not measure the update rate a Z80 program could sustain on a physical Partner G.

For a field number `t` from 0 through 767, construct `city::Screen frame{city::Scene(t)}` with C++20 or later. The generator reserves exact glyphs for the pillar interiors. When a scene needs more than 128 patterns, it approximates the remaining details with the closest available glyphs. Small distant details can shimmer as the patterns change.

Data | AVDC destination
--- | ---
Row table | At 0000h, 24 little-endian addresses starting at 0040h and increasing by 132
`frame.codes` | Character plane at 0040h
`frame.attrs` | Attribute plane at 0040h
`frame.glyphs` | UDG memory at 2000h, 16 bytes per slot

PIO A and B are 18h and C4h. The SCN2674 uses SSR1 = 0040h, SSR2 = 0000h and display command 2Dh. IR00 through IR14 are `D8 3E BF 04 97 83 0B EA 00 30 00 00 00 00 00`.

Each saved video frame doubles the freshly scanned lines from one field. The uncompressed active pixels were checked against the glyphs and attributes for the full loop and the return to the first field.
