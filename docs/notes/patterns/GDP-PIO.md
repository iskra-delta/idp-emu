# Pattern: Partner Video Hardware and Thomson Display Initialization

Category: Display / BIOS / PIO / Monitor Timing  
Date(s): 2021-04-06, 2021-05-28, 2026-03-20

## Problem / Purpose

Document the Iskra Delta Partner video subsystem, including monitor assumptions,
and summarize how BIOS initializes the Thomson graphics path. Clarify how the
GDP-board PIO and display controllers are configured to produce valid video.

## Findings / Observations

### Monitor Hardware

- Vendor: **Matsushita**
- Model: **M-12021NB**, 12" green phosphor CRT monitor
- Vertical Refresh Rate: **60 Hz**
- Horizontal Sync Frequency: **15.75 kHz**
- These rates are in the **525-line/60 Hz** timing family, not 625-line PAL.
  The emulator's 624-line composition canvas must not be used as the physical
  monitor scan total.
- The AVDC text timing matches this line rate: with the 16 MHz 80-column dot
  clock (user manual, Appendix D) a line is 112 x 9 dots = 63 us (15.9 kHz),
  and 132 columns give 63.3 us. The frame is about 51 Hz (the manual,
  Appendix A, gives 50 Hz). An earlier 18 MHz assumption would have given a
  17.9 kHz line.

Do not infer AVDC timing from the output canvas. The ROM's `IR4 = 0x99`
decodes to 26 active rows and `IR0 = 0xD0` decodes to 11 scan lines per
character row. The `1080x624` framebuffer is the emulator's common monitor
composition space, not a literal decode of those two registers.

### BIOS Code Analysis – PIO and Display Setup

#### `pio_init` — initialize PIO for display and input

Key observations from ROM and emulator tracing:

- Startup programs the GDP-board local PIO (`0x30..0x33`) before AVDC/GDP initialization.
- GDP (EF9367) and AVDC (SCN2674) are coupled in output composition through board glue,
  but they use separate memory/state.
- Clearing GDP graphics does not clear AVDC text memory, and vice versa.

### Display Composition Model (Validated)

- Full visible raster: **1080 x 624** (the 80-column text line, 80 x 9 dots at
  16 MHz, is 1080 periods of 24 MHz; 132 columns take 1056 and are centered)
- GDP graphics plane (EF9367): **1024 x 512**, centered in the full raster.
- AVDC text plane (SCN2674): logical **132 x 26** characters in the full raster space
  (8 x 12 character cells for geometry/composition).
- Final monitor output is a composition of both planes.

### EF9367 Runtime Mode Changes (Observed in Probe)

- During GDP boot text drawing, EF9367 control registers are not static.
- Typical sequence observed:
  - `CR1 = 0x03` (stable through bootstrap paths)
  - `CHSZ` switches between `0x03`, `0x21`, `0x22` (and later `0x32/0x33` in graphic-heavy code)
  - `CR2` briefly toggles `0x08` during side-annotation/rotated text phases, then returns to `0x00`
  - later drawing code also uses `CR2 = 0x10` in non-boot loops.
- Practical implication:
  - EF text rendering must honor **runtime magnification** (`CHSZ`) and **orientation modes** (`CR2`) or bootstrap visuals will diverge from hardware behavior.

### Operational Notes for Emulation

- The GDP screen should behave as a monitor, not as a terminal widget.
- No synthetic cursor should be shown before AVDC enables cursor via command flow.
- AVDC should be driven by its command and buffer protocol (char/attr latches and delayed commands), not by direct terminal text assumptions.
- GDP PIO Port B is also part of raster timing:
  - bit 7 selects the 16 MHz or 24 MHz SCB2675 dot-clock path (user manual,
    Appendix D: "24 / 16 MHz text video clock");
  - bits 6:5 drive `C1:C0`, selecting 10, 7, 8, or 9 dots/character;
  - CCLK is the selected dot clock divided by that character width;
  - bit 0 is dot stretch for the whole screen (user manual, Appendix D); the
    firmware sets it for 80 columns (`65h`) and clears it for 132 (`C4h`).
- Attribute bit 2 selects the 128-by-16 user-defined character RAM. Attribute
  bit 3 is "protect" and does not affect the display. (An earlier schematic
  reading had attribute bit 3 driving dot stretch; the manual supersedes it.)

The complete port map, clock equations, and command-cycle cases are in
[GDP-AVDC-CMAC-TIMING.md](GDP-AVDC-CMAC-TIMING.md).
