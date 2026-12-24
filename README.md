# Cutora

A free video editor for Windows, Android phones and tablets, and iPhone and iPad. No account, no watermark, no subscription, and nothing is sent anywhere: all editing and exporting happens on your own computer.

Cutora is at version 0.1.0 and has not been released yet. The Android and iPhone versions are new and less tested than the Windows one. See [docs/PROGRESS.md](docs/PROGRESS.md) for what works, what does not, and what comes next.

## What it does

- Timeline with several video, audio and text tracks: trim, split, ripple, speed, reverse, keyframes, transitions.
- Colour: wheels, curves, HSL, LUT files, and a removable colour (chroma key).
- Text and captions, with SRT import and export.
- Sound: volume and fades, noise reduction, equaliser, pitch, recording from the microphone.
- Smart tools: steady picture, follow an object, split at scene changes, beat marks, remove pauses, line up clips by their sound.
- Smooth preview of 4K footage using small preview copies; export always uses the originals.
- Export up to 4K and 60 fps as H.264, HEVC, VP9, AV1 or ProRes (ProRes and VP9 can keep transparency).

Your imported files are never changed.

## Download and run (Windows 10 or 11, 64-bit)

1. Download `Cutora-0.1.0-windows-x64.zip` from the Releases page.
2. Right-click the zip and choose **Extract All...**. Cutora cannot run from inside the zip.
3. Open the extracted folder and start `cutora.exe`. Windows may warn that the publisher is unknown, because the program is not signed: choose **More info**, then **Run anyway**.

## Android (phones and tablets, Android 9 or later, 64-bit)

1. On the phone, open `Cutora-0.1.0-android-arm64.apk` from the Releases page.
2. Android asks to allow installing apps from your browser or file manager: allow it once.
3. Finished videos appear in the phone's gallery, in Movies/Cutora (Android 10 and later).

## iPhone and iPad (iOS 16 or later)

Apple only lets the App Store and its own tools install apps, so the iPhone version is installed with a free sideloading tool and your own Apple ID:

1. Download `Cutora-0.1.0-ios.ipa` from the Releases page (or from the latest run under Actions › iOS).
2. Install it with [Sideloadly](https://sideloadly.io) or [AltStore](https://altstore.io) on your computer, signing in with your Apple ID.
3. On the iPhone: Settings › General › VPN & Device Management › trust your Apple ID; turn on Developer Mode if asked.
4. With a free Apple ID the app has to be signed again every 7 days (the tools can do this for you).

Projects and finished videos are in the Files app, under On My iPhone › Cutora.

## Building from source

Cutora is C++20 with Qt 6 and FFmpeg. On Windows, without admin rights:

```sh
python tools/setup_windows.py   # downloads Qt, MinGW, CMake, Ninja and FFmpeg into ~/cutora-tools
. tools/env.sh && cmake -S . -B build -G Ninja
bash tools/build.sh             # builds into build/
bash tools/test.sh              # makes test media and runs every test suite
bash tools/package_windows.sh   # makes dist/Cutora-VERSION-windows-x64.zip
```

Android, also from Windows: `python tools/setup_android.py`, then `bash tools/build_ffmpeg_android.sh` and `bash tools/build_android.sh` (makes `dist/Cutora-VERSION-android-arm64.apk`). The iPhone app needs a Mac; [.github/workflows/ios.yml](.github/workflows/ios.yml) builds it on GitHub.

How the code is organised: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). Effects and their settings: [docs/EFFECTS.md](docs/EFFECTS.md).

## Licence

Cutora is free software under the GNU General Public License, version 3: see [LICENSE](LICENSE). You may use, share and change it, and anything you share that is built from it must stay under the same licence. The libraries it uses keep their own licences (FFmpeg and Qt under the LGPL, miniaudio, the Lucide icons and the fonts); the Windows download lists them in its `licenses` folder.
