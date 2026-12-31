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

# Characters that go into every font. Those in ALWAYS are drawn as the font's "missing" box if it
# doesn't have them. The rest are left out if the font doesn't have them, and show up as "?".
ALWAYS = (
    set(range(32, 127))
    | set(range(160, 256))
    | {0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2026, 0xFFFD}
)
IF_IN_FONT = (
    (0x0100, 0x024F),  # accented Latin letters, such as Pinyin, Polish and Turkish
    (0x0250, 0x036F),  # phonetic letters, and accents that go on the letter before
    (0x0370, 0x052F),  # Greek and Cyrillic
    (0x1E00, 0x1EFF),  # more accented Latin letters, such as Vietnamese
    (0x2010, 0x2027),  # dashes, quotes, bullets
    (0x2030, 0x205E),  # more punctuation
    (0x2070, 0x209F),  # superscripts and subscripts
    (0x20A0, 0x20CF),  # currencies
    (0x2100, 0x22FF),  # symbols, fractions, arrows, math
    (0xFB00, 0xFB06),  # ligatures
)
# These must not show up in the text: the soft hyphen only marks where a word may break, and the
# others are joiners, direction marks and the like.
INVISIBLE = {0xAD, *range(0x200B, 0x2010), 0x2060, *range(0xFE00, 0xFE10), 0xFEFF}
# Spaces by their width, as a fraction of the font size. Few fonts have them all.
SPACES = {
    0x2000: 1 / 2, 0x2001: 1, 0x2002: 1 / 2, 0x2003: 1, 0x2004: 1 / 3, 0x2005: 1 / 4, 0x2006: 1 / 6,
    0x2009: 1 / 5, 0x200A: 1 / 10, 0x202F: 1 / 5,
}
SAME_AS = {0x2011: 0x2010}  # the hyphen that doesn't break looks like the normal one


def render(font, cp, px):
    """Returns (w, h, xoff, yoff, advance, bitmap bytes) for one character."""
    if cp in INVISIBLE:
        return 0, 0, 0, 0, 0, b""
    if cp in SPACES:
        return 0, 0, 0, 0, round(px * SPACES[cp]), b""
    ch = chr(SAME_AS.get(cp, cp))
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


def codepoints(font, px):
    """Returns the characters to put in the file, sorted."""
    missing = render(font, 0x10FFFF, px)  # not a character, so no font has it
    found = {cp for first, last in IF_IN_FONT for cp in range(first, last + 1)
             if render(font, cp, px) != missing}
    return sorted(ALWAYS | INVISIBLE | set(SPACES) | found)


def generate(ttf, px, out):
    # The basic layout engine gives the same result on every PC.
    font = ImageFont.truetype(str(ttf), px, layout_engine=ImageFont.Layout.BASIC)
    ascent, descent = font.getmetrics()
    cps = codepoints(font, px)
    table, blob = bytearray(), bytearray()
    try:
        header = HEADER.pack(b"EFNT", VERSION, ascent + descent, ascent, 0, len(cps))
        for cp in cps:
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
    assert 0 < ascent < line_height
    offset, previous, seen = 0, -1, set()
    for i in range(count):
        cp, g_offset, w, h, *_ = GLYPH.unpack_from(data, HEADER.size + i * GLYPH.size)
        assert cp > previous
        assert g_offset == offset
        previous = cp
        seen.add(cp)
        offset += (w + 7) // 8 * h
    assert ALWAYS | INVISIBLE | set(SPACES) <= seen
    assert set(map(ord, "āǎǐǔőŞțЖλế•€™")) <= seen  # Literata has these
    assert 0x4E2D not in seen
    assert len(data) == HEADER.size + count * GLYPH.size + offset
    print(f"selftest OK: {count} glyphs, {len(data)} bytes")


if __name__ == "__main__":
    if sys.argv[1:] == ["--selftest"]:
        selftest()
    elif len(sys.argv) == 4 and sys.argv[2].isdigit() and int(sys.argv[2]) > 0:
        generate(sys.argv[1], int(sys.argv[2]), sys.argv[3])
    else:
        sys.exit(__doc__)
