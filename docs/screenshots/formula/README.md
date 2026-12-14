# Formula on the Partner G

[![A green alpine road with moving kerbs and marker posts](preview.gif)](formula.mp4)

[Watch the full lap](formula.mp4) · [Download FORMULA.COM](FORMULA.COM) · [Z80 source](formula.asm) · [Course generator](track.py)

The 16-second loop follows a mountain road through straights, left and right bends, climbs and descents. Clouds, mountain ridges and fir trees move at different rates. The camera follows a fixed route.

## Run the demo

Copy `FORMULA.COM` to a Partner G CP/M disk and run `FORMULA`. Save any open work first. **Reset to exit.** The demo takes over the video hardware, disables interrupts and sets the stack at C000h. Use flat green for the palette in the recording.

The movie comes from running the assembled Z80 program at 0100h in the Partner G emulator. All animation is performed by the guest through the video ports. The capture harness clocks the machine and records its monitor output. Physical Partner G timing remains unverified.

## How the road works

The SCN2674 displays 88 × 36 cells of eight dots by eight scan lines at 16 MHz. PIO B is 44h. Bits 0, 2, 4 and 6 of each glyph row become four pairs of dots through UDG stretch. The EF9367 graphics plane stays blank.

The program loads 128 glyphs once. The road, kerbs, centre dashes and posts use 78 slots. The other 50 approximate the background patterns. Every displayed cell selects writable character RAM, including empty cells and the reverse-video grass.

The 72-byte row table and reusable scenery and road strips occupy 4,052 bytes of each 4 KiB plane. Each road strip represents a distance from the camera. A bend shifts distant strips farther sideways than nearby ones. The road edge glyphs join the offsets of adjacent strips. The horizon moves between rows 11 and 17 to simulate changes of grade. The perspective calculation spaces the posts and stripes more closely in the distance.

The Z80 plays 400 sets of instructions to update the display, one every two fields. Each set contains row addresses and references to changed runs of characters and attributes. The generator schedules writes behind or ahead of the beam. The program uses the two AVDC split events as timing marks, waits for the falling edge of RESTRICT on port 36h and checks READY on port 39h. A burst contains at most six cell writes.

## Rebuild

The supplied `road.bin` and `layout.inc` are enough to assemble the demo with Pasmo. To regenerate them, run the first command with Python 3.10 or later in this directory.

```sh
python3 track.py
pasmo --bin formula.asm FORMULA.COM
```

Edit the keyframes in `course()` to change the route. Each keyframe gives the lap step, the horizontal offset at the horizon and the horizon row. The generator checks memory use and the write schedule.

## Recording checks

The recording takes the completed pair of fields for each step at 25 fps. The active pixels from 810 consecutive fields matched the generated UDG patterns and attributes, including the start of the second lap. The emulator trace showed no AVDC port accesses while RESTRICT was asserted during playback.
