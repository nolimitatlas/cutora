# Phase 1 research

Gathered 24 December 2026. This file records what was found, how reliable it is, and what Cutora does about it.

## What was and was not inspected

- Read: CapCut's own help and tutorial pages, news coverage, Trustpilot reviews, third-party reviews, Qt and FFmpeg documentation.
- **Not done:** no videos were watched (no video tool was available), CapCut itself was not installed or run, and Reddit threads were only seen through articles that quote them. Interface details below come from written guides, not from screenshots.
- Many "CapCut versus X" pages are published by competitors. Claims that rest only on those are marked *(competitor source)*.

## CapCut today

**Desktop layout** ([CapCut desktop guide](https://www.capcut.com/resource/capcut-desktop-tutorial)). Four zones: media and tools top left (Media, Audio, Text, Captions, Effects, Transitions, Filters, Stickers), player top centre, inspector top right, multitrack timeline across the bottom. The top bar holds the project name, shortcuts and Export. Inspector controls appear once a clip is selected.

**Mobile layout** ([Storyblocks guide](https://www.storyblocks.com/resources/tutorials/how-to-use-capcut)). The bottom toolbar depends on context: global tools (audio, text, effects) with nothing selected, clip tools (split, speed, volume) with a clip selected.

**Shortcuts** from the same desktop guide: Space, J/K/L, Ctrl+B split, Q/W ripple-trim left/right, Delete, Ctrl+Shift+D delete and close gap, P main-track magnet, N snapping, Ctrl+T text, Ctrl+I import, Ctrl+E export, Shift+Z fit. Cutora uses these as its defaults.

**Prices** (US web, November 2026): Pro $19.99 a month or $179.99 a year. The yearly price was [$77 until 20 February 2026](https://piunikaweb.com/2026/01/27/capcut-pro-price-increase-100-dollars-outage/).

### What costs money

| Feature | CapCut status | Confidence |
|---|---|---|
| Auto captions | Pro ([CapCut help](https://www.capcut.com/help/capcut-standard-vs-pro)) | High |
| Camera tracking | Pro (same page) | High |
| Noise reduction, loudness | Standard or above (same page) | High |
| Enhance voice, filler-word removal, some caption styles, effects and fonts | Pro badge (desktop guide) | High |
| Background removal, auto reframe, transcript editing | AI credits (desktop guide) | High |
| 4K export | Pro on most pages, one says "may face limits" *(competitor source)* | Medium |
| 60 fps export | Reports conflict: listed as Pro, but seen unlocked on a free web account *(competitor source)* | Low |
| Extract audio | One user report of it becoming Pro *(competitor source)* | Low |

### What people like

Fast to learn, good templates, quick results for short vertical video, AI tools within reach of beginners.

### What people complain about

From [Trustpilot, November and December 2026](https://www.trustpilot.com/review/www.capcut.com?page=2), and the price-rise article above:

1. Paid items can be placed freely and are only refused at export, after hours of work.
2. Features that used to be free are now paid or metered.
3. Crashes, freezes, slow pause and laggy timelines.
4. "Media lost" messages and clips disappearing.
5. Server outages broke a desktop editor, and saved presets vanished.
6. Bulk changes ("apply all") that are hard to undo.
7. Timelines cannot be copied between projects.

## Other editors

| | Strength | Weakness for our audience |
|---|---|---|
| DaVinci Resolve | Best free tier, colour and audio | Steep learning curve, heavy on weak hardware |
| VN | Free, no watermark, simple | Fewer effects; Pro tier for unlimited projects and AI credits |
| Filmora | Approachable, large asset library | Free version watermarks exports |
| Premiere Pro | Industry standard | Subscription only |
| Shotcut, Kdenlive | Free and open | Interfaces less approachable than CapCut |

## Trends to support

- **Transitions** ([CapCut](https://www.capcut.com/help/capcut-transitions)): speed-ramp or velocity edits, beat sync, glitch and RGB split, cinematic fade and zoom, swipe and spin camera moves, slow motion with blur.
- **Captions** ([Blitzcut](https://blitzcutai.com/blog/tiktok-caption-trends-2026), *vendor*): one to three words at a time, bold sans-serif such as Montserrat, white or yellow with a black outline, one highlighted word, lower-middle third, subtle pop or fade.

## Where Cutora can be better

| CapCut problem | Cutora's answer |
|---|---|
| Paywall at export | Nothing is paid, so nothing can block an export |
| Server outages stop editing | No account and no server; everything runs locally |
| Lost presets and media | Presets are local files; originals are never touched; relinking uses name and size |
| Hard-to-undo bulk edits | Every edit, however large, is one undo step |
| Transitions change timing | Transitions use spare footage around the cut, so nothing after them moves |
| Crashes lose work | Autosave after edits, plus a recovery copy |
| Lag on weak machines | Preview resolution adapts, proxies, bounded caches |
| Preview differs from export | Both use the same renderer and the same audio mixer |
