"""Makes the small .manga files in test/fixtures. Run it from the Code folder."""
import zipfile

for name, pages in (("mini", [3, 1, 2]), ("hole", [])):
    with zipfile.ZipFile(f"test/fixtures/{name}.manga", "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr(zipfile.ZipInfo("index.txt"), "manga1\n" + "".join(f"{n}\n" for n in pages or [1]))
        for page, views in enumerate(pages):
            for view in range(views):
                info = zipfile.ZipInfo(f"{page}/{view}")
                info.compress_type = zipfile.ZIP_DEFLATED
                z.writestr(info, bytes([page * 16 + view]) * 48000)
