# Progress

Last updated: 24 December 2026. Version 0.1.0, not yet released.

## Phases

| Phase | State |
|---|---|
| 1 Research | Done: [RESEARCH.md](RESEARCH.md), comparison and roadmap below |
| 2 Setup | Done for Windows, without admin rights |
| 3 Functional desktop editor | Done: import, edit, save, reopen, export, each tested through the real window |
| 4 Advanced editing | Mostly done; see "Next" |
| 5 Assets | Started: effects, transitions, filters, text styles. No sound effects yet |
| 6 Local AI | Not started |
| 7 Mobile | Not started |
| 8 Optimisation | Playback done, export speed not yet |
| 9 Packaging | Started: a portable Windows zip (`tools/package_windows.sh`, 90 MB, 243 MB unpacked). No installer, not code-signed |

## Compared with CapCut on the desktop

What CapCut charges for is taken from [RESEARCH.md](RESEARCH.md), which also gives sources and how certain they are. "Not checked" means the research did not settle it.

| | CapCut | Cutora today |
|---|---|---|
| Object tracking | Paid (camera tracking) | Yes |
| Noise reduction, voice enhancement | Paid | Yes, simple versions |
| 4K and 60 fps export | 4K probably paid, 60 fps unclear | Yes |
| Automatic captions | Paid | Not yet; importing and exporting SRT works |
| Background removal, automatic reframing | Paid by use | Not yet; removing one colour works |
| Colour wheels, curves, HSL, LUT | Price not checked | Yes |
| Stabilisation, scene splitting, beat marks, pause removal, matching by sound | Price not checked | Yes |
| Templates, stock music, sound effects | Large online library | Text styles and filters only |
| Phones | Yes | Not yet |

## Next

1. Phase 4: mask handles on the picture.
2. Phase 5: sound effects made for Cutora, more templates, saving own text styles.
3. Phase 6: captions with whisper.cpp first, as an optional download.
4. Phase 9: an installer, and code signing so Windows stops warning about an unknown publisher.
5. Phase 7: Android. iOS can be prepared here, but building and testing it needs a Mac.

## How it is tested

`tools/test.sh` builds everything and runs 11 suites. Two of them drive the real window with mouse and keyboard. Media tests use generated videos in which every picture shows its own number, so a wrong frame is always noticed. The analyses are checked against movements, cuts and beats that are known exactly.

`tests/perf.cpp` measures playback in the real window, on the development laptop (i5-1035G7, Iris Plus, 8 GB):

| 30 fps project | Before | Now |
|---|---|---|
| 1080p | 26 | 30 |
| 1080p, layers and effects | 27 | 30 |
| 4K, right after importing | 14 | 14–30 |
| 4K, layers, right after importing | 0.2 | 9–19 |
| 4K with preview copy | – | 30 |
| 4K, layers, with preview copy | – | 28 |

A preview copy takes slightly longer to make than the video lasts (9.2 s for 8 s of 4K).

## Known limitations

- Colour emoji are drawn as outlines in one colour.
- 1-D LUTs and LUTs with a custom input range are refused.
- Glow stops at the edge of a clip.
- Playback at other speeds than 1× is silent.
- Stabilisation corrects movement, turning and zoom, but not the bending of rolling-shutter footage.
- Object tracking needs visible detail. It stops when the object is covered or changes strongly.
- Beat marks suit music with a clear, fairly steady beat.
- Without a graphics encoder, H.264 is encoded by OpenH264, which looks a little worse at the same size.

## Not verified yet

Sound through real speakers, microphone recording, full-screen preview, HDR footage, projects longer than a few minutes, computers other than the development laptop. Stabilisation and tracking were tested with generated footage only.

## Changes to bundled libraries

- miniaudio 0.11.22 has one change, marked "Cutora patch" in `third_party/miniaudio/miniaudio.h`. It undid a COM initialisation even when that had failed. On Qt's main thread, where COM is already single-threaded, this ended COM and unloaded the Windows sound DLL, crashing Cutora at start whenever a real sound card was used. `tst_audio realDeviceKeepsCom` crashes without the change.
