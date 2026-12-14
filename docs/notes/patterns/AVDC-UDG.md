# Partner GDP User-Defined Characters

This note describes how a Z80 program defines and displays a user-defined
character (UDG) on the Partner GDP text display. It applies to the SCN2674
AVDC/SCB2675 character path, not to EF9367 graphics pixels.

The display must already be initialized and running. That is true after a
normal GDP CP/M boot. The example below is a complete CP/M `.COM` program: it
defines character code `21h`, writes it at the current AVDC cursor position,
and returns to CP/M.

## Memory layout

The Partner has a 2 KiB writable 6116 character RAM with 128 glyph slots and
16 bytes per glyph. Its AVDC address is:

```text
address = 2000h + ((character_code & 7fh) * 16) + scan_line
```

For code `21h`, the 16 bytes therefore occupy `2210h..221fh`. Define all 16
bytes even when the active display mode shows fewer than 16 scan lines.

The character byte in display memory selects the slot. Attribute bit 2
(`04h`) selects writable character RAM instead of the fixed character ROM:

```text
display character = 21h
display attribute = 04h
```

The RAM address `1000h` is not the UDG base. The Partner-tested `idp-games`
AVDC implementation uses `8 * 1024 + character * 16`, which is `2000h`.

## Bit order and dot stretch

The UDG dot rules below were measured on a real Partner and recorded in the
team Slack (channel `idp-udg-spec`, 2021-10-26, with the bit tests of
2021-10-19). They differ from the fixed character ROM in three ways:

1. The byte is mirrored. Bit 0 is the leftmost dot and bit 7 the rightmost
   (the character ROM shows bit 7 leftmost).
2. Every lit dot is stretched one dot to the right, and this cannot be turned
   off. The first eight dots are therefore `reverse(x | x << 1)`. This is
   most likely the screen-wide dot stretch of port 32h bit 0 (user manual,
   Appendix D), which the firmware always sets for 80 columns; on a UDG it
   applies whatever that bit says, and only once.
3. In nine-dot mode (normally 80 columns) the ninth column repeats the first,
   leftmost dot (bit 0). Eight-dot cells omit that repeat at both 80 and
   132 columns.

```text
data 00010001 (11h), eight dots:  11001100
data 00010001 (11h), nine dots:   110011001

nine-dot rows measured for data 1 to 5:
  01h  110000001
  02h  011000000
  03h  111000001
  04h  001100000
  05h  111100001
```

The stretch never discards a bit: each set bit lights its own dot and the dot
to its right, so adjacent set bits make longer runs (`03h` lights three dots).
Every lit run is therefore at least two dots wide, while a gap can be a single
dot (bits 0 and 3, `09h`, show as `11011000`).

In practice a UDG cell has four independent two-dot pixels across, on bits 0,
2, 4 and 6. The Partner-tested `idp-games` Frogger (`src/frogger/frogger.c`)
draws this way: art pixel `k` of a cell is bit `2k`, and its glyph bytes
reproduce the source art in `src/frogger/gfx` only with bit 0 leftmost. Its
first truck tile, for example, has the art rows `..XX`, `..X.` and `.XXX` and
the bytes `50h`, `10h` and `54h`. If you draw glyphs MSB-first, as for most
other systems, reverse the bits of every byte before writing it.

Not yet known: whether the stretch of the last dot in a UDG cell carries into
the first dot of the next cell. The emulator keeps the UDG stretch inside the
cell. The board-level cause of the mirroring and the bit-0 repeat is not
established either.

Attribute bit 3 (`08h`) is not another UDG-select bit. The user manual
(Appendix D) calls it "protect"; it does not affect the display. Dot stretch
for ROM characters is port 32h bit 0. (An earlier note had attribute bit 3
driving the CMAC `DOTS` input; the manual supersedes it.)

## Text-mode test screens

