"""Gets manga ready for the e-reader: finds the panels on every page and draws each view.

    python tools/manga.py "D:/comics/Some Manga/001.cbz" -o data/books
    python tools/manga.py "D:/comics/Some Manga" -o E:/books

Needs: pip install pillow numpy

The input is a .cbz, or a folder of them. Each becomes a .manga file, which goes in /books like an
.epub does. The files don't say where the panels are, so this looks for the white gaps between
them. Use --check to save pictures with the panels numbered in reading order.

A .manga file is a zip with:
    index.txt       "manga3", then for each page a line with its number of p, l and s views
    0/p0            page 0 in portrait: the whole page
    0/p1, 0/p2      its panels, in reading order
    0/l0, 0/l1      its panels in landscape
    0/s0, 0/s1      the page in landscape, in strips from top to bottom
A view is a full screen in black, white and two grays, 96000 bytes: the two buffers described in
src/hw/ssd1677.h, one after the other. The bottom of it is left white for the footer.
"""
import argparse
import io
import math
import re
import sys
import zipfile
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageOps

FOOTER = 36
PORTRAIT = (480, 800 - FOOTER)
LANDSCAPE = (800, 480 - FOOTER)
READABLE = 0.6  # the smallest size, compared to the page picture, at which text is easy to read
PICTURES = (".jpg", ".jpeg", ".png", ".webp")

# Panels are looked for on a small copy of the page. All sizes below are in its pixels.
FIND_SIZE = 900  # the height of that copy
MIN_GAP = 4
MIN_PANEL = 55
MAX_CROSSING = 0.14  # how much of a gap speech bubbles and hair may cover
MAX_COVERED = 0.32  # the same, when the panels on both sides have a clear line
BORDER = 0.45  # how much of a panel's edge must be a dark line
SURE_BORDER = 0.7


# ---- Finding the panels ----

def runs(flags):
    """[start, end) of each run of True."""
    edges = np.flatnonzero(np.diff(np.concatenate(([0], flags.astype(np.int8), [0]))))
    return list(zip(edges[::2], edges[1::2]))


def find_gaps(layers, lean, crossing):
    """Gaps between rows of panels, as (start, end). `lean` is how far the gap drops from the left
    edge to the right edge."""
    where, weights = layers
    h, w = where.shape
    drop = np.round(lean * np.arange(w) / max(1, w - 1)).astype(np.int32) - min(lean, 0)
    rows = (np.arange(h, dtype=np.int32)[:, None] + (drop.max() - drop)).ravel()
    size = h + abs(lean)
    total = np.bincount(rows, weights=where.ravel(), minlength=size)
    both = np.bincount(rows, weights=weights.ravel(), minlength=size)
    line = np.floor(both / 4096)
    ink = both - line * 4096
    # Rows that are cut short by a corner say little about a gap.
    full = total > 0.75 * total.max()
    ink = np.where(full, ink / np.maximum(total, 1), 1)
    line = np.where(full, line / np.maximum(total, 1), 0)
    inside = np.flatnonzero(total)
    gaps = []
    for a, b in runs(ink <= crossing):
        if b - a < MIN_GAP or a - inside[0] < MIN_PANEL or inside[-1] - b < MIN_PANEL:
            continue
        above = line[max(0, a - 7):a + 2].max()
        below = line[b - 2:b + 7].max()
        clean = ink[a:b].min() < 0.01
        # A white part inside a panel has no lines around it. A gap with bubbles over it needs both.
        if crossing > MAX_CROSSING:
            found = b - a < 40 and min(above, below) > SURE_BORDER
        else:
            found = min(above, below) > BORDER or (clean and max(above, below) > BORDER)
        if found:
            gaps.append((a, b))
    return gaps, rows.reshape(h, w)


