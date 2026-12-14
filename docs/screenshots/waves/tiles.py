"""Build UDGs and row addresses for the 132-column Partner G wave demo."""
from math import cos, pi
from pathlib import Path

# The cosine from udg-132-off. Each pair of dots shares one height.
height = [int(5 + 4 * cos((x // 2) * pi / 32)) for x in range(128)]


def scan(start, y):
    dots = sum(1 << k for k in range(8) if y >= height[(start + k) % 128])
    # Bit 0 appears on the left. Let dot stretch supply the last dot
    # of a run. A single dot at the left edge must stretch to two.
    return (dots & (dots >> 1)) | (dots & 0x80) | (dots & 1)


def build():
    glyphs = [bytes(16)]  # code zero fills every unused screen row
    codes = []
    for x in range(128):
        glyph = bytes(scan(x, y) for y in range(11)) + bytes(5)
        if glyph not in glyphs:
            glyphs.append(glyph)
        codes.append(glyphs.index(glyph))
    assert len(glyphs) <= 128

    # Eight sub-character alignments. Each strip includes 15 extra
    # characters so a full 132-column window can start at any tile.
    strips = bytes(codes[(8 * col + shift) % 128]
                   for shift in range(8) for col in range(132 + 15))
    assert 0x100 + 2 * len(strips) <= 4096
    addresses = [0x100 + (x % 8) * 147 + x // 8 for x in range(128)]
    words = b''.join(addr.to_bytes(2, 'little') for addr in addresses)
    return b''.join(glyphs) + strips + words


if __name__ == '__main__':
    Path(__file__).with_name('tiles.bin').write_bytes(build())
