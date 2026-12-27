"""Fetch only the two byte-pinned Qt and MinGW archives for the Windows build."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import tempfile
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
LOCK = json.loads(Path(__file__).with_name("sdk-lock.json").read_text(encoding="utf8"))


def verify(file, expected):
    with file.open("rb") as stream:
        if hashlib.file_digest(stream, "sha256").hexdigest() != expected:
            raise ValueError(f"Archive checksum mismatch: {file.name}")


def verified_archives(directory):
    paths = []
    for item in LOCK:
        file = directory.resolve()/item["archive"]
        if file.parent != directory.resolve() or not file.is_file() or file.is_symlink():
            raise FileNotFoundError(f"Run tools/get_sdk.py --download or supply {file.name}")
        verify(file, item["sha256"])
        paths.append(file)
    return paths


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--download", action="store_true")
    args = parser.parse_args()
    if not args.download:
        print(json.dumps(LOCK, indent=2))
        return
    directory = ROOT/"build/downloads"
    directory.mkdir(parents=True, exist_ok=True)
    for item in LOCK:
        file = directory/item["archive"]
        if file.parent != directory or not item["url"].startswith("https://download.qt.io/"):
            raise ValueError("Invalid SDK lock file")
        if file.exists():
            verify(file, item["sha256"])
            continue
        print("Downloading", item["name"], item["version"], flush=True)
        with tempfile.TemporaryDirectory(dir=directory) as tmp:
            staged = Path(tmp)/item["archive"]
            with urllib.request.urlopen(item["url"], timeout=90) as source, staged.open("xb") as out:
                shutil.copyfileobj(source, out)
            verify(staged, item["sha256"])
            staged.replace(file)
    verified_archives(directory)
    print("SDK archives verified")


if __name__ == "__main__":
    main()