def split(mask, inked, dark, left=0, top=0):
    """Cuts a part of the page into its panels, in reading order: down, and right to left."""
    ys = np.flatnonzero((inked & mask).any(axis=1))
    xs = np.flatnonzero((inked & mask).any(axis=0))
    if len(ys) == 0:
        return []
    box = np.s_[ys[0]:ys[-1] + 1, xs[0]:xs[-1] + 1]
    mask, inked, dark = mask[box], inked[box], dark[box]
    left, top = left + int(xs[0]), top + int(ys[0])
    h, w = mask.shape
    # Two counts in one number, which halves the counting.
    weights = ((inked & mask) + 4096.0 * (dark & mask))
    ways = [(across, (mask.T, weights.T) if across else (mask, weights))
            for across in (False, True) if (w if across else h) > 2 * MIN_PANEL]
    # Look harder only at parts too big for one panel, so that small panels aren't cut up.
    big = w > 300 or h > 450
    for crossing in (MAX_CROSSING, MAX_COVERED) if big else (MAX_CROSSING,):
        for lean in [0] + [s * n for n in range(3, 40, 3) for s in (1, -1)]:
            for across, layers in ways:
                gaps, row = find_gaps(layers, lean, crossing)
                if not gaps:
                    continue
                cuts = [-1] + [(a + b) // 2 for a, b in gaps] + [10**6]
                parts = [layers[0] & (row >= a) & (row < b) for a, b in zip(cuts, cuts[1:])]
                if across:
                    parts = [p.T for p in reversed(parts)]
                return [b for p in parts for b in split(p, inked, dark, left, top)]
    return [(left, top, left + w, top + h)]


def find_panels(page):
    """The panels of a grayscale page as (left, top, right, bottom), in reading order."""
    scale = page.height / FIND_SIZE
    small = np.asarray(page.resize((round(page.width / scale), FIND_SIZE), Image.BOX))
    boxes = split(np.ones(small.shape, bool), small < 225, small < 150)
    # Page numbers and stray marks.
    boxes = [b for b in boxes if b[2] - b[0] >= MIN_PANEL and b[3] - b[1] >= MIN_PANEL]
    # If more than that would be left out, such as lines of text, zoom in on the page as a whole.
    left_out = small < 150
    total = left_out.sum()
    for x0, y0, x1, y1 in boxes:
        left_out[y0:y1, x0:x1] = False
    if left_out.sum() > 0.04 * total:
        boxes = [(0, 0, small.shape[1], small.shape[0])]
    return [tuple(int(v * scale) for v in b) for b in boxes]


# ---- Drawing the views ----

def pieces(box, view):
    """A panel as one view, or as a few overlapping ones if its text would be too small in one."""
    x0, y0, x1, y1 = box
    w, h = x1 - x0, y1 - y0

    def scale(columns, rows):
        # Halves are 56% of the panel, thirds 40%, so that they overlap.
        part = {1: 1, 2: 0.56, 3: 0.4}
        return min(view[0] / (w * part[columns]), view[1] / (h * part[rows])), part[columns] * w, part[rows] * h

    whole = scale(1, 1)[0]
    if whole >= READABLE:
        return [box]
    for columns, rows in ((2, 1), (1, 2), (2, 2), (1, 3), (3, 2), (2, 3)):
        size, pw, ph = scale(columns, rows)
        if size >= READABLE and size > whole * 1.25:
            break
    else:
        return [box]
    lefts = [x0 + (w - pw) * i / max(1, columns - 1) for i in range(columns)][::-1]
    tops = [y0 + (h - ph) * i / max(1, rows - 1) for i in range(rows)]
    return [(int(x), int(y), int(x + pw), int(y + ph)) for y in tops for x in lefts]


def strips(page):
    """The page at the full width of the landscape screen, in overlapping strips."""
    h = page.width * LANDSCAPE[1] / LANDSCAPE[0]
    count = max(1, math.ceil((page.height - h) / (h * 0.92)) + 1) if page.height > h else 1
    step = (page.height - h) / max(1, count - 1)
    return [(0, int(i * step), page.width, min(page.height, int(i * step + h))) for i in range(count)]


# The four shades as a palette, for Pillow's dithering.
SHADES = Image.new("P", (1, 1))
SHADES.putpalette([v for shade in (0, 85, 170, 255) for v in (shade,) * 3])


def to_shades(picture):
    """0 is black, 1 dark gray, 2 light gray and 3 white."""
    return np.asarray(picture.convert("RGB").quantize(palette=SHADES, dither=Image.Dither.FLOYDSTEINBERG))


def draw(page, box, view, margin=0):
    x0, y0, x1, y1 = box
    crop = page.crop((max(0, x0 - margin), max(0, y0 - margin),
                      min(page.width, x1 + margin), min(page.height, y1 + margin)))
    if view == PORTRAIT and margin == 0 and crop.width > crop.height * 1.2:
        crop = crop.rotate(-90, expand=True)  # a double page: turn the reader sideways
    scale = min(view[0] / crop.width, view[1] / crop.height)
    crop = crop.resize((max(1, round(crop.width * scale)), max(1, round(crop.height * scale))), Image.LANCZOS)
    screen = Image.new("L", (view[0], view[1] + FOOTER), 255)
    screen.paste(crop, ((view[0] - crop.width) // 2, (view[1] - crop.height) // 2))
    shades = to_shades(screen)
    if view == PORTRAIT:
        shades = np.rot90(shades)  # portrait (x, y) is panel (y, 479 - x)
    first = (shades == 1) | (shades == 3)
    second = shades >= 2
    return np.packbits(first).tobytes() + np.packbits(second).tobytes()


def read_page(data):
    page = Image.open(io.BytesIO(data)).convert("L")
    # The print's black is dark gray and its paper is nearly white. Dithering would turn both into
    # dots, so make them pure.
    return page.point([max(0, min(255, round((v - 60) * 255 / (245 - 60)))) for v in range(256)])


def natural(name):
    return [int(t) if t.isdigit() else t.lower() for t in re.split(r"(\d+)", name)]


def convert_page(job):
    """The p, l and s views of one page, and its --check picture."""
    data, check = job
    page = read_page(data)
    boxes = find_panels(page)
    margin = page.height // 120
    views = {
        "p": [draw(page, (0, 0, page.width, page.height), PORTRAIT)]
             + [draw(page, p, PORTRAIT, margin) for b in boxes for p in pieces(b, PORTRAIT)],
        "l": [draw(page, p, LANDSCAPE, margin) for b in boxes for p in pieces(b, LANDSCAPE)],
        "s": [draw(page, p, LANDSCAPE) for p in strips(page)],
    }
    views["l"] = views["l"] or views["s"]  # an empty page
    if check:
        picture = page.convert("RGB")
        pen = ImageDraw.Draw(picture)
        for i, b in enumerate(boxes):
            pen.rectangle(b, outline=(230, 0, 0), width=8)
            pen.text((b[0] + 15, b[1] + 5), str(i + 1), fill=(230, 0, 0), font_size=90)
        picture.save(check)
    return views


def convert(pool, cbz, out, first, last, check):
    with zipfile.ZipFile(cbz) as src:
        names = sorted((n for n in src.namelist() if n.lower().endswith(PICTURES)
                        and not n.startswith("__MACOSX")), key=natural)[first - 1:last]
        if not names:
            sys.exit(f"No pictures in {cbz}")
        jobs = [(src.read(n), check and check / f"{out.stem}-{first + i:03}.png")
                for i, n in enumerate(names)]
    counts = []
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as dst:
        for number, views in enumerate(pool.map(convert_page, jobs)):
            for kind, pictures in views.items():
                for i, picture in enumerate(pictures):
                    dst.writestr(f"{number}/{kind}{i}", picture)
            counts.append([len(v) for v in views.values()])
        dst.writestr("index.txt", "manga3\n" + "".join("{} {} {}\n".format(*c) for c in counts))
    print(f"{out.name}: {len(counts)} pages, {sum(map(sum, counts))} views, {out.stat().st_size / 1e6:.1f} MB", flush=True)


def main():
    ap = argparse.ArgumentParser(description="Turns .cbz manga into .manga files for the e-reader.")
    ap.add_argument("input", type=Path, help="a .cbz file, or a folder of them")
    ap.add_argument("-o", "--out", type=Path, default=Path("."), help="where the .manga files go")
    ap.add_argument("--name", help="name on the e-reader; for a folder, the number is added")
    ap.add_argument("--pages", default="1-", help="only these pages, such as 1-10")
    ap.add_argument("--check", type=Path, help="also save pictures of the panels here")
    args = ap.parse_args()
    first, _, last = args.pages.partition("-")
    first, last = int(first or 1), int(last) if last else None
    files = sorted(args.input.glob("*.cbz"), key=lambda p: natural(p.name)) if args.input.is_dir() else [args.input]
    if not files:
        sys.exit(f"No .cbz files in {args.input}")
    for folder in (args.out, args.check):
        if folder:
            folder.mkdir(parents=True, exist_ok=True)
    with ProcessPoolExecutor() as pool:
        for f in files:
            name = f.stem
            if args.name:
                digits = re.findall(r"\d+", f.stem)
                name = f"{args.name} {digits[-1]}" if args.input.is_dir() and digits else args.name
            convert(pool, f, args.out / f"{name}.manga", first, last, args.check)


if __name__ == "__main__":
    main()
