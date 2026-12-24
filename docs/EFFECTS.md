# Adding an effect or transition

An effect is one fragment shader in `effects/shaders/` and one entry in `effects/effects.json`. No engine or interface code changes: the controls, the browser tile and the keyframes come from the entry.

Copy the entry and shader of a similar effect and adjust them. Transitions work the same way but receive two pictures and a progress value from 0 to 1.

Rules:

- Colours are premultiplied by alpha, on the way in and out.
- Sizes are relative to the picture height, never in pixels. Preview and export have different resolutions and must look the same.
- Anything random must be derived from the time and the seed that are passed in, so that every rendering gives the same picture.
- With its strength at zero an effect must leave the picture unchanged.

`tst_render` draws every listed effect and fails if one does nothing, does not compile or leaves the valid range.
