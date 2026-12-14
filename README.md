![status.badge] [![language.badge]][language.url] [![standard.badge]][standard.url]

# Iskra Delta Partner Emulator

Welcome to the **Iskra Delta Partner Emulator** — a faithful, low-level recreation of the original 1980s _Iskra Delta Partner_ microcomputer.

The _Iskra Delta Partner_ was a modular Z80A-based system, developed in Slovenia (then Yugoslavia) in 1983. It featured up to 64KB of directly addressable RAM, plus a banked memory architecture with additional RAM pages and a small 2KB system EPROM. The system supported both text-only and graphical display models, optional real-time clock, and up to two floppy drives and a 10MB hard disk.

In graphical configurations (`G` models), it combined the **Signetics SCN2674 AVDC** for text mode with the **Thomson EF9367 GDP** for high-resolution raster graphics (1024×512). Both display processors had dedicated video RAM and worked together to present a unified screen.

![Iskra Delta Partner](docs/img/photos/partner.jpg)

For deep technical details, check out:

- [Iskra Delta Partner: The Complete Reference](docs/books/PARTNER-COMPLETE-REFERENCE.md)
- [IDP-DEV: The Iskra Delta Partner Development Repository](http://github.com/tstih/idp-dev)

The emulator builds and ships natively for Ubuntu Linux, macOS (Apple Silicon
and Intel), and 64-bit Windows.

---

## What Makes This Emulator Unique?

This emulator is **hardware-level** and **cycle-stepped** — we simulate the behavior of each chip (Z80, SIO, AVDC, GDP, 8272, etc.) down to the signal level. No shortcuts like intercepting BDOS/BIOS calls are used. All hardware timing, boot process, device initialization, and I/O occur just as on the original Partner.

It’s also a **second-generation emulator**: rather than relying solely on periodic interrupts or software timers, it carefully models the actual chip-level interactions and timing behavior.

---

## Installing and Using

Tagged releases provide a native Ubuntu `.deb`, macOS `.pkg`, and Windows
Setup `.exe`, plus a portable archive for each platform. Third-party runtime
libraries are linked statically where supported; the remaining non-system
libraries are carried inside the package.

## Clone

```bash
git clone https://github.com/tstih/idp-emu.git
```

## Prerequisites

The emulator compiles natively (no Docker) and needs:

- CMake 3.21 or newer and a C++23 compiler (GCC or Clang)
- Git, used to fetch the source packages and to derive the version
- Python 3
- SDL2, libpng, OpenGL, and libcurl development packages
- `patchelf` on Linux, used by `cmake --install` to make the bundled
  libraries relocatable (CMake checks for it at configure time)
- Network access on the first configure, to download the source packages
  (see below)

On Ubuntu:

```bash
sudo apt install build-essential cmake git python3 pkg-config \
  libsdl2-dev libpng-dev libgl-dev libcurl4-openssl-dev patchelf
```

Optional: `ninja-build` for faster builds, and `gdb` for debugging from
VS Code (`F5`).

### Source packages

Dear ImGui, nlohmann/json, stb, udap, squid-server, and libsquid are not
committed.
Every CMake configure (`make`, VS Code `F5`, or raw `cmake`) manages them in
`third_party/<name>`:

- a missing package is cloned at the newest revision of its branch
- an existing package is updated to the newest revision when the remote is
  reachable
- when the remote is not reachable, the cached copy is used, so once fetched
  the emulator builds offline

All build directories share the same copies, and deleting a build directory
keeps them. Useful CMake options:

| Option | Default | Purpose |
|---|---|---|
| `IDP_UPDATE_PACKAGES` | `ON` | `OFF` builds with the cached copies without checking for updates |
| `IDP_IMGUI_REF` | `docking` | Dear ImGui branch, tag, or commit |
| `IDP_JSON_REF` | `develop` | nlohmann/json branch, tag, or commit |
| `IDP_STB_REF` | `master` | stb branch, tag, or commit |
| `IDP_UDAP_REF` | `main` | udap branch, tag, or commit |
| `IDP_RETROVAULT_REF` | `main` | squid-server branch, tag, or commit |
| `IDP_LIBSQUID_REF` | `main` | libsquid branch, tag, or commit |
| `IDP_PACKAGES_DIR` | `third_party` | Where the packages are kept |

For example, `cmake -S . -B build -DIDP_IMGUI_REF=v1.93.1-docking` pins
Dear ImGui to a release. A package directory without `.git` (an unpacked
archive, for example) is used as it is and never updated.

On macOS and Windows, the release workflow gets the libraries through vcpkg
using the [`scripts/cmake/vcpkg.json`](scripts/cmake/vcpkg.json) manifest. See
[Packaging and releases](docs/PACKAGING.md).

## Compile

```bash
make
```

Equivalent raw CMake commands:

```bash
cmake -S . -B tests/dump/build
cmake --build tests/dump/build
cmake --install tests/dump/build --prefix "$PWD/bin"
```

## Clean

```bash
make clean
```

## Run

See the [complete command-line reference](docs/COMMAND-LINE.md) for every
option, alias, accepted value, default, escape sequence, and additional example.

Run Partner P (CRT) with floppy:

```bash
./bin/bin/idp-emu --model crt --rom assets/roms/partner_crt.rom --disk assets/disks/fdd-partner-p.img
```

Run Partner P (CRT) with the bootable system HDD:

```bash
./bin/bin/idp-emu --model crt --system-crt-hdd
```

Run Partner G (GDP) with HDD:

```bash
./bin/bin/idp-emu --model gdp --rom assets/roms/partner_gdp.rom --hdd assets/disks/hdd-partner-g.img
```

Run Partner G (GDP) with empty HDD:

```bash
./bin/bin/idp-emu --model gdp --rom assets/roms/partner_gdp.rom --hdd assets/disks/hdd-partner-g-empty.img
```

Run Partner G (GDP) with the basic user-area-0 CP/M system disk:

```bash
./bin/bin/idp-emu --model gdp --rom assets/roms/partner_gdp.rom --hdd assets/disks/hdd-partner-g-system.img
```

### Invisible MCP mode

`idp-mcp` runs the same chip-level machine without opening a window and exposes
it as a stateful Model Context Protocol server over stdin/stdout. It defaults
to the CRT model and its bundled ROM:

```bash
./bin/bin/idp-mcp
```

Start a GDP machine with a hard disk:

```bash
./bin/bin/idp-mcp --model gdp --hdd assets/disks/hdd-partner-g-system.img
```

The server mirrors the applicable `zx-spectrum-mcp` workflow: loading, bounded
run/run-until/step control, signal breakpoints, complete registers, memory and
I/O bus access, timed keyboard input, PNG screens/screenshots, text/ASCII screen
inspection, and YUV4MPEG2 recording. `measure_cycles` reports exact elapsed
4 MHz chip clocks (Z80 T-states) for an instruction or routine. Partner media
mounting remains available; cassette control is intentionally absent because
there is no cassette chip in the Partner.
It writes JSON-RPC only to stdout; diagnostics and media-load messages go to
stderr, so it can be launched directly by an MCP client. For example:

```toml
[mcp_servers.iskra_partner]
command = "/absolute/path/to/idp-emu/bin/bin/idp-mcp"
args = ["--model", "gdp", "--hdd", "/absolute/path/to/hdd.img"]
```

See the [command-line reference](docs/COMMAND-LINE.md#invisible-mcp-server)
for startup options and the complete tool list.

In VS Code, `.vscode/launch.json` provides two `F5` launch configurations. `Partner GDP` boots the original Partner GDP ROM from `assets/roms/partner_gdp.rom` with the basic CP/M hard-disk image from `assets/disks/hdd-partner-g-system.img` and keeps its CMOS settings in `partner_cmos.bin`. The disk contains the standard CP/M Plus file and system maintenance commands (`DIR`, `PIP`, `RENAME`, `ERASE`, `TYPE`, `SHOW`, `SET`, `SETDEF`, `DATE`, `DEVICE`, and their supporting utilities) plus `PAKET.COM` in user area 0. It contains no `PROFILE.SUB`, languages, office applications, demos, or user data. `Partner CRT` boots the original Partner CRT ROM from `assets/roms/partner_crt.rom` with the Partner P system hard disk `assets/disks/hdd-partner-p-system.img`; it keeps its own CMOS settings (VT52 terminal, 80 columns) in `build/partner_crt_cmos.bin`, which `make clean` resets.

### Type commands after startup

Use `--commands` to type through the emulated keyboard after the GUI opens and
a stable CP/M drive prompt is visible. Both literal newlines and `\n`
escapes are converted to the Enter key:

```bash
./bin/bin/idp-emu --model crt --commands 'b:\ntest\n'
```

The default delay is 1000 ms before the first key and 350 ms between keys. Slow
boots can be given more time, and `--commands` can be repeated:

```bash
./bin/bin/idp-emu --commands 'b:\n' --commands 'test\n' \
  --type-delay 3000 --type-interval 350
```

Supported escapes are `\n`/`\r` (Enter), `\t` (Tab), `\b` (Backspace), `\e`
(Escape), `\\`, and `\xNN` for an exact byte.

### Screenshots

Press **Print Screen**, **Ctrl+Shift+S**, or choose **Save Screenshot...** in
the menu. The picture is taken at that moment, before you choose a file name,
so it shows the screen exactly as it was even though the emulated Partner keeps
running while the save dialog is open. It is the displayed picture, with the
monitor effects, saved as PNG. The dialog suggests a time-stamped name in a
`screenshots` folder in the folder the emulator was started from; Cancel
discards the picture.

### Monitor colours and effects

Under **Devices → Monitor**, choose green, orange or black and white in
either **Flat** or **CRT** mode. All three CRT colours use the same
Cool Retro Term-inspired effect. **LCD (Flat)** uses dark ink on a light
background. All flat modes bypass the CRT shader and persistence.
Brightness and contrast work in every mode.

### Partner G monitor and video timing

Open **Devices → Monitor** to move or resize the combined text and graphics
picture. Reduce **Horizontal size** to reveal overscan. **Reset geometry**
returns the picture to its original position and size while keeping your
phosphor and brightness settings. Save the geometry with the machine
configuration.

Open **View → SCN2674 AVDC** to experiment with text timing independently.
Choose **Capture settings**, enter a hex byte in IR00–IR14 and press **Enter**,
or use the **−** and **+** buttons. Hover over a byte for its meaning and
captured value. If paused, resume to see the next fields.

For a quick test in 132-column row-table mode, change IR02 from `BF` to
`BE`. Text moves 32 pixels left while the graphics stay in place. Choose
**Restore** to reapply the captured registers, dot clock and cell width.
These are live hardware edits. Guest software can overwrite them, and
changing the column count does not rearrange the guest's text memory.
See [porch experiments](docs/notes/patterns/GDP-AVDC-CMAC-TIMING.md#monitor-scanout-and-porch-experiments)
or browse the [AVDC and GDP test screens](docs/screenshots/README.md) with
register settings and an offline comparison viewer.

### Dark red screen background

On the Partner G, a dark red background instead of black means that the running
program displays characters with invalid text attributes. Only attributes with
an upper hex digit of 0 to 3 are usable; any other makes the whole screen glitch
on the real machine, although everything else looks fine in the emulator. The
background turns black again when no displayed character, including spaces, has
such an attribute. See
[Text attributes](docs/notes/patterns/GDP-AVDC-CMAC-TIMING.md#text-attributes).

### Covox audio and recordings

The emulator can attach a real-time 8-bit Covox DAC to either free port of the
main PIO (`D0h`–`D3h`). Port `1` is A and port `2` is B:

```bash
./bin/bin/idp-emu --model gdp --hdd disks/music.img \
  --covox-port 1 --commands 'player 1\n'
```

This does not use the GDP board's separate PIO at `30h`–`33h`. You can also
attach or detach the DAC in **Devices → PIO Devices**. When a Covox is attached
at the start of a screen recording, its 44.1 kHz mono output is included in the
AVI with the recorded image.

### Keyboard line rate

The keyboard is connected by an asynchronous 300-baud serial line, as on the
real machine (Partner user manual, Appendix A). Each byte to or from the
keyboard takes 33.3 ms, so the beeps the boot sends to the keyboard play at the
real pace, and typed or pasted keys reach the computer at about 30 characters
per second. The other serial channels and the CRT model's terminal line run at
9600 baud.

The GDP keyboard repeats a held key by itself, as on the real machine: after
0.5 s the key is sent again 20 times a second (80 characters in 4 seconds)
until it is released (user manual, section 10.3.4, and a measurement on a real
Partner). Every key repeats at the same rate, except RETURN, ESC and SET UP,
which never repeat; pressing another key stops the repeat of the previous one.
The host's keyboard repeat delay and rate are ignored. Auto repeat can be
switched off in the Partner's SET UP (and in the CMOS settings).

### Original Partner floppy compatibility

The original GDP ROM/CP/M software matrix mounts each known sibling-project
floppy as drive `B:`, launches every program, and saves a framebuffer plus a
machine-readable and Markdown report:

The matrix uses the `idp-gdp-probe` developer program, so configure the
`build/` directory with probes enabled once, and keep the sibling software
projects (`aids`, `idp-games`, `idp-pong`, `idp-quill`, `lunatik`,
`sah-partner`, `ura`) next to this repository:

```bash
cmake -S . -B build -DIDP_BUILD_PROBES=ON
python3 scripts/test/run_partner_software_matrix.py \
  --output /tmp/idp-partner-software-matrix
```

The two `*-xcc-final.img` source artifacts are empty CP/M images. Their
companion COM binaries can still be checked from temporary populated copies
(the source images are left untouched):

```bash
python3 scripts/test/run_partner_software_matrix.py \
  --output /tmp/idp-partner-software-matrix-xcc \
  --test-xcc-binaries
```

# Portable release layout

The generated `bin/` directory is a complete copyable runtime tree:

```text
bin/
  partner_cmos.bin  initial Partner CMOS image
  bin/       idp-emu, idp-mcp, partnerp, and partnerg (Unix platforms)
  shared/    bundled dynamic libraries, when static linking is unavailable
  assets/    application icons, UI fonts, and other runtime data
    roms/    CRT and GDP firmware
    disks/   only the Partner P and Partner G system HDD images
  docs/      command-line help and release manifest
```

Default disks are copied into the platform's per-user application-data
directory before the emulator writes them. Installed seed images therefore
remain reusable. See [Packaging and releases](docs/PACKAGING.md) for build,
installer, architecture, and tagging details.

Installed Linux and macOS packages provide two convenient commands:
`partnerp` boots the CRT/P model from a writable copy of its system hard disk,
while `partnerg` boots the GDP/G model from its system hard disk. Neither
profile attaches a floppy. Windows provides `partnerp.bat` and `partnerg.bat`
with the same behavior. The installer creates matching Start Menu shortcuts,
with an optional matching pair on the desktop.

Both Partner profiles attach the built-in Retro Vault Squid service to SIO
port 2 (SIO1B) by default on Linux, macOS, and Windows. `PAKET.COM` is included
on both model-specific system hard disks. At the CP/M
prompt, running `PAKET` therefore lists the current Partner software catalog
without an external server, proxy, serial bridge, or helper process. In
**Devices**, the same internal service can be moved to either of the other free
SIO channels; the TCP Bridge remains available as a separate attachment type.
The bundled client detects the Partner display board at runtime and uses only
plain text through the standard CP/M console on both models. It does not clear
the screen, change text attributes, draw decorative rules, or animate a
progress line. Catalog and search results use a compact aligned ID/name table.

The Windows package keeps `partner.exe`, `idp-mcp.exe`, and both batch runners
together in the application folder under Program Files. Third-party libraries
are statically linked; Windows system DLLs are loaded from the target operating
system and are never copied into the application folder. The CMOS seed is
copied from that folder into the user's application-data directory on first
launch.

## Acknowledgments

This emulator wouldn't exist without the inspiration and deep technical insight provided by the amazing [floooh/chips](https://github.com/floooh/chips) project. Huge thanks to @floooh for making such a clean and educational codebase available. Much of the structure, ideas, and even some of the wording were directly influenced by studying `chips` — thank you!

[language.url]: https://isocpp.org/
[language.badge]: https://img.shields.io/badge/language-C++-blue.svg
[standard.url]: https://en.wikipedia.org/wiki/C%2B%2B#Standardization
[standard.badge]: https://img.shields.io/badge/C%2B%2B-20-blue.svg
[status.badge]: https://img.shields.io/badge/status-unstable-red.svg
