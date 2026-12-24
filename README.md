# Cutora

A free video editor for Windows. No account, no watermark, no subscription, and nothing is sent anywhere: all editing and exporting happens on your own computer.

Cutora is at version 0.1.0 and has not been released yet. Phone versions (Android, iOS) do not exist yet. See [docs/PROGRESS.md](docs/PROGRESS.md) for what works, what does not, and what comes next.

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

## Building from source

Cutora is C++20 with Qt 6 and FFmpeg. On Windows, without admin rights:

```sh
python tools/setup_windows.py   # downloads Qt, MinGW, CMake, Ninja and FFmpeg into ~/cutora-tools
. tools/env.sh && cmake -S . -B build -G Ninja
bash tools/build.sh             # builds into build/
bash tools/test.sh              # makes test media and runs every test suite
bash tools/package_windows.sh   # makes dist/Cutora-VERSION-windows-x64.zip
```

How the code is organised: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). Effects and their settings: [docs/EFFECTS.md](docs/EFFECTS.md).

## Licence

Cutora is free software under the GNU General Public License, version 3: see [LICENSE](LICENSE). You may use, share and change it, and anything you share that is built from it must stay under the same licence. The libraries it uses keep their own licences (FFmpeg and Qt under the LGPL, miniaudio, the Lucide icons and the fonts); the Windows download lists them in its `licenses` folder.
