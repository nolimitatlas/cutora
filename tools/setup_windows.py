#!/usr/bin/env python3
"""Fetch the Windows build toolchain for Cutora. Needs no administrator rights.

Everything comes from the official Qt repository and the BtbN FFmpeg builds
(LGPL variant), is checked against the publisher's hash, and is unpacked into
one folder that can be deleted at any time.

    python tools/setup_windows.py [--dest DIR]
"""
import argparse, concurrent.futures as cf, hashlib, json, os, shutil, subprocess, sys
import urllib.request
import xml.etree.ElementTree as ET
from pathlib import Path

QT = "6.12.1"
QT_ID = QT.replace(".", "")
REPO = "https://download.qt.io/online/qtsdkrepository/windows_x86/desktop"
QT_BASE = f"{REPO}/qt6_{QT_ID}/qt6_{QT_ID}_mingw"
QT_WANTED = {  # package -> archive prefixes (None = all)
    f"qt.qt6.{QT_ID}.win64_mingw": ("qtbase", "qtsvg", "qtdeclarative", "qttools", "x86_64", "opengl32sw"),
    f"qt.qt6.{QT_ID}.addons.qtshadertools.win64_mingw": None,
    f"qt.qt6.{QT_ID}.addons.qtimageformats.win64_mingw": None,
}
TOOLS = ("tools_mingw1510", "tools_cmake", "tools_ninja")
FFMPEG_API = "https://api.github.com/repos/BtbN/FFmpeg-Builds/releases/latest"
FFMPEG_SERIES = "8.1"


def get(url):
    req = urllib.request.Request(url, headers={"User-Agent": "cutora-setup"})
    return urllib.request.urlopen(req, timeout=60)


def text(url):
    with get(url) as r:
        return r.read().decode()


def plan_qt(base, wanted):
    """Yield (url, algo, digest, subdir) for the wanted archives of a Qt repo."""
    xml = text(f"{base}/Updates.xml")
    expected = text(f"{base}/Updates.xml.sha256").split()[0]
    if hashlib.sha256(xml.encode()).hexdigest() != expected:
        raise SystemExit(f"manifest hash mismatch: {base}")
    for pkg in ET.fromstring(xml).iter("PackageUpdate"):
        name, version = pkg.findtext("Name"), pkg.findtext("Version")
        archives = pkg.findtext("DownloadableArchives") or ""
        if not archives or (wanted is not None and name not in wanted):
            continue
        prefixes = wanted[name] if wanted else None
        for a in (x.strip() for x in archives.split(",")):
            if prefixes is None or a.startswith(prefixes):
                url = f"{base}/{name}/{version}{a}"
                yield url, "sha1", text(url + ".sha1").split()[0]


def plan_ffmpeg():
    rel = json.loads(text(FFMPEG_API))
    urls = {a["name"]: a["browser_download_url"] for a in rel["assets"]}
    name = next(n for n in urls if n.endswith(f"win64-lgpl-shared-{FFMPEG_SERIES}.zip"))
    sums = dict(reversed(l.split(None, 1)) for l in text(urls["checksums.sha256"]).splitlines() if l.strip())
    sums = {k.strip().lstrip("*"): v for k, v in sums.items()}
    return urls[name], "sha256", sums[name]


def fetch(job, cache):
    url, algo, digest = job
    out = cache / url.rsplit("/", 1)[1]
    def ok():
        h = hashlib.new(algo)
        with open(out, "rb") as f:
            for block in iter(lambda: f.read(1 << 20), b""):
                h.update(block)
        return h.hexdigest() == digest
    if not (out.exists() and ok()):
        with get(url) as r, open(out, "wb") as f:
            shutil.copyfileobj(r, f, 1 << 20)
        if not ok():
            out.unlink()
            raise RuntimeError(f"hash mismatch: {url}")
    print("ok ", out.name, f"{out.stat().st_size / 1e6:.0f} MB", flush=True)
    return out


def find_7z():
    for c in (shutil.which("7z"), r"C:\Program Files\7-Zip\7z.exe",
              os.path.expandvars(r"%ProgramData%\chocolatey\tools\7z.exe")):
        if c and Path(c).exists():
            return c
    raise SystemExit("7-Zip is required to unpack the Qt archives (https://www.7-zip.org)")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dest", default=str(Path.home() / "cutora-tools"))
    dest = Path(ap.parse_args().dest)
    cache = dest / "cache"
    cache.mkdir(parents=True, exist_ok=True)
    seven = find_7z()

    with cf.ThreadPoolExecutor(8) as ex:
        qt = ex.submit(lambda: [(j, dest / "qt" ) for j in plan_qt(QT_BASE, QT_WANTED)])
        tools = [ex.submit(lambda t=t: [(j, dest / t.replace("tools_", "")) for j in plan_qt(f"{REPO}/{t}", None)]) for t in TOOLS]
        ff = ex.submit(plan_ffmpeg)
        jobs = qt.result() + [j for t in tools for j in t.result()] + [(ff.result(), dest / "ffmpeg")]
        files = list(ex.map(lambda j: (fetch(j[0], cache), j[1]), jobs))

    # Two at a time: unpacking is disk bound, more would only thrash.
    with cf.ThreadPoolExecutor(2) as ex:
        def unpack(item):
            f, target = item
            target.mkdir(exist_ok=True)
            subprocess.run([seven, "x", "-y", f"-o{target}", str(f)], check=True, stdout=subprocess.DEVNULL)
        list(ex.map(unpack, files))
    print("toolchain ready in", dest)


if __name__ == "__main__":
    main()
