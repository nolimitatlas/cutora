#!/usr/bin/env python3
"""Fetch what building Cutora for Android needs, next to the Windows toolchain. No administrator rights.

Everything comes from its publisher (Google's SDK repository, Eclipse Adoptium, the Qt repository,
ffmpeg.org), is checked against the publisher's hash, and is unpacked under DEST/android, which can
be deleted at any time. Run tools/setup_windows.py first: Qt for Android needs the desktop Qt as host.

    python tools/setup_android.py [--dest DIR]
"""
import argparse, concurrent.futures as cf, json, subprocess, xml.etree.ElementTree as ET, zipfile
from pathlib import Path
from setup_windows import QT, QT_ID, fetch, find_7z, plan_qt, text

GOOGLE = "https://dl.google.com/android/repository"
SDK_WANTED = {  # sdkmanager path -> folder inside the SDK
    "ndk;30.0.16248370": "ndk/30.0.16248370",  # the NDK Qt 6.12 is built with
    "platforms;android-37.0": "platforms/android-37",
    "build-tools;37.0.0": "build-tools/37.0.0",
    "platform-tools": "platform-tools",
}
QT_ANDROID = f"https://download.qt.io/online/qtsdkrepository/all_os/android/qt6_{QT_ID}"
ABIS = ("arm64_v8a", "x86_64")  # phones and tablets; the emulator
JDK_API = "https://api.adoptium.net/v3/assets/latest/21/hotspot?architecture=x64&image_type=jdk&os=windows&vendor=eclipse"
FFMPEG = "https://ffmpeg.org/releases/ffmpeg-8.1.4.tar.xz"


def plan_sdk():
    root = ET.fromstring(text(f"{GOOGLE}/repository2-3.xml"))
    for p in root.iter("remotePackage"):
        if p.get("path") not in SDK_WANTED:
            continue
        for a in p.iter("archive"):
            if a.findtext("host-os") in (None, "windows"):
                c = a.find("complete")
                yield (f"{GOOGLE}/{c.findtext('url')}", "sha1", c.findtext("checksum")), SDK_WANTED.pop(p.get("path"))
                break


def plan_jdk():
    pkg = json.loads(text(JDK_API))[0]["binary"]["package"]
    return pkg["link"], "sha256", pkg["checksum"]


def unzip_into(archive, target):
    """Unpack a zip whose single top folder becomes `target`."""
    with zipfile.ZipFile(archive) as z:
        top = z.namelist()[0].split("/")[0]
        z.extractall(target.parent / "_unpack")
    target.parent.mkdir(parents=True, exist_ok=True)
    (target.parent / "_unpack" / top).rename(target)
    (target.parent / "_unpack").rmdir()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dest", default=str(Path.home() / "cutora-tools"))
    dest = Path(ap.parse_args().dest)
    cache, home = dest / "cache", dest / "android"
    cache.mkdir(parents=True, exist_ok=True)
    seven = find_7z()

    with cf.ThreadPoolExecutor(6) as ex:
        sdk = list(plan_sdk())
        if SDK_WANTED:
            raise SystemExit(f"not in Google's repository: {list(SDK_WANTED)}")
        wanted = lambda abi: {f"qt.qt6.{QT_ID}.android_{abi}": ("qtbase", "qtsvg", "qtdeclarative"),
                              f"qt.qt6.{QT_ID}.addons.qtshadertools.android_{abi}": None,
                              f"qt.qt6.{QT_ID}.addons.qtimageformats.android_{abi}": None}
        qt = [(j, home / "qt" / abi) for abi in ABIS for j in plan_qt(f"{QT_ANDROID}/qt6_{QT_ID}_{abi}", wanted(abi))]
        jdk = plan_jdk()
        files = list(ex.map(lambda j: (fetch(j[0], cache), j[1]), [(j, home / "sdk" / d) for j, d in sdk] + qt + [(jdk, home / "jdk")]))
        # ffmpeg.org publishes a signature, not a hash: tools/build_ffmpeg_android.sh checks it with gpg.
        src = cache / FFMPEG.rsplit("/", 1)[1]
        for f in (src, Path(f"{src}.asc")):
            if not f.exists():
                subprocess.run(["curl", "-sfL", "-o", str(f), f"{FFMPEG}{'.asc' if f.suffix == '.asc' else ''}"], check=True)

    for f, target in files:
        if target.exists() and target.parent.name != "qt":
            continue
        if f.suffix == ".zip":
            unzip_into(f, target)
        else:
            target.mkdir(parents=True, exist_ok=True)
            subprocess.run([seven, "x", "-y", f"-o{target}", str(f)], check=True, stdout=subprocess.DEVNULL)
        print("unpacked", f.name, flush=True)
    print("Android toolchain ready in", home)


if __name__ == "__main__":
    main()
