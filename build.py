"""Build from the pinned SDK and JSON header with LLVM-MinGW and Python 3."""

import base64, hashlib, io, json, os, re, subprocess, sys, urllib.request, zipfile
from pathlib import Path

os.chdir(Path(__file__).parent)
out = Path("build")
out.mkdir(exist_ok=True)
dist = Path("dist")
dist.mkdir(exist_ok=True)


def install_loader(folder):
    dll = folder / "WebView2Loader.dll"
    expected = "462b36fd1be6ca9f7563466a89e57c41ef4a4def3e0a84fa885d203aea4a3aaf"
    if dll.exists() and hashlib.sha256(dll.read_bytes()).hexdigest() == expected:
        return
    package = "microsoft.web.webview2"
    version = "1.0.2903.40"
    url = f"https://api.nuget.org/v3-flatcontainer/{package}/{version}/{package}.{version}.nupkg"
    with urllib.request.urlopen(url, timeout=60) as response:
        with zipfile.ZipFile(io.BytesIO(response.read())) as archive:
            data = archive.read("build/native/x64/WebView2Loader.dll")
    if hashlib.sha256(data).hexdigest() != expected:
        raise RuntimeError("WebView2Loader.dll checksum mismatch")
    dll.write_bytes(data)



def read(path):
    return Path(path).read_text(encoding="utf-8")


def run(*cmd):
    subprocess.run(cmd, check=True)


interfaces = re.findall(
    r'MIDL_INTERFACE\("([\w-]+)"\)\s+(\w+) : public IUnknown',
    read("deps/WebView2.h"),
)
header = "template<class T> GUID interfaceId();\n"
for guid, name in interfaces:
    if name not in read("src/main.cpp") + (
        read("src/smoke.hpp") if Path("src/smoke.hpp").exists() else ""
    ):
        continue
    a, b, c, d, e = guid.split("-")
    tail = ",".join("0x" + x for x in re.findall("..", d + e))
    header += f"template<> inline GUID interfaceId<{name}>(){{return {{0x{a},0x{b},0x{c},{{{tail}}}}};}}\n"
(out / "iids.hpp").write_text(header)
icons = {}
for path in Path("ui/icons").iterdir():
    if path.suffix == ".svg":
        icons[path.stem] = read(path).strip()
    else:
        mime = "png" if path.suffix == ".png" else "x-icon"
        icons[path.stem] = (
            '<img alt="" src="data:image/'
            + mime
            + ";base64,"
            + base64.b64encode(path.read_bytes()).decode()
            + '">'
        )
for d in json.loads(read("catalog.json")):
    assert d["icon"] in icons and d["options"] and d["guideEn"] and d["descEn"]
    for o in d["options"]:
        if d["id"] == "elementary":
            assert o["url"] == "https://elementary.io/"
            assert re.fullmatch(r"elementaryos-[0-9.]+-stable-amd64\.\d{8}\.iso", o["filename"])
        else:
            assert o["url"].startswith("https://") and o["url"].endswith(".iso")
        assert re.fullmatch("[a-f0-9]{64}([a-f0-9]{64})?", o["hash"])
html = (
    read("ui/index.html")
    .replace("/*STYLE*/", read("ui/style.css"))
    .replace("/*LOGOS*/", json.dumps(icons))
    .replace("/*SCRIPT*/", read("ui/app.js"))
    .replace("<!--TUX-->", read("ui/tux.svg"))
)
(out / "app.html").write_text(html, encoding="utf-8")
smoke = "--smoke" in sys.argv
rc = '1 ICON "ui/tux.ico"\n101 RCDATA "build/app.html"\n102 RCDATA "catalog.json"\n103 RCDATA "docs.txt"\n'
rc += read("src/version.rc") + "\n"
if smoke:
    rc += '104 RCDATA "tests/smoke.js"\n'
(out / "resources.rc").write_text(rc)
run("windres", "-I.", "build/resources.rc", "-O", "coff", "-o", "build/app.res.o")
target = "build/smoke.exe" if smoke else "dist/Tux Manager.exe"
test = "--test" in sys.argv
if test or smoke:

    with zipfile.ZipFile("tests/ext-fixtures.zip") as archive:
        for name in ("ext2.img", "ext3.img", "ext4.img"):
            archive.extract(name, out)
if test:
    target = "build/test.exe"
if "--resources" not in sys.argv:
    for file, target_name in [
        ("deps/zstd/zstddeclib.c", "zstd"),
        ("deps/miniz/miniz_tinfl.c", "miniz"),
        ("deps/lzo/lzokay.cpp", "lzo"),
    ]:
        obj = out / (target_name + ".o")
        if not obj.exists() or obj.stat().st_mtime < Path(file).stat().st_mtime:
            run("g++" if file.endswith("cpp") else "gcc", "-O2", "-c", file, "-o", obj)
    opts = ["-DTUX_SMOKE"] if smoke else []
    if not (smoke or test or "--quick" in sys.argv):
        opts += ["-O2"]
    run(
        "g++",
        "-std=c++20",
        "-DUNICODE",
        "-D_UNICODE",
        "-Isrc",
        "-Ideps",
        "-Ibuild",
        "-Wall",
        "-Wextra",
        "-Wno-unknown-pragmas",
        "-Wno-missing-field-initializers",
        "-Wno-unqualified-std-cast-call",
        "-static",
        "-s",
        *opts,
        *(["tests/test.cpp"] if test else ["-mwindows", "-municode", "src/main.cpp"]),
        "build/app.res.o",
        "build/zstd.o",
        "build/miniz.o",
        "build/lzo.o",
        "-o",
        target,
        "-lwinhttp",
        "-lbcrypt",
        "-lcrypt32",
        "-lole32",
        "-luuid",
        "-lshell32",
        "-lshlwapi",
        "-lcomdlg32",
        "-lgdi32",
        "-luser32",
    )
    install_loader(Path(target).parent)
    if test:
        if os.environ.get("TUX_TEST_BTRFS"):
            run(sys.executable, "tests/get_btrfs.py")
        run(sys.executable, "tests/mock.py")
    if smoke:
        for report in ["passed.log", "failed.log"]:
            (out / report).unlink(missing_ok=True)
        info = subprocess.STARTUPINFO()
        info.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        info.wShowWindow = subprocess.SW_HIDE
        subprocess.run([target], startupinfo=info, timeout=60, check=True)
        if (out / "failed.log").exists():
            raise RuntimeError(read(out / "failed.log"))
        if not (out / "passed.log").exists():
            raise RuntimeError("WebView2 smoke test did not finish")
    print(target)
