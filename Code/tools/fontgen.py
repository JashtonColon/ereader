"""Turns a TrueType font into a 1-bit bitmap font file (.fnt) for the e-reader.

Usage:
    python tools/fontgen.py <ttf> <px> <out.fnt>
    python tools/fontgen.py --selftest

Needs Pillow (pip install pillow).

File format, all little-endian:
    "EFNT", u8 version=1, u8 lineHeight, u8 ascent, u8 reserved, u16 glyphCount
    glyphCount x { u32 codepoint, u32 bitmapOffset, u8 w, u8 h, i8 xoff, i8 yoff, u8 advance, u8 pad }
        sorted by codepoint
    bitmap data: 1 bit per pixel, leftmost pixel in the high bit, rows padded to a byte, 1 = ink

bitmapOffset counts from the start of the bitmap data. xoff and yoff go from the pen position on
the baseline to the bitmap's top-left corner, with y pointing down, so yoff is negative for ink
above the baseline.
"""
import struct
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HEADER = struct.Struct("<4sBBBBH")
GLYPH = struct.Struct("<IIBBbbBB")
VERSION = 1
# Pixels at least this dark (out of 255) become ink. Lower is thicker. At 128, the middle, thin strokes
# and serifs break up into weak edges.
THRESHOLD = 50
SOFT_HYPHEN = 0xAD

CODEPOINTS = sorted(
    set(range(32, 127))
    | set(range(160, 256))
    | {0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2026, 0xFFFD}
)


def render(font, cp, px):
    """Returns (w, h, xoff, yoff, advance, bitmap bytes) for one character."""
    if cp == SOFT_HYPHEN:  # only marks where a word may break, so it must not show up in the text
        return 0, 0, 0, 0, 0, b""
    ch = chr(cp)
    advance = round(font.getlength(ch))
    pen = px * 2  # room for ink left of and above the pen position
    canvas = Image.new("L", (px * 5, px * 4), 0)
    ImageDraw.Draw(canvas).text((pen, pen), ch, font=font, fill=255, anchor="ls")
    ink = canvas.point(lambda v: 255 if v >= THRESHOLD else 0)
    box = ink.getbbox()
    if box is None:  # a space
        return 0, 0, 0, 0, advance, b""
    left, top, right, bottom = box
    # Pillow's "1" mode packs rows the way the format wants them.
    bits = ink.crop(box).convert("1", dither=Image.Dither.NONE).tobytes()
    return right - left, bottom - top, left - pen, top - pen, advance, bits


def generate(ttf, px, out):
    # The basic layout engine gives the same result on every PC.
    font = ImageFont.truetype(str(ttf), px, layout_engine=ImageFont.Layout.BASIC)
    ascent, descent = font.getmetrics()
    table, blob = bytearray(), bytearray()
    try:
        header = HEADER.pack(b"EFNT", VERSION, ascent + descent, ascent, 0, len(CODEPOINTS))
        for cp in CODEPOINTS:
            w, h, xoff, yoff, advance, bits = render(font, cp, px)
            table += GLYPH.pack(cp, len(blob), w, h, xoff, yoff, advance, 0)
            blob += bits
    except struct.error as e:
        raise ValueError(f"{px} px is too big for this format") from e
    Path(out).write_bytes(header + table + blob)


def selftest():
    ttf = Path(__file__).parent / "fonts" / "Literata-Regular.ttf"
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "test-16.fnt"
        generate(ttf, 16, out)
        data = out.read_bytes()
    magic, version, line_height, ascent, _, count = HEADER.unpack_from(data)
    assert magic == b"EFNT"
    assert version == VERSION
    assert count == len(CODEPOINTS)
    assert 0 < ascent < line_height
    offset = 0
    for i, cp in enumerate(CODEPOINTS):
        g_cp, g_offset, w, h, *_ = GLYPH.unpack_from(data, HEADER.size + i * GLYPH.size)
        assert g_cp == cp
        assert g_offset == offset
        offset += (w + 7) // 8 * h
    assert len(data) == HEADER.size + count * GLYPH.size + offset
    print(f"selftest OK: {count} glyphs, {len(data)} bytes")


if __name__ == "__main__":
    if sys.argv[1:] == ["--selftest"]:
        selftest()
    elif len(sys.argv) == 4 and sys.argv[2].isdigit() and int(sys.argv[2]) > 0:
        generate(sys.argv[1], int(sys.argv[2]), sys.argv[3])
    else:
        sys.exit(__doc__)
