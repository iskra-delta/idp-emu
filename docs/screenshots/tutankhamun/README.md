# Tutankhamun in Partner G text mode

[![Tutankhamun in orange CRT mode](../tutankhamun-crt.png)](../tutankhamun-crt.png)

[Green CRT](../tutankhamun-green-crt.png) · [Flat green](../tutankhamun-green.png) · [Flat orange](../tutankhamun.png) · [Black and white](../tutankhamun-bw.png) · [Compare in the gallery](../index.html#tutankhamun)

## Run the demo

Copy [TUT.COM](TUT.COM) to a Partner G CP/M disk and run `TUT`. **Reset to exit.** The program takes over the display, disables interrupts and halts after drawing the portrait. Save any open work first.

The gallery captures came from running the Z80 binary at 0100h in the emulator. The program writes the glyphs and screen through the video ports. It blanks the EF9367 with CR1 = 07h and uses SCN2674 text mode throughout. This experimental timing has only been tested in the emulator.

## How the portrait fits

The [GDP schematic, sheet 9/14](<../../vendor/IDC-Partner GDP_nacrt.pdf#page=10>) shows 4 KiB of character codes and 4 KiB of attributes. Each address selects one byte from each plane. The demo sets IR09 to 30h and uses 0040h–0FFFh, leaving the first 64 locations free in both planes.

The SCN2674 displays **112 × 36 cells**. Each cell spans eight dots and eight scan lines. Bits 0, 2, 4 and 6 of a glyph row light the left dot of each pair. Hardware dot stretch fills the right dot. That gives a 4 × 8 pattern in each cell and **448 × 288 picture samples** across the screen.

The [encoder](encode.cpp) crops the face, darkens the blue inlays relative to the gold and boosts local contrast. A 4 × 4 Bayer matrix sets the dither pattern. The first 17 glyphs cover 17 evenly spaced densities from empty to solid. The encoder fits the remaining 111 to details in the portrait and chooses a glyph and attribute for each cell. It uses all 128 slots.

Attribute | Appearance in flat black and white | Cells
--- | --- | ---:
04h | Normal dots at 168 on black | 2,110
14h | Bright dots at 232 on black | 1,013
24h | Black dots on a dim background at 88 | 525
34h | Black dots on a background at 168 | 384

All four attributes select writable character RAM. The brightness values are on a 0–255 scale. Change the monitor palette or CRT setting to view the same data with a different phosphor.

## Picture format

[tut.pic](tut.pic) contains 9,088 bytes without a header. Offsets and AVDC addresses below are hexadecimal.

File offsets | Contents | AVDC destination
--- | --- | ---
0000–03FF | 128 glyphs, eight scan bytes per glyph | First eight bytes of each 16-byte slot at 2000h + 16 × code
0400–237F | 4,032 pairs of character code and attribute, left to right and top to bottom | Character and attribute planes at 0040h–0FFFh

[tut.asm](tut.asm) sets PIO A to 18h and PIO B to C4h for eight-dot cells at 24 MHz. It uses linear addressing with SSR1 = 0040h. See [settings.tsv](../settings.tsv) for IR00–IR14 and [the UDG guide](../../notes/patterns/AVDC-UDG.md) for the hardware layout.

## Rebuild

Run these commands in this directory. With the supplied picture, only Pasmo is needed.

```sh
pasmo --bin tut.asm TUT.COM
```

To regenerate the picture, download the [full-size 2500 × 3333 JPEG](https://upload.wikimedia.org/wikipedia/commons/8/8a/Golden_mask_of_Tutankhamun.jpg). The C++17 encoder uses the stb headers fetched by the emulator build. Adjust the crop and dither constants in `sample` to experiment.

```sh
c++ -std=c++17 -O3 -I../../../third_party/stb encode.cpp -o /tmp/encode-tut
/tmp/encode-tut Golden_mask_of_Tutankhamun.jpg tut.pic
pasmo --bin tut.asm TUT.COM
```

Source JPEG SHA-256 is `2c88ba6b5196f6ae619bf8bc724a881bc47e090ffa4293da7d042f92f5a297a1`. Floating-point optimizations can affect which glyph wins a close match.

## Image credit

[Golden mask of Tutankhamun](https://commons.wikimedia.org/wiki/File:Golden_mask_of_Tutankhamun.jpg) by Thomas Clouet, licensed under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). The cropped, tone-mapped and dithered portrait in `tut.pic`, its embedded copy in `TUT.COM` and all five emulator captures are shared under the same license.
