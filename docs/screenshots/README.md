# Partner G video test screens

Open [index.html](index.html) locally to compare the 68 captures. Use the arrow keys to step through them and **Compare** to slide a reference over the current image. Amber values mark settings that differ. Open a PNG at 100% to see individual scan lines.

Start with [132 × 26](132x26.png) and [shifted porches](132x26-porch.png). Both use eight-dot cells to show the full glyph. Watch the text move against the graphics frame. Then compare [140 columns](140x26.png) with [the same mode at 90%](140x26-fit.png) to see both planes move together. For the change in character height, compare [12-line text](132x24-12.png) with [interlaced text](132x24-12-interlace.png). For a timing test, compare the [first interlaced field](interlace-a.png) with [the next field](interlace-b.png).

For user-defined characters, compare dot stretch off and on in [80 columns](index.html#udg-80-off) or [132 columns](index.html#udg-132-off). Only the ROM text should change. To check arrow symmetry, compare [80 columns with nine dots](udg-80-on.png) and [80 columns with eight dots](udg-80-8dot-on.png). The [UDG programming guide](../notes/patterns/AVDC-UDG.md) explains the glyph bytes and attributes.

[Watch Formula](formula/formula.mp4) or [run the Z80 demo](formula/README.md). The alpine road climbs, dips and bends in 88 × 36 text mode. The Z80 updates the UDG text display through the Partner G video ports.

[Watch Night Shift](city/partner/city.mp4) or [run CITY.COM](city/partner/README.md). The Partner G Z80 scrolls clouds, two skyline layers, foreground pillars and sand using a fixed UDG font. The [host-driven prototype](city/README.md) is available for comparison.

[Watch four UDG waves in parallax](waves/udg-132-waves.mp4) or [run the Z80 demo](waves/README.md). It scrolls the wave from [132 columns with stretch off](index.html#udg-132-off) at four speeds.

The [Tutankhamun demo](index.html#tutankhamun) draws a portrait entirely in text mode. [Run the Z80 demo or inspect the glyph data](tutankhamun/README.md). The portrait and its five captures adapt [Thomas Clouet’s photograph](https://commons.wikimedia.org/wiki/File:Golden_mask_of_Tutankhamun.jpg) with cropping, tone mapping and dithering under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).

## How to read the settings

[settings.tsv](settings.tsv) lists the programmed SCN2674 IR00–IR14 bytes, PIO ports, GDP scroll, screen start registers (including split flags), display command, cursor address, monitor geometry, AVDC field count and attribute warning for every image. Registers and ports use hex. Position, size and field count use decimal. Each row gives the settings for that capture. Some screens also use writes during scanout.

In **View → SCN2674 AVDC**, choose **Capture settings** before editing the clock, cell width or IR bytes. Resume the machine to see the result. **Restore** reapplies the captured values. Use **Devices → Monitor** for size and position. See [monitor timing and porch experiments](../notes/patterns/GDP-AVDC-CMAC-TIMING.md#monitor-scanout-and-porch-experiments).

The emulator ran [TUT.COM](tutankhamun/TUT.COM) for the five portrait captures with EF9367 graphics blanked (CR1 = 07h). For the synthetic patterns, a temporary test program populated text, attributes, custom characters and graphics memory, clocked the emulated chips and saved the monitor output at 1080 × 624. The settings alone cannot recreate those memory contents or change a running program’s row layout. The experimental modes have not been verified on a physical Partner G.

<details>
<summary>Initialisation and changes during capture</summary>

- The test program wrote 07h then 0Fh to each PIO control port (31h and 33h), then set PIO A and B. It wrote 00h twice and 10h to port 39h, streamed IR00–IR14 to 38h and wrote SSR1 and SSR2 low byte first to 3Ah/3Bh and 3Eh/3Fh.
- Linear text normally starts at 0040h. In row-table mode the table starts at 0000h. Each entry points to the source row, usually 0040h plus the row number times the column count. The top two bits select the character size when enabled.
- For synthetic patterns the EF9367 starts with CR1 = 03h, CR2 = 00h and CHSZ = 11h. The vector fans use drawing commands with CR2 = 00h through 03h. The discs use CR2 = 00h and PIO A = 1Ch.
- The AVDC starts with 2Dh for text or 2Fh for bitmap video. The page tests then send 28h to turn off text. The mid-field test changes PIO A from 18h to 19h at raster line 143 in two successive fields. The table records the final port value.
- The cursor and blink tests write 06ABh to 3Ch/3Dh and send 31h to 39h. The buffer tests change text memory during the first scan of each test row. They exercise row retention without an external processor bus request.

</details>

## Graphics and monitor

Capture | What to look for
--- | ---
[<img src="terrain-512.png" width="300" alt="Triglav · 512 lines">](terrain-512.png) | **[Triglav · 512 lines](terrain-512.png)**<br>The EF9367 draws the terrain, sun and frame. The SCN2674 supplies the double-height title, caption and status bars.
[<img src="terrain-256.png" width="300" alt="Triglav · 256 lines">](terrain-256.png) | **[Triglav · 256 lines](terrain-256.png)**<br>The same terrain sampled onto 256 stored lines. Look at diagonal edges and the spacing of the wireframe.
[<img src="terrain-scroll.png" width="300" alt="Graphics scroll · +96">](terrain-scroll.png) | **[Graphics scroll · +96](terrain-scroll.png)**<br>Port 36h moves the existing graphics down by 96 lines. The bottom wraps to the top while the text stays put.
[<img src="terrain-adjusted.png" width="300" alt="Size and position">](terrain-adjusted.png) | **[Size and position](terrain-adjusted.png)**<br>The monitor moves both planes 48 pixels right and 26 up, at 86% width and 87% height.
[<img src="terrain-green.png" width="300" alt="Green CRT">](terrain-green.png) | **[Green CRT](terrain-green.png)**<br>Inspect the fine mesh and the phosphor glow along the upper edge of the sun.
[<img src="terrain-orange-flat.png" width="300" alt="Orange · flat">](terrain-orange-flat.png) | **[Orange · flat](terrain-orange-flat.png)**<br>The orange palette without CRT effects. Compare the straight edges and thin lines at the top of the frame.
[<img src="terrain-amber.png" width="300" alt="Orange CRT">](terrain-amber.png) | **[Orange CRT](terrain-amber.png)**<br>Compare the amber phosphor, curved edges and scan lines with the flat output.
[<img src="terrain-white-flat.png" width="300" alt="Black and white · flat">](terrain-white-flat.png) | **[Black and white · flat](terrain-white-flat.png)**<br>Neutral grey levels preserve the difference between normal and highlighted text.
[<img src="terrain-white.png" width="300" alt="Black and white CRT">](terrain-white.png) | **[Black and white CRT](terrain-white.png)**<br>Look for the effect of the monochrome mask and the CRT edge treatment on the same scene.
[<img src="terrain-lcd.png" width="300" alt="LCD · flat">](terrain-lcd.png) | **[LCD · flat](terrain-lcd.png)**<br>Dark ink on a light background. This palette reverses the luminance without adding CRT effects.
[<img src="page-0.png" width="300" alt="Page 0 · terrain">](page-0.png) | **[Page 0 · terrain](page-0.png)**<br>AVDC display off. The EF9367 reads bank 0 while the text controller keeps clocking.
[<img src="page-1.png" width="300" alt="Page 1 · orbits">](page-1.png) | **[Page 1 · orbits](page-1.png)**<br>PIO A bit 0 selects the other graphics bank. The two families of curves are already in memory.
[<img src="page-midfield.png" width="300" alt="Page switch during scanout">](page-midfield.png) | **[Page switch during scanout](page-midfield.png)**<br>Switch from page 0 to page 1 at AVDC line 143 in each of two fields. The top half retains the terrain.
[<img src="vectors.png" width="300" alt="Four line styles">](vectors.png) | **[Four line styles](vectors.png)**<br>Identical vector fans drawn with EF9367 commands. From left to right, solid, dotted, dashed and dash-dot.
[<img src="vectors-xor.png" width="300" alt="XOR over vectors">](vectors-xor.png) | **[XOR over vectors](vectors-xor.png)**<br>Horizontal strokes fill the discs with XOR enabled. Where they cross an existing line the pixels go dark.

## Resolution and clocks

Capture | What to look for
--- | ---
[<img src="80x26.png" width="300" alt="80 × 26 · standard">](80x26.png) | **[80 × 26 · standard](80x26.png)**<br>The 16 MHz clock and nine-dot cells occupy all 1080 output pixels. The numbered side rails belong to the AVDC.
[<img src="88x27.png" width="300" alt="88 × 27 · overscan">](88x27.png) | **[88 × 27 · overscan](88x27.png)**<br>The 1188-pixel text width extends 54 pixels beyond each side. Watch the missing end labels.
[<img src="88x27-fit.png" width="300" alt="88 × 27 · 90% size">](88x27-fit.png) | **[88 × 27 · 90% size](88x27-fit.png)**<br>Reducing the monitor size reveals both ends without changing the AVDC registers.
[<img src="90x20-16.png" width="300" alt="90 × 20 · 16 MHz">](90x20-16.png) | **[90 × 20 · 16 MHz](90x20-16.png)**<br>Eight-dot cells. Column 10 starts at output x = 129, aligned with the vertical GDP marker.
[<img src="90x20-24.png" width="300" alt="90 × 20 · 24 MHz">](90x20-24.png) | **[90 × 20 · 24 MHz](90x20-24.png)**<br>Ten-dot cells. The spacing changes, but column 10 still starts at x = 129.
[<img src="132x26.png" width="300" alt="132 × 26 · standard">](132x26.png) | **[132 × 26 · standard](132x26.png)**<br>The 24 MHz clock and eight-dot cells span 1056 pixels. The text and graphics start at x = 17.
[<img src="132x27.png" width="300" alt="132 × 27 · extra row">](132x27.png) | **[132 × 27 · extra row](132x27.png)**<br>Reducing the vertical back porch from 14 lines to four makes room for an extra row.
[<img src="134x26.png" width="300" alt="134 × 26 · wider">](134x26.png) | **[134 × 26 · wider](134x26.png)**<br>The shorter horizontal sync pulse moves the first text dot to x = 1. All 134 cells fit.
[<img src="134x27.png" width="300" alt="134 × 27 · wider and taller">](134x27.png) | **[134 × 27 · wider and taller](134x27.png)**<br>Two more columns and one more row with the standard eight-dot cells. The graphics frame stays fixed.
[<img src="135x26.png" width="300" alt="135 × 26 · edge limit">](135x26.png) | **[135 × 26 · edge limit](135x26.png)**<br>The text starts at x = 1 and spans 1080 pixels. The last dot period falls outside the aperture.
[<img src="140x26.png" width="300" alt="140 × 26 · overscan">](140x26.png) | **[140 × 26 · overscan](140x26.png)**<br>The text extends from x = −15 to 1104. Both ends are clipped at the default monitor size.
[<img src="140x26-fit.png" width="300" alt="140 × 26 · 90% size">](140x26-fit.png) | **[140 × 26 · 90% size](140x26-fit.png)**<br>All 140 columns now fit. The graphics and text shrink together, including the resolution target.

## Porches and interlace

Capture | What to look for
--- | ---
[<img src="80x26-porch.png" width="300" alt="80 columns · shifted">](80x26-porch.png) | **[80 columns · shifted](80x26-porch.png)**<br>IR2 = 8E and IR3 = 23. The text moves 54 pixels right and eight up. The graphics grid stays fixed.
[<img src="132x26-porch.png" width="300" alt="132 columns · shifted">](132x26-porch.png) | **[132 columns · shifted](132x26-porch.png)**<br>IR2 = BE and IR3 = 23. The text moves 32 pixels left and eight up.
[<img src="linear.png" width="300" alt="Linear addressing">](linear.png) | **[Linear addressing](linear.png)**<br>The text bars sit between the EF markers. Sequential memory starts at 0040h with no row table.
[<img src="linear-porch.png" width="300" alt="Linear · shifted">](linear-porch.png) | **[Linear · shifted](linear-porch.png)**<br>An extra four character clocks of back porch separate the bars from their reference marks.
[<img src="missed-sync.png" width="300" alt="Missed sync window">](missed-sync.png) | **[Missed sync window](missed-sync.png)**<br>IR3 = 43 extends the front porch. The AVDC waits for the next lock pulse and skips a graphics field even though IR1 interlace is off.
[<img src="132x24-12.png" width="300" alt="132 columns · 12 lines">](132x24-12.png) | **[132 columns · 12 lines](132x24-12.png)**<br>IR0 = D8 and IR1 = 3E. All 24 rows fit. The graphics rulers have one tick per text row.
[<img src="132x24-12-interlace.png" width="300" alt="132 columns · 12 → 24 lines">](132x24-12-interlace.png) | **[132 columns · 12 → 24 lines](132x24-12-interlace.png)**<br>Only IR1 bit 7 changes. Each text row now spans two ruler ticks. Twelve full rows and part of row 13 fit. Open the PNG at 100% to see alternating dark lines.
[<img src="interlace-a.png" width="300" alt="80 columns · field A">](interlace-a.png) | **[80 columns · field A](interlace-a.png)**<br>IR1 = AF. Eleven scans now occupy 22 field lines. The lower text runs off the screen while the graphics frame stays in place.
[<img src="interlace-b.png" width="300" alt="80 columns · field B">](interlace-b.png) | **[80 columns · field B](interlace-b.png)**<br>One field later the illuminated text lines switch parity. Compare at native size.
[<img src="132-interlace-a.png" width="300" alt="132 columns · field A">](132-interlace-a.png) | **[132 columns · field A](132-interlace-a.png)**<br>IR1 = BE. Compare the numbered rows with 132 × 26. Each text row occupies twice the height against the same graphics target.
[<img src="132-interlace-b.png" width="300" alt="132 columns · field B">](132-interlace-b.png) | **[132 columns · field B](132-interlace-b.png)**<br>A consecutive field of the same 132-column card. The EF star remains steady.

## User-defined characters

Capture | What to look for
--- | ---
[<img src="tutankhamun.png" width="300" alt="Tutankhamun · orange">](tutankhamun.png) | **[Tutankhamun · orange](tutankhamun.png)**<br>The Z80 draws the mask in 112 × 36 text cells using all 128 UDGs. Look at the highlights around the eyes and the darker stripes in the headdress.
[<img src="tutankhamun-crt.png" width="300" alt="Tutankhamun · orange CRT">](tutankhamun-crt.png) | **[Tutankhamun · orange CRT](tutankhamun-crt.png)**<br>Compare the orange CRT with flat orange. The phosphor glow blends the dither dots across the cheeks. The character data stays the same.
[<img src="tutankhamun-green.png" width="300" alt="Tutankhamun · green">](tutankhamun-green.png) | **[Tutankhamun · green](tutankhamun-green.png)**<br>Compare the four green shades with flat orange. The character codes, attributes and dot stretch stay the same.
[<img src="tutankhamun-green-crt.png" width="300" alt="Tutankhamun · green CRT">](tutankhamun-green-crt.png) | **[Tutankhamun · green CRT](tutankhamun-green-crt.png)**<br>Compare the highlights on the nose and the stripes in the headdress with flat green to see how the CRT shader blends adjacent dots.
[<img src="tutankhamun-bw.png" width="300" alt="Tutankhamun · B&W">](tutankhamun-bw.png) | **[Tutankhamun · B&W](tutankhamun-bw.png)**<br>At native size, inspect how normal, bright and reverse video produce four luminance levels. Each pair of horizontal dots comes from a single stretched UDG bit.
[<img src="udg-80-off.png" width="300" alt="80 columns · stretch off">](udg-80-off.png) | **[80 columns · stretch off](udg-80-off.png)**<br>PIO B = 64h. In a nine-dot cell, UDG byte 01h lights dots 1, 2 and 9. The bright strip repeats the same RAM slots using character codes with bit 7 set.
[<img src="udg-80-on.png" width="300" alt="80 columns · stretch on">](udg-80-on.png) | **[80 columns · stretch on](udg-80-on.png)**<br>PIO B = 65h. The ROM alphabet thickens. The UDG stripes, icons and wave tiles keep the same widths because each RAM dot already extends one dot to the right.
[<img src="udg-80-8dot.png" width="300" alt="80 columns · 8 dots, original porches">](udg-80-8dot.png) | **[80 columns · 8 dots, original porches](udg-80-8dot.png)**<br>PIO B changes from 65h to 45h. The 49h arrow stroke now reads 11011011. The original porches put the first text dot 39 output pixels beyond the left edge.
[<img src="udg-80-8dot-on.png" width="300" alt="80 columns · 8 dots, stretch on">](udg-80-8dot-on.png) | **[80 columns · 8 dots, stretch on](udg-80-8dot-on.png)**<br>PIO B = 45h. IR1 = 33h and IR2 = 8Fh bring all 80 columns into view. The 960-pixel text area starts at x = 57. Check the arrows and the wave tile seams.
[<img src="udg-80-8dot-off.png" width="300" alt="80 columns · 8 dots, stretch off">](udg-80-8dot-off.png) | **[80 columns · 8 dots, stretch off](udg-80-8dot-off.png)**<br>PIO B = 44h. Compare the ROM alphabet with 45h. The UDG arrows stay symmetric and the stripes stay the same width.
[<img src="udg-132-off.png" width="300" alt="132 columns · stretch off">](udg-132-off.png) | **[132 columns · stretch off](udg-132-off.png)**<br>PIO B = C4h. Eight dots per cell. Read the stripe patterns from left to right. Byte 11h gives 11001100 and byte 55h gives a solid bar.
[<img src="udg-132-on.png" width="300" alt="132 columns · stretch on">](udg-132-on.png) | **[132 columns · stretch on](udg-132-on.png)**<br>PIO B = C5h. The ROM strokes widen. Compare the gaps in the 09h stripe and the seams between wave tiles. Both should be unchanged.
[<img src="udg-solid.png" width="300" alt="Spectrum · filled tiles">](udg-solid.png) | **[Spectrum · filled tiles](udg-solid.png)**<br>A synthetic 48-band meter built from text cells. The two halves of each bar use codes 7Fh and FFh. Both select slot 127 at 27F0h.
[<img src="udg-outline.png" width="300" alt="Spectrum · redefined tiles">](udg-outline.png) | **[Spectrum · redefined tiles](udg-outline.png)**<br>Only the middle seven scan bytes in slot 127 change from 55h to 41h. Every bar becomes hollow. The screen cells, peak markers and labels stay the same.

## Characters and attributes

Capture | What to look for
--- | ---
[<img src="character-sizes.png" width="300" alt="Character sizes and tiles">](character-sizes.png) | **[Character sizes and tiles](character-sizes.png)**<br>Row-table bits select normal, double-width and double-height text. The lower traces use eight custom glyphs in character RAM.
[<img src="stretch-off.png" width="300" alt="Dot stretch off">](stretch-off.png) | **[Dot stretch off](stretch-off.png)**<br>PIO B changes from 65h to 64h. Compare the width of the ROM strokes with the custom tiles below.
[<img src="attribute-mix.png" width="300" alt="Text over graphics">](attribute-mix.png) | **[Text over graphics](attribute-mix.png)**<br>Read each attribute across black, filled and striped backgrounds. Regular text disappears on regular graphics. Reverse video reveals the two-bit OR.
[<img src="attribute-clash.png" width="300" alt="Reserved attribute warning">](attribute-clash.png) | **[Reserved attribute warning](attribute-clash.png)**<br>A single space has attribute 40h. The monitor marks black areas dark red to flag the invalid monochrome attribute.
[<img src="cursor-on.png" width="300" alt="Cursor · visible">](cursor-on.png) | **[Cursor · visible](cursor-on.png)**<br>A three-line cursor follows the command. The right column uses character blink.
[<img src="cursor-off.png" width="300" alt="Cursor · hidden">](cursor-off.png) | **[Cursor · hidden](cursor-off.png)**<br>Sixteen fields later the cursor disappears. The character blink phase has not changed yet.
[<img src="blink-dim.png" width="300" alt="Character blink · dim">](blink-dim.png) | **[Character blink · dim](blink-dim.png)**<br>At field 68 the right column has changed intensity. The left column is the steady reference.
[<img src="avdc-bitmap.png" width="300" alt="Bitmap video">](avdc-bitmap.png) | **[Bitmap video](avdc-bitmap.png)**<br>The AVDC reads a new byte for each group of eight dots on every scan line. The two interference sources use 720 × 180 bits. The outer frame is GDP video.

## Splits and scrolling

Capture | What to look for
--- | ---
[<img src="split-repeat.png" width="300" alt="Two automatic splits">](split-repeat.png) | **[Two automatic splits](split-repeat.png)**<br>SPL1 selects 0500h at row 7. SPL2 reloads it after row 14. The two graphs share the same eight rows of memory.
[<img src="scroll-1.png" width="300" alt="Scroll · 1 line">](scroll-1.png) | **[Scroll · 1 line](scroll-1.png)**<br>IR12 = 86 and IR13 = 92 define the scrolling region. The first source row has lost one line.
[<img src="scroll-6.png" width="300" alt="Scroll · 6 lines">](scroll-6.png) | **[Scroll · 6 lines](scroll-6.png)**<br>The top and bottom partial rows share one character height. The header and footer hold still.
[<img src="scroll-10.png" width="300" alt="Scroll · 10 lines">](scroll-10.png) | **[Scroll · 10 lines](scroll-10.png)**<br>The incoming bottom row is almost complete. The top row has one scan line left.

## Buffer modes

Capture | What to look for
--- | ---
[<img src="buffer-0.png" width="300" alt="Independent">](buffer-0.png) | **[Independent](buffer-0.png)**<br>The harness clears the right test cells just after their first scan. Later scans see blanks. The left column is untouched.
[<img src="buffer-1.png" width="300" alt="Transparent">](buffer-1.png) | **[Transparent](buffer-1.png)**<br>The same direct VRAM changes with transparent mode selected. Without a processor bus request the output matches independent mode.
[<img src="buffer-2.png" width="300" alt="Shared">](buffer-2.png) | **[Shared](buffer-2.png)**<br>No external PBREQ is supplied. The memory changes are visible immediately on following scans.
[<img src="buffer-3.png" width="300" alt="Row buffer">](buffer-3.png) | **[Row buffer](buffer-3.png)**<br>The first scan copies character and attribute bytes to row RAM. All eleven scans retain the bars despite the memory changes.
