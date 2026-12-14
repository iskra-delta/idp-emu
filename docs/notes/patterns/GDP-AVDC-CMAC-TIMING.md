# Partner GDP, AVDC, and CMAC Timing Contract

Category: Display / EF9367 / SCN2674 / SCB2675 / GDP Board Glue  
Date: 2026-08-26

## Purpose and Source Priority

This is the detailed timing and register reference for the Partner GDP video
board. It records which behavior comes from a chip specification, which comes
from Partner wiring, and which is an emulator choice. That distinction matters:
the EF9367, SCN2674, and SCB2675 use different clock domains, while several
visible controls are implemented in board glue rather than in either display
controller.

Use sources in this order when resolving a disagreement:

1. Partner board schematics: `docs/vendor/Graficna_kartica.pdf` and
   `docs/vendor/IDC-Partner GDP_nacrt.pdf`.
2. SCN2674 specification:
   `docs/vendor/Signetics_1986_SCN2674_AVDC_pp134-165.pdf`.
3. SCB2675 specification:
   `docs/vendor/Signetics_1986_SCB2675_CMAC_pp166-176.pdf`.
4. SGS-Thomson EF9367 specification, December 1988:
   <https://wolfgangrobel.de/sbc/files_vme/EF9367.pdf>.
5. Partner ROM traces and focused emulator tests.

The implementation references are:

- `lib/chipsex/thomson/ef9367.h`
- `lib/chipsex/signetics/scn2674.h`
- `src/partner_gdp.cpp`
- `src/gdp_monitor.hpp`
- `tests/test_ef9367.cpp`
- `tests/test_scn2674.cpp`
- `tests/test_partner_gdp_memacc.cpp`

## Clock Domains

The emulator master tick is one 4 MHz Z80 T-state, or 250 ns.

### EF9367 GDP clock

The Partner derives EF9367 `CK` by dividing the 24 MHz video crystal by 16:

```text
EF CK = 1.5 MHz
1 EF CK = 666.667 ns = 8/3 emulator master ticks
```

The emulator retains the fractional phase. For an operation requiring `N` EF
clocks and beginning at phase `p`, where `p` is 0 through 7 eighths of an EF
clock already elapsed, its remaining 4 MHz BUSY count is:

```text
master_ticks = ceil((8*N - p) / 3)
```

Do not replace this with `ceil(8*N/3)` per command: doing so discards phase
and introduces cumulative timing drift.

