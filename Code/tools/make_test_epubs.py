"""Makes the small EPUBs that test/test_epub and test/test_reader use.

Usage (from the Code folder): python tools/make_test_epubs.py
"""
import struct
import zipfile
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent / "test" / "fixtures"


def container(opf):
    return f"""<?xml version="1.0"?>
<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">
  <rootfiles><rootfile full-path="{opf}" media-type="application/oebps-package+xml"/></rootfiles>
</container>
"""


def opf(title, hrefs, extra_items="", spine_attrs=""):
    items = "\n".join(
        f'    <item id="c{i}" href="{h}" media-type="application/xhtml+xml"/>' for i, h in enumerate(hrefs, 1))
    refs = "\n".join(f'    <itemref idref="c{i}"/>' for i in range(1, len(hrefs) + 1))
    return f"""<?xml version="1.0" encoding="utf-8"?>
<package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="id">
  <metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
    <dc:identifier id="id">test</dc:identifier>
    <dc:title>{title}</dc:title>
    <dc:language>en</dc:language>
  </metadata>
  <manifest>
{items}
{extra_items}  </manifest>
  <spine{spine_attrs}>
{refs}
  </spine>
</package>
"""


def chapter(heading, text):
    return f"""<?xml version="1.0" encoding="utf-8"?>
<html xmlns="http://www.w3.org/1999/xhtml"><head><title>{heading}</title></head>
<body><h1>{heading}</h1><p>{text}</p></body></html>
"""


def write_epub(name, files):
    path = OUT / f"{name}.epub"
    with zipfile.ZipFile(path, "w") as z:
        for filename, text in [("mimetype", "application/epub+zip"), *files]:
            # A fixed date, so that running this again gives identical files.
            info = zipfile.ZipInfo(filename, (2026, 1, 1, 0, 0, 0))
            info.create_system = 3
            info.compress_type = zipfile.ZIP_STORED if filename == "mimetype" else zipfile.ZIP_DEFLATED
            z.writestr(info, text)
    return path


def set_method(path, filename, method):
    """Changes the compression method that both of the file's zip headers claim."""
    data = bytearray(path.read_bytes())
    name = filename.encode()
    for signature, method_at, name_at in ((b"PK\x03\x04", 8, 30), (b"PK\x01\x02", 10, 46)):
        pos = data.find(signature)
        while data[pos + name_at:pos + name_at + len(name)] != name:
            pos = data.find(signature, pos + 1)
            if pos < 0:
                raise ValueError(f"{filename} isn't in {path}")
        struct.pack_into("<H", data, pos + method_at, method)
    path.write_bytes(data)


NCX = """<?xml version="1.0" encoding="utf-8"?>
<ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1">
  <docTitle><text>Mini Book</text></docTitle>
  <navMap>
    <navPoint id="n1" playOrder="1"><navLabel><text>Chapter One</text></navLabel><content src="ch1.xhtml"/></navPoint>
    <navPoint id="n2" playOrder="2"><navLabel><text>Chapter Two</text></navLabel><content src="ch2.xhtml#start"/></navPoint>
  </navMap>
</ncx>
"""

NAV = """<?xml version="1.0" encoding="utf-8"?>
<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops"><body>
<nav epub:type="toc"><ol>
  <li><a href="ch1.xhtml">Chapter One</a></li>
  <li><a href="ch2.xhtml#start">Chapter Two</a></li>
</ol></nav>
</body></html>
"""


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    ch1 = chapter("Chapter One", "First chapter text.")
    ch2 = chapter("Chapter Two", "Second chapter text.")

    write_epub("mini", [
        ("META-INF/container.xml", container("OEBPS/content.opf")),
        ("OEBPS/content.opf", opf(
            "Mini Book", ["ch1.xhtml", "ch2.xhtml"],
            '    <item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>\n'
            '    <item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>\n',
            ' toc="ncx"')),
        ("OEBPS/toc.ncx", NCX),
        ("OEBPS/nav.xhtml", NAV),
        ("OEBPS/ch1.xhtml", ch1),
        ("OEBPS/ch2.xhtml", ch2),
    ])

    write_epub("nonav", [
        ("META-INF/container.xml", container("OEBPS/content.opf")),
        ("OEBPS/content.opf", opf("No Contents Page", ["ch1.xhtml", "ch2.xhtml", "long.xhtml"])),
        ("OEBPS/ch1.xhtml", ch1),
        ("OEBPS/ch2.xhtml", ch2),
        ("OEBPS/long.xhtml", chapter("Counting", "".join(f" {n}," for n in range(1, 5001)))),
    ])

    write_epub("subdir", [
        ("META-INF/container.xml", container("a/b/c.opf")),
        ("a/b/c.opf", opf("Subfolders", ["../text/ch%201.xhtml", "../text/ch%202.xhtml"])),
        ("a/text/ch 1.xhtml", ch1),
        ("a/text/ch 2.xhtml", ch2),
    ])

    write_epub("broken", [
        ("META-INF/container.xml", container("OEBPS/content.opf")),
        ("OEBPS/content.opf", opf("Missing Chapter", ["ch1.xhtml", "ch2.xhtml"])),
        ("OEBPS/ch1.xhtml", ch1),
    ])

    cover = '<html><body><img src="cover.jpg"/></body></html>'
    write_epub("blanks", [
        ("META-INF/container.xml", container("content.opf")),
        ("content.opf", opf("Blank Chapters", [f"ch{n}.xhtml" for n in range(1, 6)])),
        ("ch1.xhtml", cover),
        ("ch2.xhtml", chapter("One", "Text.")),
        ("ch3.xhtml", cover),
        ("ch4.xhtml", chapter("Two", "Text.")),
        ("ch5.xhtml", cover),
    ])

    # Three chapters in one file. The second one's id is on an empty link in front of the heading.
    filler = "".join(f"<p>Line {n}.</p>" for n in range(1, 41))
    packed = (f'<html><body><h1>Part One</h1><div id="c1"><h2>First</h2>{filler}</div>'
              f'<a id="c2"></a><h2>Second</h2>{filler}'
              f'<h2 id="c 3">Third</h2>{filler}</body></html>')
    points = [("Part One", "all.xhtml"), ("First", "all.xhtml#c1"), ("Second", "all.xhtml#c2"),
              ("Third", "all.xhtml#c%203"), ("Lost", "end.xhtml#gone")]
    write_epub("packed", [
        ("META-INF/container.xml", container("content.opf")),
        ("content.opf", opf(
            "Packed Chapters", ["all.xhtml", "end.xhtml"],
            '    <item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>\n')),
        ("nav.xhtml", '<html><body><nav epub:type="toc">'
                      + "".join(f'<a href="{href}">{title}</a>' for title, href in points)
                      + "</nav></body></html>"),
        ("all.xhtml", packed),
        ("end.xhtml", chapter("The End", "Text.")),
    ])

    line = "This chapter is much too long. "
    stored64 = write_epub("stored64", [
        ("META-INF/container.xml", container("OEBPS/content.opf")),
        ("OEBPS/content.opf", opf("Unreadable Chapters", ["big.xhtml", "method9.xhtml"])),
        ("OEBPS/big.xhtml", chapter("Big", line * (5 * 1024 * 1024 // len(line) + 1))),
        ("OEBPS/method9.xhtml", ch2),
    ])
    set_method(stored64, "OEBPS/method9.xhtml", 9)


if __name__ == "__main__":
    main()
