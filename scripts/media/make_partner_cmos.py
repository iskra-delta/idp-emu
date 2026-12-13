#!/usr/bin/env python3
"""Generate the packaged Partner CMOS seed.

The eight bytes are the MM58167 NVRAM registers 0xA8..0xAF that the Partner
SET UP program and CP/M BIOS use (see docs/notes/patterns/RTC-BIOS.md):

  0xAB = 08h  ANSI terminal (high nibble 0, the mode the emulator's GDP
              terminal exposes) and the Yugoslav character set (language 8)
  0xAC = 85h  132-column screen, the Partner G default
  0xAF = 4Fh  keyboard options

This is the image the emulator itself writes for the Partner G model when it
boots the original CP/M ROM, so a fresh installation starts in the same state.
"""

from __future__ import annotations

import argparse
from pathlib import Path


SEED = bytes.fromhex("00 00 80 08 85 00 90 4f")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument(
        "output",
        nargs="?",
        type=Path,
        default=Path(__file__).resolve().parents[2] / "partner_cmos.bin",
        help="output CMOS file (default: repository partner_cmos.bin)",
    )
    args = parser.parse_args()

    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(SEED)
    print(f"wrote {args.output}: {SEED.hex(' ')}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
