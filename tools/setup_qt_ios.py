#!/usr/bin/env python3
"""Fetch Qt for iPhone and iPad (device, arm64) from the official Qt repository, checked against
Qt's published hashes. Used by .github/workflows/ios.yml on a Mac; aqtinstall does not yet know
the folder layout Qt uses for iOS since 6.12.

    python3 tools/setup_qt_ios.py DEST     # unpacks into DEST/6.12.1/ios
"""
import concurrent.futures as cf, shutil, subprocess, sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from setup_windows import QT, QT_ID, fetch, plan_qt

BASE = f"https://download.qt.io/online/qtsdkrepository/mac_x64/ios/qt6_{QT_ID}/qt6_{QT_ID}_device"
WANTED = {
    f"qt.qt6.{QT_ID}.qtforios.device": ("qtbase", "qtsvg", "qtdeclarative"),
    f"qt.qt6.{QT_ID}.addons.qtshadertools.ios_device": None,
    f"qt.qt6.{QT_ID}.addons.qtimageformats.ios_device": None,
}


def main():
    dest = Path(sys.argv[1]).resolve()
    cache = dest / "cache"
    cache.mkdir(parents=True, exist_ok=True)
    seven = shutil.which("7zz") or shutil.which("7z")
    if not seven:
        raise SystemExit("7-Zip is needed (brew install sevenzip)")
    jobs = list(plan_qt(BASE, WANTED))
    if len(jobs) < 5:
        raise SystemExit(f"expected 5 archives, found {len(jobs)}")
    with cf.ThreadPoolExecutor(4) as ex:
        files = list(ex.map(lambda j: fetch(j, cache), jobs))
    unpack = dest / "unpack"
    for f in files:
        subprocess.run([seven, "x", "-y", f"-o{unpack}", str(f)], check=True, stdout=subprocess.DEVNULL)
        print("unpacked", f.name, flush=True)
    # The archives hold either QT/ios/... or the bare install tree.
    root = unpack / QT / "ios" if (unpack / QT / "ios").exists() else unpack
    target = dest / QT / "ios"
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.rmtree(target, ignore_errors=True)
    shutil.move(str(root), str(target))
    if not (target / "lib/cmake/Qt6/qt.toolchain.cmake").exists():
        raise SystemExit(f"Qt for iOS unpacked, but qt.toolchain.cmake is missing under {target}")
    print("Qt for iOS ready in", target)


if __name__ == "__main__":
    main()