Open the [comparison viewer](../../screenshots/index.html#udg-80-off)
locally and choose **Compare**. The two captures in each pair use the same
screen and glyph memory.

| Text mode | PIO B bit 0 clear | PIO B bit 0 set | UDG byte 11h |
| --- | --- | --- | --- |
| 80 columns, 9 dots | [64h](../../screenshots/udg-80-off.png) | [65h](../../screenshots/udg-80-on.png) | `110011001` |
| 80 columns, 8 dots | [44h](../../screenshots/udg-80-8dot-off.png) | [45h](../../screenshots/udg-80-8dot-on.png) | `11001100` |
| 132 columns, 8 dots | [C4h](../../screenshots/udg-132-off.png) | [C5h](../../screenshots/udg-132-on.png) | `11001100` |

In the standard 80-column setup, clear bit 5 of PIO B (port 32h) to go
from 65h to 45h. This keeps the 16 MHz clock and dot stretch enabled.
The arrow's 49h scan changes from `110110111` to `11011011`, restoring
symmetry without editing the glyph.

With [the original timing](../../screenshots/udg-80-8dot.png), the emulator
clips 39 pixels on the left. To reproduce the eight-dot examples in the
table, open **View → SCN2674 AVDC**, capture settings, select **8 dots**
and change IR01 from 2Fh to 33h and IR02 from 8Dh to 8Fh. The extra back
porch moves the text 96 pixels right. The longer line period preserves the
front porch. All 80 columns fit from x = 57 through x = 1016.

The ROM alphabet widens when bit 0 is set. The eight UDG patterns, the
icons with different attributes and the wave tiles should stay identical.
The bright strip uses codes A1h–A8h to select the same slots as 21h–28h.

The [filled](../../screenshots/udg-solid.png) and
[outlined](../../screenshots/udg-outline.png) meters demonstrate a live
glyph change. Codes 7Fh and FFh share the last slot. Writing 41h in place
of 55h at 27F1h–27F7h changes every tile using that slot without rewriting
the screen cells.

## Ports and commands

| Port | Direction | Purpose |
| --- | --- | --- |
| `34h` | write | character/data latch |
| `35h` | write | attribute latch |
| `36h` bits 7/4 | read | active-low GDP pixel latch / Partner AVDC `RESTRICT` timing |
| `38h` | write | selected AVDC register data |
| `39h` bit 5 | read | AVDC ready (`RDFLG`) |
| `39h` | write | AVDC command |
| `3ch`, `3dh` | write | cursor address, low then high |

The commands used here are:

| Command | Meaning |
| --- | --- |
| `1ah` | select the display-pointer registers for two writes to port `38h` |
| `a2h` | write the character and attribute latches at the display pointer |
| `aah` | write the latches at the cursor without incrementing it |

Do not write AVDC display memory whenever it happens to be ready. First wait
for port `36h` bit 4 to become one and then zero. This returns at the start of
the board's safe access interval. Also wait for port `39h` bit 5 before issuing
the next memory operation.

Port `36h` is direction-sensitive on the Partner GDP board: reading gets the
GDP pixel latch on D7 and `RESTRICT` on D4, while writing controls the GDP
scroll latch. AVDC code must mask D4 as the example does.

## Complete Z80 CP/M example

This source uses the ASxxxx Z80 syntax shipped with SDCC. It needs no runtime
library and makes no BIOS-specific calls. CP/M starts it at `0100h` with a
valid stack. The final jump to address zero performs the normal CP/M warm
boot.

```asm
        .module udg_demo
        .area   UDGDEMO (ABS)

AVDC_CHR       .equ    0x34
AVDC_ATTR      .equ    0x35
AVDC_ACCESS    .equ    0x36
AVDC_INIT      .equ    0x38
AVDC_CMD       .equ    0x39

AVDC_READY     .equ    0x20
ACCESS_FLAG    .equ    0x10
SET_POINTER    .equ    0x1A
WRITE_POINTER  .equ    0xA2
WRITE_CURSOR   .equ    0xAA

UDG_SELECT     .equ    0x04
UDG_CODE       .equ    0x21
UDG_BASE       .equ    0x2000
UDG_ADDRESS    .equ    UDG_BASE + UDG_CODE * 16

        .org    0x0100

start:
        ld      hl,#UDG_ADDRESS
        ld      de,#glyph
        ld      b,#16

define_glyph:
        ld      a,(de)
        call    write_at_pointer
        inc     de
        inc     hl
        djnz    define_glyph

        ; Put code 21h with the UDG attribute at the current cursor.
        call    wait_access
        call    wait_ready
        ld      a,#UDG_CODE
        out     (AVDC_CHR),a
        ld      a,#UDG_SELECT
        out     (AVDC_ATTR),a
        ld      a,#WRITE_CURSOR
        out     (AVDC_CMD),a
        call    wait_ready

        jp      0x0000

; Write A to AVDC memory address HL without changing HL, DE, or BC.
write_at_pointer:
        push    bc
        ld      c,a
        call    wait_access
        call    wait_ready

        ld      a,#SET_POINTER
        out     (AVDC_CMD),a
        ld      a,l
        out     (AVDC_INIT),a
        ld      a,h
        and     #0x3F
        out     (AVDC_INIT),a

        ld      a,c
        out     (AVDC_CHR),a
        xor     a
        out     (AVDC_ATTR),a
        ld      a,#WRITE_POINTER
        out     (AVDC_CMD),a
        call    wait_ready
        pop     bc
        ret

; Wait for a complete restricted interval: high, then low.
wait_access:
wait_access_high:
        in      a,(AVDC_ACCESS)
        and     #ACCESS_FLAG
        jr      z,wait_access_high
wait_access_low:
        in      a,(AVDC_ACCESS)
        and     #ACCESS_FLAG
        jr      nz,wait_access_low
        ret

wait_ready:
        in      a,(AVDC_CMD)
        and     #AVDC_READY
        jr      z,wait_ready
        ret

; Eight visible rows followed by eight blank rows. Every row is symmetric,
; so the face looks the same whichever end of the byte is drawn first.
glyph:
        .db     0x3C,0x42,0xA5,0x81
        .db     0xA5,0x99,0x42,0x3C
        .db     0x00,0x00,0x00,0x00
        .db     0x00,0x00,0x00,0x00
```

Save it as `udg-demo.asm`, then build it with the SDCC tools:

```sh
sdasz80 -plosgff udg-demo.rel udg-demo.asm
sdldz80 -n -i udg-demo udg-demo.rel
makebin -p -s 65536 -o 256 udg-demo.ihx udg-demo.com
```

The resulting `udg-demo.com` is 111 bytes with the SDCC 4.2 ASxxxx tools. Put
it on a Partner CP/M disk using the usual transfer workflow, boot the GDP
machine, and run `UDG-DEMO`. A small face appears at the current text cursor.

The `wait_access` loop requires an active AVDC raster. Do not run this example
before the firmware has initialized and enabled the GDP text display.

## Common failures

- A normal ROM character appears: the display-cell attribute is missing bit 2.
- The wrong glyph or no glyph appears: the data was written at `1000h` or the
  character-code factor of 16 was omitted.
- The glyph appears mirrored left to right: the source rows were prepared
  MSB-first. On the Partner, UDG bit 0 is the leftmost dot.
- Lines look thicker than designed, or single dots appear as pairs: every lit
  UDG dot is stretched one dot to the right. Draw on bits 0, 2, 4 and 6.
- Only part of the character is stable after a mode change: fewer than all 16
  row bytes were initialized.
- The program hangs in `wait_access`: the AVDC display is not running.
- Intermittent display-memory corruption: the `RESTRICT` high-to-low wait or
  the AVDC ready check was skipped.

## References

- [Partner GDP schematic](<../../vendor/IDC-Partner GDP_nacrt.pdf>) — 6116
  character RAM and SCB2675 data-path wiring.
- [SCN2674/SCB2675 source index](../../vendor/README.md) — local controller
  and CMAC data sheets.
- [`idp-games` AVDC implementation](https://github.com/iskra-delta/idp-games/blob/master/src/common/avdc.c) — Partner-tested UDG base and write sequence.
- [`GDP-AVDC-CMAC-TIMING.md`](GDP-AVDC-CMAC-TIMING.md) — full display timing,
  access-window, and attribute behavior.
