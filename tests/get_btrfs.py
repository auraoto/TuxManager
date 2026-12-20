"""Download pinned public test data only when Btrfs integration tests are selected."""

from pathlib import Path
import gzip
import hashlib
import shutil
import urllib.request

revision = "ec8ea57c6036b41196b31d94e3c71fe8dd49afd7"
cases = [
    ("default", "6a4346b48ca944ae5faec9665ae48e76ab239a3dc80426cdc75a38014401323c"),
    ("compression", "453991d3f6eaff4b5a46650e10d9f38fa2a038e0c1de7b01e72f7b2a2fc29bae"),
    ("subvolume", "e110eb8f8f31ac32c5c1c05d1b5f893d3cef64ca9403d9f3ced75bd6dec1f4e0"),
]
Path("build").mkdir(exist_ok=True)
for idx, (name, expected) in enumerate(cases, 1):
    archive = Path(f"build/bt{idx}.gz")
    if not archive.is_file():
        url = f"https://media.githubusercontent.com/media/fox-it/dissect.btrfs/{revision}/tests/_data/btrfs-{name}.bin.gz"
        with urllib.request.urlopen(url, timeout=60) as response:
            data = response.read(8 * 1024 * 1024)
        if hashlib.sha256(data).hexdigest() != expected:
            raise ValueError(f"{name}: unexpected checksum")
        archive.write_bytes(data)
    if hashlib.sha256(archive.read_bytes()).hexdigest() != expected:
        raise ValueError(f"{name}: corrupt fixture")
    with gzip.open(archive, "rb") as src, Path(f"build/bt{idx}.img").open(
        "wb"
    ) as target:
        shutil.copyfileobj(src, target)
