"""Package the previously built x64 executable and a self-contained source tree."""

from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
from hashlib import sha256
import shutil
import os

os.chdir(Path(__file__).parent)
out = Path("dist")
notices = [
    (
        "Microsoft WebView2 SDK 1.0.2903.40 (header and x64 loader)\n"
        "https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.2903.40",
        "deps/LICENSE.txt",
    ),
    (
        "JSON for Modern C++ 3.12.0\nhttps://github.com/nlohmann/json",
        "deps/json-LICENSE.txt",
    ),
    ("Zstandard 1.5.7 decoder\nhttps://github.com/facebook/zstd", "deps/zstd/LICENSE"),
    ("miniz 3.1.1 (tinfl)\nhttps://github.com/richgel999/miniz", "deps/miniz/LICENSE"),
    (
        "LZOkay rev. 3827d2139dae9c962fec388ba6bb64fc3d263169\nhttps://github.com/AxioDL/lzokay",
        "deps/lzo/LICENSE",
    ),
    (
        "LLVM-MinGW runtime\nhttps://github.com/mstorsjo/llvm-mingw",
        "deps/llvm-LICENSE.txt",
    ),
]
s = """Tux Manager - third-party notices

Logos are used to identify Linux distributions. Names and trademarks belong
to their respective owners. This independent application is not endorsed by
or affiliated with the distribution projects.
SVG logos from Simple Icons (CC0-1.0, https://simpleicons.org/).
Nobara and Bazzite site icons from the respective project websites:
https://nobaraproject.org/img/nobara-icon.png
https://bazzite.gg/favicon.ico

"""
for title, license_name in notices:
    s += "=" * 70 + "\n" + title + "\n\n"
    s += Path(license_name).read_text("utf8") + "\n\n"
Path("THIRD-PARTY.txt").write_text(s, "utf8")
docs = ["README.md", "README.ru.md", "docs.txt", "preview.png", "preview-ru.png", "THIRD-PARTY.txt"]
for name in docs:
    shutil.copyfile(name, out / name)
binary = ["Tux Manager.exe", "WebView2Loader.dll", *docs]
for name in binary:
    assert (out / name).is_file()
source = [
    Path(p)
    for p in [
        *docs,
        "catalog.json",
        "build.py",
        "package.py",
        ".gitignore",
        ".gitattributes",
        ".clang-format",
    ]
]
for folder in ("deps", "src", "tests", "ui"):
    source += sorted(
        p
        for p in Path(folder).rglob("*")
        if p.is_file() and "build" not in p.parts and p.suffix not in (".pyc", ".pdb", ".dll", ".exe", ".o") and p.name != "wv.zip"
    )
portable = out / "Tux-Manager-win64.zip"
code = out / "Tux-Manager-source.zip"
with ZipFile(portable, "w", ZIP_DEFLATED, compresslevel=9) as z:
    for name in binary:
        z.write(out / name, "Tux Manager/" + name)
with ZipFile(code, "w", ZIP_DEFLATED, compresslevel=9) as z:
    for name in source:
        z.write(name, Path("TuxManager") / name)
for archive in (portable, code):
    with ZipFile(archive) as z:
        assert z.testzip() is None
        print(archive, len(z.namelist()), "files", archive.stat().st_size, "bytes")
(out / "SHA256SUMS.txt").write_text(
    "".join(
        f"{sha256(p.read_bytes()).hexdigest()}  {p.name}\n"
        for p in (portable, code, out / "Tux Manager.exe", out / "WebView2Loader.dll")
    ),
    "utf8",
)
