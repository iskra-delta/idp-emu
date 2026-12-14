# Night Shift on the Partner G

[![Green UDG skyline with scrolling clouds, pillars and sand](preview.gif)](city.mp4)

[Watch the movie](city.mp4) · [Download CITY.COM](CITY.COM) · [Read the Z80 source](city.asm)

## Run

Copy `CITY.COM` to a Partner G CP/M disk and type `CITY` at the prompt. Save any work first. **Reset to exit.** The demo takes over the video hardware, disables interrupts and uses a stack below C000h.

The recording shows the Partner G emulator booting into CP/M and running the program, with the boot sequence trimmed. The 224-step loop runs at 25 frames per second and lasts 8.96 seconds. Use the flat green monitor setting to match the recording. A physical Partner G has yet to be tested.

## How it works

The Z80 uploads a single 2 KiB font of 128 UDGs, blanks EF9367 graphics and sets 132 × 18 text mode with eight dots and 16 scan lines per character. PIO B is C4h. The Partner stretches bits 0, 2, 4 and 6 into four dot pairs. Attributes 04h, 14h and 24h supply normal, bright and dim reverse video.

The 36-byte row table and reusable strips of scenery occupy 3,633 addresses in each 4 KiB plane. Each row displays a 132-character window into its strip. The moon stays fixed as the windows slide at different speeds.

Layer | Average display dots per second
--- | ---:
Clouds | 50
Distant skyline | 75
Near towers | 100
Pillars | 200
Sand | 300

The pillars cross several layers. As they move, the Z80 writes short runs of characters and attributes to cover the new position and restore the exposed scenery. The program changes the row pointers behind the beam and finishes the remaining runs ahead of the next scan. It waits for the falling edge of RESTRICT on port 36h and checks READY on port 39h.

## Build

With the supplied `layout.inc` and `city.bin`, only the Pasmo command is needed. To change the artwork or timing, edit [build.py](build.py) and regenerate the data with Python 3.10 or later.

```sh
python3 build.py
pasmo --bin city.asm CITY.COM
```

The generator packs the fixed font, initial screen and timed update lists. It checks the memory limits, the write schedule and the wrap back to the opening scene. The executable contains everything required for playback.

## Verification

The emulator booted from a temporary copy of the Partner G system disk with the executable installed. The test sent `CITY` through the emulated keyboard. The active pixels in 456 consecutive fields matched the generated UDG and attribute data. The trace showed no AVDC port accesses during restricted intervals in playback. The movie retains each completed pair of fields and the GIF shows the same frames at half size.

[Earlier host-driven experiment](../README.md)
