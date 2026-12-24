# Architecture

## Technology decision

**C++20, Qt 6.12 LTS (Qt Quick), QRhi for the GPU, FFmpeg for media, miniaudio for sound.**

The brief suggested Flutter with a native engine. Qt was chosen instead:

| Question | Flutter + native engine | Qt 6 |
|---|---|---|
| Getting engine frames on screen | A separate texture bridge for each platform (D3D11, SurfaceTexture, Metal) | The interface and the engine share one GPU device |
| Effects | Written per graphics API, or via a second GPU library | Written once; Qt compiles them for Direct3D, Metal, Vulkan and OpenGL ES |
| Languages | Dart, C++ and a binding layer | C++ and QML |
| Setup on this computer | Visual Studio C++ tools: admin rights and roughly 10 GB of 28 GB free | MinGW build: no admin rights, about 2.5 GB |
| Platforms | Windows, Android, iOS, macOS | Same |

Costs of this choice: QRhi has only limited compatibility guarantees, so the Qt version is pinned; and Qt is LGPL, which on iOS (static linking) means publishing source or relinkable object files. Qt 6.12 is the last version that supports Windows 10, which is why it is the right one to stay on.

## Layers

```
app/      QML interface + thin C++ controllers      (desktop now, mobile layout later)
engine/   everything that matters, no interface code
  model     project document, keyframes, JSON file format
  edit      editing operations and undo
  media     probing, decoding, thumbnails, waveforms
  analysis  camera shake, object tracking, cuts, beats, pauses, sound matching
  render    compositor, effects, text
  audio     mixer, time-stretch, DSP, output device
  export    encoder and muxer
cli/      cutora-cli: drives the engine without a window; used by the tests
effects/  one .frag + one manifest entry per effect or transition
```

## Key ideas

**The project is a value.** `Project` is a plain struct built from Qt's copy-on-write containers. Taking a snapshot costs almost nothing, so undo is a list of snapshots and background threads get their own immutable copy. No locks around the document, and no per-operation undo code to get wrong.

**One path for preview and export.** For a time *t*, `SceneBuilder` gathers the decoded pictures and `Compositor` draws them. The preview does this against the audio clock; the exporter does it frame by frame. The same applies to `AudioMixer`. What you see is what is exported.

**Time is an integer.** 705,600,000 ticks per second (a "flick") divides exactly by every common frame rate, including 23.976 and 59.94, and by 44.1 and 48 kHz. No drift from rounding.

**Every visual step is a full-screen pass.** Placement, rotation, masks and motion blur are computed per pixel from an inverse matrix, so there is no geometry to manage and all backends behave alike.

**Effects are data.** An effect is a fragment shader plus an entry in `effects.json` that lists its parameters. The interface builds its controls from that entry. Adding one needs no engine change.

**Audio speed is anchored to the timeline.** The time-stretcher reads its input position from the same speed curve as the video, so curves, reverse and pitch cannot drift out of sync.

**Large videos play from small copies.** `makeProxy` writes a 720p copy in the background. It is shown only while playing or scrubbing; a paused picture and every export read the original. When even that is too slow, the reader gives up catching up after 25 ms and shows an older picture, so sound and time never stall.

**Analyses are measurements, not edits.** Stabilisation stores the measured camera path in the cache and computes the correction while drawing, so the strength can be changed at any time. The other tools end in ordinary edits (splits, markers, keyframes) that can be undone in one step.

**The update check is optional and one-way.** `Updates` reads one public file over HTTPS, at most once a day, and sends nothing about the user. The address is set when building (`-DCUTORA_UPDATE_URL=…`); without it the feature is hidden. It never downloads or starts anything itself.

## Targets

| | Target |
|---|---|
| Preview | 1080p30 with two layers without dropped frames on the development laptop (i5-1035G7, Iris Plus, 8 GB) |
| Memory | Under 1 GB while editing 1080p |
| Export | Faster than real time for a simple 1080p30 edit |
| Installed size | Under 250 MB on desktop, without AI models |

## Licensing

Qt and FFmpeg are used under the LGPL as separate DLLs. The FFmpeg build is the LGPL variant, so it contains no x264 or x265; H.264 comes from the graphics driver, Windows Media Foundation or OpenH264. H.264, HEVC and AAC are patented in some countries, so commercial distribution needs a licensing check. Bundled fonts must be under the SIL Open Font License or Apache.
