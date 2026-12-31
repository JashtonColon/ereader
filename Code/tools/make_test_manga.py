"""Makes the small .manga files in test/fixtures. Run it from the Code folder."""
import zipfile

for name, pages in (("mini", [(3, 2, 2), (1, 1, 2), (2, 1, 3)]), ("hole", [])):
    with zipfile.ZipFile(f"test/fixtures/{name}.manga", "w", zipfile.ZIP_DEFLATED) as z:
        lines = "".join("{} {} {}\n".format(*p) for p in pages or [(1, 1, 1)])
        z.writestr(zipfile.ZipInfo("index.txt"), "manga3\n" + lines)
        for page, counts in enumerate(pages):
            for number, (kind, count) in enumerate(zip("pls", counts)):
                for view in range(count):
                    info = zipfile.ZipInfo(f"{page}/{kind}{view}")
                    info.compress_type = zipfile.ZIP_DEFLATED
                    z.writestr(info, bytes([number * 64 + page * 16 + view]) * 96000)
