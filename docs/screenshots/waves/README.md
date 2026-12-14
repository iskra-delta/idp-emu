# Four UDG waves on the Partner G

[![Four green waves scrolling at different speeds](preview.gif)](udg-132-waves.mp4)

[Watch the full screen at 50 fps](udg-132-waves.mp4) · [Download WAVES.COM](WAVES.COM) · [Original test screen](../udg-132-off.png)

The movie shows five 2.56-second cycles in flat green. The GIF crops the blank margins and loops once every 128 fields. The emulator ran the Z80 binary with the EF9367 blanked. For the recording, each field’s newly drawn lines were doubled to give 50 progressive frames per second.

## Run or rebuild

Run `WAVES` on a Partner G CP/M disk. **Reset to exit.** The demo takes over the display and disables interrupts. It has been tested in the emulator only.

To rebuild with Python 3 and Pasmo, run these commands here.

```sh
python3 tiles.py
pasmo --bin waves.asm WAVES.COM
```

## How it scrolls

The demo uses the same 132 × 26 text timing and C4h setting on port 32h as the original. Each wave occupies one 8 × 11 character row across all 132 columns. The four rows alternate bright and normal green. The ROM stretch setting is off and UDG dot stretch remains active.

[tiles.py](tiles.py) generates the original 128-dot cosine at eight horizontal offsets, reusing identical glyphs. The 93 slots include a blank character. At odd offsets, a lone dot at the left edge of a cell stretches into the next dot.

[waves.asm](waves.asm) loads the glyphs and two sets of eight strips, one set per brightness. Each strip holds 132 characters plus 15 for wrapping. The row table, shared blank row and strips all fit below 1000h in each 4 KiB plane.

At vertical blank the program changes just four two-byte row addresses. The waves start 16 dots apart in phase and move left by 1, 2, 3 and 4 dots per field, from top to bottom. The character patterns remain fixed.