Each line spans 96 CK (64 µs). The EF9367 timing diagrams on pages
6-63 through 6-65 of the [local datasheet](../../datasheets/EF9367_SGS-Thomson.html#p6-63)
give the sync, blanking and memory windows. The chip uses the same counter for
composite sync, scanout, VB, IRQ, light pen, memory arbitration and clear timing.

| FM1:FM0 | Modeled FMAT | Lines per field | Active lines per field |
| --- | --- | --- | --- |
| 00 | low | 312 | 256 |
| 11 | high | 312 then 313 | 256 |
| 01 | CK | 262 then 263 | 208 |
| 10 | inverted CK | 262 | 208 |

The two steady levels match the Partner's 256- and 512-line modes. The
mapping of mixed PIO levels to the two clock polarities assumes FM0 selects
interlace. This part of the PAL logic needs board verification. Interlaced
sync starts halfway through the first line of every other field, giving
exactly 312.5 or 262.5 lines between vertical edges.

### AVDC and CMAC clocks

PIO Port B selects the SCB2675 dot clock and dot-clock divider. The CMAC emits
the character clock used by the SCN2674:

```text
CCLK = DCLK / dots_per_character
```

For the Partner's SCB2675B:

| PIO B bits 6:5 (`C1:C0`) | Dots/character | CCLK high/low DCLKs |
| --- | ---: | --- |
| `00` | 10 | 5/5 |
| `01` | 7 | 3/4 |
| `10` | 8 | 4/4 |
| `11` | 9 | 4/5 |

PIO B bit 7 selects `DCLK`: zero selects 16 MHz and one selects 24 MHz
(Partner user manual, Appendix D, port 32h bit 7: "24 / 16 MHz text video
clock").
The firmware programs free-running line durations of 63 µs
(112 × 9 dots at 16 MHz) and 63.333 µs (190 × 8 at 24 MHz).
The GDP board gates DCLK at AHSYNC until GDPSYNC releases it.
With horizontal lock, both lines take 64 µs. The CMAC divider and
AVDC pause together. The CPU and EF9367 continue running.

The emulator advances both DCLK and CCLK with fractional accumulators relative
to the 4 MHz master tick. PIO writes change the live clock; they are not merely
renderer width hints.

The PIO-B bits (port 32h), per the user manual, Appendix D, with the board
nets from Partner schematic sheets 10 and 14:

| PIO B bit | Board net | Function |
| ---: | --- | --- |
| 0 | `CA0` | dot stretch (CMAC `DOTS`) |
| 1 | `CA1` | CMAC `CMODE` cursor-mode input |
| 2 | `CA2` | CMAC `M/C` color/monochrome select |
| 3 | `CA3` | CMAC `ABLUEF/ABLANK` |
| 4 | `CA4` | CMAC `AGREENF/BKGND` |
| 5 | `CA5` | CMAC `C0` divider input |
| 6 | `CA6` | CMAC `C1` divider input |
| 7 | `CA7` | 16/24 MHz DCLK multiplexer select |

Dot stretch is therefore a screen-wide setting from PIO B bit 0. An earlier
schematic reading had attribute bit 3 (`ATTD3`) driving `DOTS` and `CA0`
unconnected; the manual says attribute bit 3 is "protect", which does not
affect the display, and the firmware sets PIO B bit 0 for 80 columns (`65h`;
the boot ROM writes `6Dh`) and clears it for 132 columns (`C4h`). The
per-character CMAC attributes come from the attribute RAM.

Typical useful combinations are:

| Use | PB7 | `C1:C0` | DCLK | CCLK | Active-dot width |
| --- | ---: | --- | ---: | ---: | ---: |
| 80-column | 0 | `11` | 16 MHz | 1.78 MHz | 80 x 9 = 720 dots, represented as 1080 24-MHz raster periods |
| 132-column | 1 | `10` | 24 MHz | 3 MHz | 132 x 8 = 1056 dots |

The first row is a common ROM configuration, not a restriction: all four
divider settings and both clocks are live.

## EF9367 Register and Board Interface

The EF9367 occupies `0x20..0x2F`. Reserved register reads return `0xFF`.

| Port | Read | Write |
| --- | --- | --- |
| `0x20` | STATUS, clears latched EF interrupt flags on real hardware | CMD |
| `0x21` | CTRL1 | CTRL1 |
| `0x22` | CTRL2 | CTRL2 |
| `0x23` | CSIZE | CSIZE |
| `0x25` | DELTAX | DELTAX |
| `0x27` | DELTAY | DELTAY |
| `0x28`, `0x29` | X upper nibble, X low byte | same |
| `0x2A`, `0x2B` | Y upper nibble, Y low byte | same |
| `0x2C`, `0x2D` | light-pen X/Y; reading either clears the hit indication | read-only |
| `0x2F` | non-destructive STATUS on the chip | reserved |

STATUS bit 0 is light-pen availability, bit 1 is vertical blank, bit 2 is
READY, and bit 3 is coordinate overflow. Bits 4, 5, and 6 latch enabled
light-pen, vertical-blank, and READY interrupts; bit 7 reports their combined
interrupt state. Reading `0x20` acknowledges those latches, while `0x2F` is a
non-destructive status read. READY is low while the modeled command BUSY count
is nonzero. Command `0x0F` also holds READY low while its memory request is
pending and during the complete `MW` cycle. Software must not issue another
command until READY is high.

CTRL1 bits 0 and 1 select down/up and pen/eraser. CTRL2 bits 1:0 select line
style, bit 2 selects tilted characters, and bit 3 selects vertical character
advance. CSIZE holds `P` in the high nibble and `Q` in the low nibble; a zero
nibble encodes 16, not zero.

PIO Port A provides Partner board controls outside the EF9367:

| Bit | Signal | Meaning |
| ---: | --- | --- |
| 0 | `RBNK` | displayed/read page |
| 1 | `WBNK` | page modified by drawing |
| 2 | `XORM` | toggle plotted memory bits |
| 3, 4 | `FM0`, `FM1` | Partner format controls: `00` = 256 logical lines, `11` = 512; see the FMAT table for mixed levels |
| 5 | — | no EF status input on Port A |
| 6 | — | no AVDC status input on Port A |
| 7 | `SCRLM` | active-low external scroll enable |

The PIO must first be programmed as an output. After PIO reset, writing its
data register only changes the internal latch and does not drive these board
signals. EF `/IRQ` drives `ASTB`, and conditioned AVDC `/IRQ` drives `BSTB`;
the PIO observes them through its handshake/interrupt pins.

### EF9367 command cycles

The following counts are EF `CK` cycles. Convert them to 4 MHz master ticks
with the phase-aware formula above.

| Command class | EF CK BUSY time in the emulator | Detailed case |
| --- | ---: | --- |
| Register-only/default command | 2 | Models the command synchronizer's maximum two CK. Includes pen/eraser select, up/down, X/Y home, and otherwise unmodeled commands. |
| Standard vector `0x10..0x1F` | `4 + dots` | Two sync CK + two initialization CK + one CK per component dot, including both endpoints. Commands `0x18..0x1F` replace the smaller delta with the larger. |
| Small vector `0x80..0xFF` | `4 + dots` | Same sequence; DELTAX and DELTAY are taken from the packed command fields. |
| Printable character `0x20..0x7F` | `6P * 8Q = 48PQ` | Includes the one-dot inter-character spacing in the six-dot cell. |
| Solid block `0x0A` | `48PQ` | Draws `5P x 8Q`, then advances by the normal `6P` character pitch; timing includes the sixth spacing column. |
| Solid block `0x0B` | `16PQ` | `4P * 4Q`. |
| Clear/reset/scan `0x04`, `0x06`, `0x07`, `0x0C` | wait to next VB falling edge + one progressive field or one interlaced frame | One field in 256-line/non-interlaced format; two fields in 512-line/interlaced format. |
| Direct memory request `0x0F` | wait for next free memory cycle + 1 CK | READY is low while pending and while `MW` is active. The worst normal-display wait is 64 CK. |

For standard vectors, `steps` and `dots` are:

```text
0x10, 0x16 axis vectors: steps = abs(DELTAX)
0x12, 0x14 axis vectors: steps = abs(DELTAY)
0x11, 0x13, 0x15, 0x17: steps = max(abs(DELTAX), abs(DELTAY))
0x18..0x1F: first replace both deltas by max(abs(DELTAX), abs(DELTAY))
dots = steps + 1
busy_CK = steps + 5
```

For small vectors, DELTAX is `(CMD >> 5) & 3` and DELTAY is
`(CMD >> 3) & 3`; the same axis/oblique rule is selected by command bits 2:0.
A zero-length vector consequently takes five CK and plots its origin once.

Examples at phase zero:

| Operation | EF CK | 4 MHz ticks |
| --- | ---: | ---: |
| Zero-length vector | 5 | 14 |
| Oblique vector with `max(dx,dy)=100` | 105 | 280 |
| Character at `P=Q=1` | 48 | 128 |
| `4x4` block at `P=Q=1` | 16 | 43 |
| Clear issued at raster reset | 63,552 | 169,472 |

The clear example consists of 3,552 CK to VB falling at line 37, followed
by 60,000 CK of interlaced scanning in the 625-line mode.

Rendering/memory mutation currently happens atomically when the command is
accepted; READY remains low for the duration above. Thus CPU-visible command
latency is modeled, but partially drawn vectors and progressive clear tearing
are not yet exposed.

### Direct graphics-memory access and the port `0x36` pixel latch

Each collective memory interval starts at CK 23 and lasts 64 CK.
In 625-line mode display occupies lines 37 through 292 and refresh occupies
lines 10–13, 26–29 and 298–301. In 525-line mode display occupies lines
36 through 243 and the last refresh moves to lines 248–251.
Command `0x0F` waits until `ALL` is
high, asserts active-low `MW` for one complete free CK, and raises READY only
after that CK has ended.

The EF9367 provides the address and handshake but no internal pixel-data
register. Partner sheet 7 completes the path externally: IC22 derives `LOAD`
from the `MW` memory cycle, IC1 latches active-low `DOUT`, and IC15 returns its
Q output on CPU D7 when port `0x36` is read. D4 simultaneously carries the
AVDC `RESTRICT` latch. A successful access therefore uses:

```text
set X/Y -> command 0Fh -> poll port 2Fh READY -> read port 36h D7 -> invert D7
```

The latch follows `WBNK` and retains its value until another direct-access
cycle completes. There is no byte-wide GDP-memory path to the Z80.

### EF line patterns and XOR

CTRL2 patterns restart at phase zero for each vector:

| CTRL2 bits 1:0 | Pattern, repeated |
| --- | --- |
| `00` | continuous |
| `01` | 2 on, 2 off |
| `10` | 4 on, 4 off |
| `11` | 10 on, 2 off, 2 on, 2 off |

Pattern choice does not change vector BUSY time; the generator consumes one
CK per component dot whether its write-enable is on or off.

Partner `XORM` toggles every position the GDP attempts to plot. This applies
with either EF pen or eraser selected. Pen/eraser-up still suppresses plotting.
Consequently, repeating the same stroke is an exact involution. Treating an
eraser plot as a no-op in XOR mode is incorrect.

## SCN2674 Board Ports

The Partner does not expose the SCN2674 as a flat twelve-register window:

| Port | Read | Write |
| --- | --- | --- |
| `0x34` | character interface latch | character interface latch |
| `0x35` | attribute interface latch | attribute interface latch |
| `0x36` | active-low GDP pixel D7 plus AVDC `RESTRICT` D4 | GDP external scroll latch |
| `0x37` | `0xFF` | no AVDC effect |
| `0x38` | interrupt register | initialization-register data |
| `0x39` | status register | command register |
| `0x3A`, `0x3B` | screen-start 1 low/high | same |
| `0x3C`, `0x3D` | cursor address low/high | same |
| `0x3E`, `0x3F` | screen-start 2 low/high | same; upper write bits 6/7 enable automatic split 1/2 |

All AVDC display addresses are 14-bit and wrap modulo 16 KiB. The split-enable
bits in screen-start 2 upper are write-only; reads return only address bits
5:0.

The status/interrupt event bits are:

| Bit | Event |
| ---: | --- |
| 4 | vertical blank |
| 3 | line zero |
| 2 | split 1 |
| 1 | delayed command ready/completed |
| 0 | split 2 |

Status read bit 5 is RDFLG: one means no delayed command is active. It becomes
zero when a delayed command is accepted and becomes one on completion. The
interrupt register contains the enabled, latched event bits.

### Partner row-table access restriction

Port `0x36` bit 4 is often mistaken for HSYNC. The GDP schematic shows that
IC26, a 74S374, captures the SCN2674's multiplexed DADD13/LL (`last line`)
value at the falling edge of `BLANK`. The captured value is named `RESTRICT`
and is returned on data bit 4. It is high for the complete last scan line of
each character row and low for the other scan lines.

This circuit implements the SCN2674 data-sheet rule for row-table addressing
in independent/transparent mode: the CPU must not access the AVDC while the
chip is reading the row table. The conservative hardware indication covers
the whole last scan line, including the two-CCLK row-table fetch in its
blanking interval. The real-machine-tested helper is therefore:

```c
while ((AVDC_ACCESS & 0x10) == 0); /* wait until last line */
while ((AVDC_ACCESS & 0x10) != 0); /* wait until following line zero */
```

For an ordinary active row it returns just after the restricted last line, at
line zero of the following character row. At the bottom active row, vertical
blank keeps `BLANK` asserted, so IC26 cannot capture a new low LL value; the
restriction latch remains high through vertical blank and falls at line zero
of the next field. It is an alignment operation, not a persistent bus grant.
AVDC status bit 5 (`RDFLG`) is an independent handshake and must still be
checked before changing a cursor/pointer address or issuing another delayed
command.

During horizontal lock both BIOS modes have a ten-line safe span of
640 µs (2,560 Z80 T-states) and a one-line restriction of 64 µs (256
T-states). Software should allow for polling and return overhead. For
other modes the interval covers one fewer than the programmed number
of scan lines per character row. Its duration includes DCLK holds.

Safe duration and `avdc_wait_access()` latency are different quantities. The
routine does not merely wait while the signal is high. Even if called while
`RESTRICT` is already low, its first loop deliberately waits for the next high
period, and its second loop waits for the subsequent falling edge:

```text
line 0      ...      line 9     line 10             next line 0
RESTRICT=0  safe     RESTRICT=0  RESTRICT=1, unsafe  RESTRICT=0, return
```

Consequently, a call made at a random time normally waits between almost zero
and one complete character-row period. An ordinary 11-line row takes
704 µs (2,816 T-states) in either BIOS mode. Across the bottom of the
screen the nominal 25 blank lines and any ACLL extension are added.
For 312 and 313 lines per field this gives 37 and 38 lines respectively.

Every `avdc_write_at_pointer()` or `avdc_write_at_cursor()` call in the
supplied library invokes this alignment routine. Successive character writes
are therefore intentionally throttled to roughly one character-row boundary
per character, with the longer vertical-blank interval once per field. This
does not mean the memory command waits for the bottom of the screen: after the
routine returns at line zero, a five-CCLK single-cell command normally updates
display RAM in the next horizontal blank. Scanout shows it later in the same
field if the target position has not yet been scanned, otherwise in the next
field.

The five-CCLK command time must not be divided directly into the complete safe
span. During active display, a single-cell command waits for horizontal blank.
The BIOS modes have 32 blank CCLK per scan line in 80-column mode and 58 in
132-column mode. An infinitely fast command source could therefore fit at most
`floor(32/5) = 6` or `floor(58/5) = 11` single-cell commands in each blank, or
60/110 commands in the ten safe scan lines. Those are AVDC service-capacity
limits, not achievable CPU burst counts.

For an arbitrary character plus attribute, the 4 MHz Z80 must observe READY
and perform three port writes (character latch, attribute latch, and command).
It cannot reliably complete that handshake and start another five-CCLK command
in the same horizontal blank. A tightly bounded cursor-increment burst thus
settles at approximately one completed character per scan line:

| Mode | Repeated CPU write cadence | Ten-line maximum | Conservative C burst |
| --- | ---: | ---: | ---: |
| 80 columns | 112 CCLK plus hold = 256 T-states = 64 µs/character | 10 characters | 9 characters |
| 132 columns | 190 CCLK plus hold = 256 T-states = 64 µs/character | 10 characters | 9 characters |

Ten is valid only for a cycle-counted sequence that starts immediately after
the falling `RESTRICT` edge, has the next command pending before each blank,
and performs no AVDC access after detecting completion in line 9. Nine leaves
one complete safe scan line for compiler, call, polling-phase, and interrupt
latency. Interrupts must be disabled or included in the bound. Code must use a
fresh access wait after the burst. The existing per-character convenience
functions do not form such a burst: each performs its own access wait, so they
write only one character per character-row access interval.

One access wait may cover more than one READY wait only when the whole sequence
has a proven upper bound inside that safe interval. The supplied
`avdc_write_addr_at_cursor()` intentionally does this for two five-CCLK
single-cell commands. An arbitrarily long READY poll is not safe: a block
command can cross many scan lines. This is why `avdc_wait_long_command()`
performs a fresh access wait before every status read.

Compatibility is regression-tested against the initialization and access
sequences in the real-Partner-validated
[`idp-games/src/common/avdc.c`](https://github.com/iskra-delta/idp-games/blob/master/src/common/avdc.c),
including both BIOS-derived init strings, both PIO clock/width values, the
high-to-low access wait, READY timing, and the two-byte row-table write.

### All initialization registers

The initialization pointer resets to IR0. Command `0x10 | n`, for `n=0..14`,
selects an IR; each data write then advances the pointer until it reaches IR14,
where it remains.

All count encodings below are decoded values, not raw bit-field values:

| IR | Bits | Meaning and exact decode |
| ---: | --- | --- |
| 0 | 7 | Enable per-row double height/width control. SSR1 upper bits 7:6 are copied into IR14 bits 7:6 when enabled. |
| 0 | 6:3 | Non-interlaced lines/character row = field + 1. In interlace this is lines/field/row; a full two-field character row has twice that many lines. Raw `1111` is undefined by the data sheet. |
| 0 | 2 | 0 selects VSYNC; 1 selects RS-170 composite sync with equalizing and serration pulses. |
| 0 | 1:0 | buffer mode: independent, transparent, shared, row buffer. |
| 1 | 7 | interlace enable. |
| 1 | 6:0 | equalizing constant `EC = field + 1` CCLK. Horizontal total is `2 * (EC + 2*HSYNC)`. |
| 2 | 7 | row-table addressing; a change takes effect at the next character row. |
| 2 | 6:3 | HSYNC width = `2 * (field + 1)` CCLK. |
| 2 | 2:0 | horizontal back porch: raw zero is not allowed; otherwise `4*field - 1` CCLK, giving 3, 7, 11, 15, 19, 23, or 27 CCLK. |
| 3 | 7:5 | vertical front porch = `4 * (field + 1)` scan lines. |
| 3 | 4:0 | vertical back porch = `2 * (field + 2)` scan lines. |
| 4 | 7 | character blink period: 0 = 64 fields, 1 = 128 fields, 50% duty. |
| 4 | 6:0 | active character rows = `field + 1`. |
| 5 | 7:0 | active characters/row = `field + 1`. |
| 6 | 7:4 | first cursor scan line. |
| 6 | 3:0 | last cursor scan line; first must be less than last. |
| 7 | 7:6 | VSYNC width map: `00`=3, `01`=1, `10`=5, `11`=7 scan lines. |
| 7 | 5 | cursor blink enable. |
| 7 | 4 | cursor period: 0 = 32 fields, 1 = 64 fields, 50% duty. |
| 7 | 3:0 | underline scan-line position. |
| 8, 9 | IR8 + IR9 bits 3:0 | display-buffer first address, 12-bit. |
| 9 | 7:4 | display-buffer last boundary. Decoded last address is `((field + 1)*1024)-1`. |
| 10, 11 | IR10 + IR11 bits 5:0 | display pointer address, 14-bit. |
| 11 | 6 | force line-address zero on the bottom partial row during scroll up. |
| 11 | 7 | force line-address zero on the top partial row during scroll down. |
| 12 | 7 | enable scroll start. |
| 12 | 6:0 | split register 1 / first scrolling row. |
| 13 | 7 | enable scroll end; valid scrolling requires IR12 bit 7 too. |
| 13 | 6:0 | split register 2 / last scrolling row. |
| 14 | 7:6 | double mode at split 1, or current row mode when IR0 bit 7 is set. |
| 14 | 5:4 | double mode at split 2 when IR0 bit 7 is clear. |
| 14 | 3:0 | literal scan-line scroll offset, 0 through 15; it is not count-minus-one encoded. |

Double mode encodings are `00` normal, `01` double-width, `10` double-width
and double-height top, and `11` double-width and double-height bottom. The
AVDC continues to fetch single-width character positions in every CCLK; in
double width the CMAC ignores the second character's data.

Horizontal timing is derived as:

```text
Htotal = 2 * (EC + 2*HSYNC)
Hfront = Htotal - active_characters - HSYNC - Hback
line_frequency = CCLK / Htotal
```

Vertical timing for a non-interlaced field is:

```text
Vactive = rows_per_screen * scanlines_per_field_row
Vtotal = Vactive + Vfront + VSYNC + Vback
field_frequency = line_frequency / Vtotal
```

The CMAC delays video/BLANK by three CCLK relative to AVDC sync. Therefore the
physical CMAC video front porch is three CCLK shorter, and its back porch three
CCLK longer, than the values at the AVDC pins.

### Monitor scanout and porch experiments

The emulator models the GDP-master wiring on sheets 8, 12 and 14 of
[the board drawings](../../vendor/Graficna_kartica.pdf). It assumes
SH11 selects GDPSYNC, SH5 selects AHSYNC and SH2 feeds separated vertical
sync to MASTER (the SCN2674 ACLL input). Actual jumper populations and
the [video stabilization modification](https://github.com/iskra-delta/PartnerGDP#video-output-stabilization-mod)
can differ. The emulator models the original clock gate.

1. The EF9367 emits composite sync and blanking. The memory path loads
   one 16-bit word per active CK and serializes it one CK later.
2. IC1 holds the text clock on the rising edge of AHSYNC until GDPSYNC.
   The vertical separator treats one R27 × CK50 interval (22 µs) as
   the switching delay. This approximation rejects ordinary horizontal
   pulses and bridges the serrations within broad sync.
3. A low ACLL at the end of the programmed front porch repeats its last
   line. When ACLL goes high the AVDC can begin vertical sync at the
   next line boundary. Increasing VFP can consume the extra wait, or
   miss an entire sync window. Removing AVDC HSYNC leaves EF video running.
4. Character data, attributes, cursor, glyphs and blanking pass through
   three clocked CMAC stages. The controller supplies the display address
   and glyph line for each character clock.

The monitor receives sync edges and timed video. It measures the line
period, detects half-line phase and weaves the most recent two interlaced
fields. Progressive lines are repeated. Its single 1080 × 624 aperture
starts 14.625 µs after horizontal sync assertion and nine lines after
vertical sync at the default settings. These adjustments apply to both planes.
A half pixel is one 48 MHz period. For locked text the first dot arrives
after `(HSYNC + HBP + 3) × dots_per_character` dot periods. Changing
the number of active rows or columns never recenters the picture.

| Source | First dot from horizontal sync in 24 MHz periods | Screen x | Screen y |
| --- | ---: | ---: | ---: |
| 80 columns | 351 | 0 | 26 |
| 132 columns | 368 | 17 | 26 |
| EF graphics in 625-line mode | 368 | 17 | 56 |

These are model predictions. Analog jitter, monitor lock limits, exact
propagation delays and PAL behavior have not been measured. Before any
clocks have run the debugger retains a centered memory preview. MCP
borderless captures use the first graphics word of the captured field.

**Devices → Monitor** adjusts the viewing area after the two-bit video
signals are combined and before phosphor persistence and CRT effects.
The internal raster retains 1536 dot periods per line, including the
overscan on both sides. The serial mouse applies the inverse adjustment
when mapping the pointer to graphics coordinates.

**View → SCN2674 AVDC** writes through the initialization port and
restores the guest's IR pointer after each edit. DCLK and cell width
change only the three high bits of PIO B. The displayed free-running
rates exclude clock gating and ACLL waits. Capture and restore affect
these clock settings and IR0–IR14 only. They do not rewind display RAM
or a memory command interrupted by a buffer mode change.

To test the porches, write `12h` to port `39h` to select IR2 and write
two bytes to port `38h`. Allow three AVDC fields for both monitor fields
to settle. The panel reports the AVDC settings before the CMAC delay.
Restore the original bytes using the same sequence.

| Mode | Original IR2, IR3 | Trial IR2, IR3 | Expected text displacement |
| --- | --- | --- | --- |
| 80 columns, row table | `8D 05` | `8E 23` | 54 pixels right, 8 pixels up |
| 80 columns, linear | `0D 05` | `0E 23` | 54 pixels right, 8 pixels up |
| 132 columns, row table | `BF 05` | `BE 23` | 32 pixels left, 8 pixels up |

### Screen starts, wraparound, row tables, splits, and scrolling

At the first scan line of a field, screen-start 1 is copied to the row-start
register and memory-address counter. The address increments once per active
character CCLK. Every subsequent scan line of that character row reloads the
same row-start address. At the end of the final scan line, the address after
the last active character becomes the next row's start.

When the address reaches the IR9 last boundary, the following address is the
IR8/IR9 first address. Data outside this overwrite/wrap range can still be
displayed via screen starts and splits.

Writing either half of screen-start 1 during active display does not tear the
current row. The new complete address is loaded at the next character-row
boundary. A write outside active display takes effect immediately. Software
must restore the field origin before the next field if it uses this mechanism
for a CPU-controlled split.

Screen-start 2 has two roles:

- With upper bit 6 set, it replaces the row start at split 1.
- With upper bit 7 set, it replaces the row start after split 2, or after the
  partial row when scrolling.
- In row-table mode, it points to the table instead.

A row-table entry is two bytes, low address then upper address. It is fetched
during the blank before a new row and advances screen-start 2 by two. When IR0
bit 7 is set, entry bits 15:14 also supply the row's double mode. The two fetch
CCLKs own the display bus and delay any competing AVDC memory command.

The standalone chip leaves SSR2 advancing until software reloads it.
For compatibility with Partner CP/M, the emulated board restores the
programmed table origin at the start of vertical blank. This is visible
on SSR2 reads. Software can still redirect the table during retrace or
before the next row fetch. This reload is a compatibility assumption.

With IR0 bit 7 clear, IR14 selects the double mode at each split. A
double-height top alternates with a bottom until the next split. The
CMAC discards odd character positions in double width. Split 2 changes
the double mode on its own row, while the SSR2 reload applies to the
following row.

With both IR12 bit 7 and IR13 bit 7 set, IR14 bits 3:0 offset the line address
inside the scrolling region. The first and last rows become complementary
partial rows so the total active scan-line count stays constant. IR11 bits 7
and 6 may force the corresponding partial row's line address to zero. The
incoming partial row consumes one table entry and receives the second
split interrupt. The fixed row below it uses the next entry.

### Interlace cases

IR1 bit 7 alternates even and odd fields and asserts the ODD output during the
odd field. The sync generator offsets odd-field VSYNC by half a horizontal
line and emits the pre-equalizing, serrated broad-sync, and post-equalizing
pulses selected by IR0 bit 2.

There are two character-generator connections:

- **Interlaced sync only:** LA0..LA3 supply the same ascending line numbers in
  both fields. The same character information is repeated, improving
  readability.
- **Interlaced sync and video:** ODD is used as the least-significant character
  line bit and LA0..LA2 provide the remaining bits. The emulator line address
  is `2*field_scan + odd`, interleaving even and odd glyph rows and doubling
  full-frame character density. Only the low four address bits reach
  the character generator.

The emulator represents the odd field with one additional whole raster-line
slot, equivalent over two fields to the two half-line porch additions. This
preserves the alternating half-line phase without requiring a half-CCLK
internal coordinate.

On the Partner, IC26 on sheet 11 of the [GDP drawings](../../vendor/Graficna_kartica.pdf)
latches DA4 through DA7 into CH0 through CH3. This selects sync-only
interlace. The Partner monitor model follows the reported increase in
character height on hardware. Each text scan occupies two lines of the
same field, starting at the active text origin. The most recent field
supplies the text, leaving alternate lines clear for the EF9367. The
monitor mixes each stroke with the graphics at its destination before
applying geometry. Rows extending past the aperture are clipped.

This is a display approximation. The SCN2674 still fetches the programmed
number of scans per field and advances its row table, splits and interrupts
at the original times. The height change applies to text, including cursor
and underline, and leaves AVDC bitmap video and EF9367 timing unchanged.
The relative phases and phosphor decay still need measurement on a CRT.

To test, select IR1 by writing `11h` to `39h`, then write `AFh` in the
standard 80-column mode or `BEh` in 132-column mode to `38h`. Restore
`2Fh` or `3Eh` respectively. In a custom mode change only bit 7 of the
value originally programmed. The standard 11 scans now occupy 22 field
lines. Compare the [12-line example](../../screenshots/132x24-12.png)
with [the same data in interlace](../../screenshots/132x24-12-interlace.png).
The 12-line row pitch doubles from 24 to 48 pixels on the 624-pixel
output. The fixed graphics ruler marks every 24 pixels.

### Buffer modes and bus ownership

IR0 bits 1 and 0 select the functions of CTRL1 through CTRL3. The chip
model exposes asserted signals as set bits, including active-low signals.
The timing model operates in whole character clocks. See figures 3–11
of the [SCN2674 specification](../../vendor/Signetics_1986_SCN2674_AVDC_pp134-165.pdf).

| IR0 bits | Mode | Memory access |
| --- | --- | --- |
| 00 | Independent | WDB and RDB strobe transfers between the interface latches and display RAM. BCE enables RAM. |
| 01 | Transparent | A pending PBREQ waits for blanking. Table fetches take priority. BEXT releases the address bus before BACK acknowledges access. |
| 10 | Shared | PBREQ blanks the rest of the line and starts the grant immediately. A late release can blank the next line too. |
| 11 | Row buffer | BREQ announces a row transfer. MBC controls DMA of character and attribute bytes on the first scan. Subsequent scans reuse those bytes. |

Master reset selects row buffer mode. The Partner ROM programs independent
mode to use the latches at `34h` and `35h`. The board has no CPU mapping
for direct shared display RAM or connection from BREQ to a CPU bus hold.
The generic chip tests supply PBREQ directly. The emulated row buffer
uses display RAM as its DMA source. Switching IR0 does not rewire the Z80.

The emulator accepts delayed memory commands in independent mode and
cursor increment in every mode. It ignores unsupported memory commands.
Bitmap graphics can be enabled in independent and transparent modes.

### AVDC command timing

Immediate command families do not set RDFLG busy:

| Command | Effect and boundary |
| --- | --- |
| `0x00` | master reset immediately; IR pointer returns to IR0 and display/cursor/graphics are disabled. |
| `0x10..0x1E` | select IR0..IR14 immediately. |
| `0x22`, `0x23` | disable/enable graphics; change is latched at the next character row. |
| `0x28`, `0x2C` | display off immediately; `0x2C` also floats the DADD bus. |
| `0x29` | display on at the next scan line. |
| `0x2D` | display on at the next field. |
| `0x30`, `0x31` | cursor off/on immediately. These controls may be combined with display/graphics controls. |
| `0x40 | mask` | reset selected interrupt/status event latches. |
| `0x60 | mask` | enable selected interrupt sources. |
| `0x80 | mask` | disable selected interrupt sources. |

Delayed memory commands operate in CCLK units:

| Command | Operation | Work once eligible |
| --- | --- | ---: |
| `0xA2` | write interface latches at pointer | 5 CCLK |
| `0xA4` | read interface latches at pointer | 5 CCLK |
| `0xA9` | increment cursor modulo 16 KiB | 3 CCLK, immediately, independent of blank |
| `0xAA` | write at cursor | 5 CCLK |
| `0xAB` | write at cursor, then increment | 5 CCLK |
| `0xAC` | read at cursor | 5 CCLK |
| `0xAD` | read at cursor, then increment | 5 CCLK |
| `0xBB` | fill cursor through pointer, inclusive | 2 blank CCLK per cell |
| `0xBD` | read cursor through pointer, inclusive | 2 blank CCLK per cell; final cell remains in the interface latches |

For a five-CCLK single-cell command:

- With display off or in vertical blank, execution begins immediately.
- In active display it waits for a horizontal blank with at least five CCLK
  remaining.
- If execution is suspended by active display, it resumes in the next blank.
- If the blank precedes a row-table row, the two row-table fetch clocks have
  priority and do not count toward the command.

Block commands execute as many cells as blank time permits, one cell every two
CCLK, pause during active display, and resume in a later horizontal or vertical
blank. Their range is inclusive. Cursor-to-pointer distance wraps modulo
16 KiB. A second delayed command issued before RDFLG returns to one is invalid;
the emulator retains the first command.

The convenience `scn2674_read()` and `scn2674_write()` calls perform no hidden
clock advancement. In the full Partner machine, time advances through the
regular 4 MHz machine tick, and CCLK is derived from the selected DCLK/divider.
This separation is intentional and prevents register polling itself from
inventing video time.

The SCN2674 data sheet also imposes programming setup windows:

| Parameter change | Latest specified time |
| --- | --- |
| cursor first/last line, underline | at least two CCLK before occurrence |
| double mode, lines-to-scroll | before the affected split row |
| blink rate | effective within one field |
| split 1/2 | before line zero of the desired row |
| rows/screen | during vertical blank only |
| vertical front porch | before its first line |
| vertical back porch | before the fourth line after VSYNC |
| screen-start 1, row-table enable | before horizontal blank of the prior row's last scan line |

Software should observe these windows. The emulator explicitly models the
row-boundary latches for screen-start 1, row-table mode, and graphics mode,
and the scan-line/field boundary for display enable. Other initialization
fields currently decode on write; tests should not rely on deliberately late,
out-of-spec writes being delayed exactly like physical propagation.

## Text Attributes

Each displayed character has an attribute byte, written through port `35h`
(Partner user manual, Appendix D):

| Bit | Monochrome / color |
| ---: | --- |
| 0 | blink |
| 1 | underline |
| 2 | special character (user-defined, see below) |
| 3 | protect |
| 4 | highlight / red foreground |
| 5 | reverse video / green background |
| 6 | general purpose 2 / blue background |
| 7 | general purpose 1 / red background |

Port `32h` bit 2 selects monochrome or color; the BIOS uses monochrome. There
only four upper nibbles are usable on the real machine. With any other the whole
screen glitches (IDP-110).

| Attribute | Text | Background |
| --- | --- | --- |
| `0xh` | regular green | black |
| `1xh` | light green | black |
| `2xh` | black | dark green |
| `3xh` | black | regular green |

These are the SCB2675's four monochrome intensities (datasheet, table 1): black,
gray, white and highlight. The cursor has no color of its own: it swaps the text
and background colors of the character it is on (datasheet, pin CURSOR).

GDP pixels are regular green, like regular text. Where a lit GDP pixel lies under
a character, the colors combine as follows (IDP-115):

| Attribute | Background over graphics | Text over graphics |
| --- | --- | --- |
| `0xh` | black turns regular green | stays regular green |
| `1xh` | black turns regular green | stays light green |
| `2xh` | dark green turns light green | black turns regular green |
| `3xh` | stays regular green | black turns regular green |

With the intensities as two-bit levels (black 0, dark green 1, regular green 2,
light green 3) this is one rule: a lit GDP pixel adds level 2 with a logical OR.
The boot clock shows it: "Iskra Delta" is GDP text over AVDC spaces with
attribute `20h`, light green letters in a dark green box. Matej Horvat's notes
describe the same on a real Partner. The emulator applies
the same rule to blinking text, the cursor and the reverse screen, which have
not been checked on the real machine.

While a displayed character, spaces included, has an attribute of `40h` or more
in monochrome mode, the emulator draws black as dark red and otherwise ignores
the two top bits. This is a warning, not a model of the glitch. The table is for the
normal screen; with the reverse screen (port `32h` bit 4) the emulator's colors
have not been checked against the real machine.

## Character Generator, UDG RAM, and Dot Stretch

The AVDC produces character addresses and line addresses; the SCB2675 CMAC
serializes the glyph dots and applies attributes. The Partner board places a
fixed character ROM and a 2 KiB 6116 user character RAM between them.

Attribute-data bit 2 (`ATTD2`) selects character RAM. It provides 128 user
characters with 16 stored scan-line bytes each:

```text
UDG_address = 0x2000 + ((character & 0x7f) * 16) + line_0_to_15
```

UDG dots differ from ROM dots. Measured on a real Partner (team Slack,
`idp-udg-spec`; details and examples in [`AVDC-UDG.md`](AVDC-UDG.md)):

- UDG bytes are mirrored: RAM bit 0 is the leftmost dot and bit 7 the
  rightmost, while ROM bytes show bit 7 leftmost.
- Every lit UDG dot is stretched one dot to the right (`reverse(x | x << 1)`
  for the first eight dots), and this cannot be turned off. It is most likely
  the same dot stretch as PIO B bit 0, which the firmware always sets for 80
  columns; the emulator applies it to UDG cells regardless of that bit and
  never stretches a UDG twice.
- With a nine-dot divider the ninth UDG column repeats bit 0, the leftmost
  dot.

Do not apply the mirroring or the forced stretch to fixed character-ROM
data; ROM characters are stretched only while PIO B bit 0 is set. Whether the
UDG stretch carries into the next cell is unknown (the emulator keeps it
inside the cell).

A ROM character has eight dots. With a nine- or ten-dot divider (normally 80
columns) the remaining columns are blank, as observed on the real machine;
with dot stretch on, the eighth dot extends into the ninth column only. An
earlier reading of schematic sheet 10/14 had the CMAC D8 input tied to D7, so
that the ninth column would repeat the eighth; with dot stretch that made the
last column look three dots wide, which the real machine does not show.

The 80-column mode's 720 serialized dots occupy 1080 periods of the
common 24 MHz framebuffer raster. The 132-column mode uses 1056 periods.
See the monitor timing section for positions. Because the 16 MHz to
24 MHz conversion has a fractional ratio, the
renderer preserves each dot's pixel coverage instead of rounding each edge to
an integer. Otherwise identical isolated dots alternate between one and two
full framebuffer pixels according to horizontal phase (most visibly at the
single-dot apex of the built-in `A`). Adjacent dots accumulate at their shared
destination pixel, preserving both uniform intensity and the total 1080-pixel
active width.

See [`AVDC-UDG.md`](AVDC-UDG.md) for the complete programming sequence and a
runnable Z80 CP/M example.

PIO B bit 0 (port 32h, "dot stretch" in the user manual, Appendix D) drives
CMAC `DOTS`. It applies to every scan line until the bit changes. Attribute
bit 3 is "protect" and does not affect the display (an earlier schematic
reading had it driving `DOTS`).

Dot stretch appends one extra on-dot after each individual dot or contiguous
run. It does not double every set pixel and it does not change CCLK or the
number of displayed character positions. It is distinct from:

- `C1:C0`, which sets the number of dot periods per character and CCLK;
- `DOTM/ADOTM`, which divides dot shifting for dot-width modulation;
- double width, which causes the CMAC to ignore the following character fetch.

The CMAC shift register runs continuously, so a dot lit in the last column of
a cell extends into the first dot period of the next cell.

## Regression Coverage

- `test_ef9367`: vector endpoints/directions, four line styles, phase-aware
  BUSY timing, long clear timing, XOR with pen and eraser, blocks, banks, and
  board inputs.
- `test_scn2674`: all IR decodes, screen starts, buffer wrap, automatic
  splits, scrolling, delayed commands, active-display blank waits, row-table
  bus slots, raster sync, CMAC divider ratios, interlace, and interface latches.
- `test_partner_gdp_memacc`: exact 80/132-column `idp-games` init strings,
  DADD13/LL restriction-latch timing, repeated READY inside one safe access
  span, PIO programming, 16/24 MHz and character-width controls and the
  resulting 50 Hz class field, UDG wiring, PIO B bit 0 dot stretch (and attribute
  bit 3 having no effect), the 1080-pixel raster, page selection, XOR, and
  scroll interaction. Clocked screen tests cover porch movement in both
  modes, two custom 90-column timings, a mid-field bank and timing change,
  composite sync, edge clipping, blanking and independent graphics.
  They also check alternating text fields with both EF heights, row DMA
  during a memory change, both automatic splits, double-height character
  halves and a scrolled row table with a fixed footer.

When changing timing, test both raw chip-clock counts and their board-level
conversion. A visually plausible screenshot is not sufficient evidence that
READY/RDFLG, split, or blanking timing is correct.
