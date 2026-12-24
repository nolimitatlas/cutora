.pragma library
// Text styles: fields as understood by Studio.set().
const texts = [
    { label: "Clean", style: { "text.text": "Clean", "text.font": "Poppins", "text.size": 0.075, "text.bold": true } },
    { label: "Title", style: { "text.text": "BIG TITLE", "text.font": "Anton", "text.size": 0.13, "text.bold": false, "text.letterSpacing": 0.02, animIn: "letters_rise" } },
    { label: "Outline", style: { "text.text": "Outline", "text.font": "Archivo Black", "text.size": 0.09, "text.bold": false, "text.strokeWidth": 0.14 } },
    { label: "Pop", style: { "text.text": "POP!", "text.font": "Luckiest Guy", "text.size": 0.12, "text.bold": false, "text.color": "#ffffd60a", "text.strokeWidth": 0.16, "text.shadowOpacity": 1, "text.shadowBlur": 0, "text.shadowDistance": 0.08, animIn: "pop" } },
    { label: "Lower third", style: { "text.text": "Name Surname", "text.font": "Montserrat", "text.size": 0.055, "text.bgOpacity": 0.85, "text.bgColor": "#ff17171a", "text.bgRadius": 0.12, "text.bgPadding": 0.45, x: -0.24, y: 0.34, animIn: "slide_right", animOut: "fade" } },
    { label: "Label", style: { "text.text": "New in", "text.font": "Poppins", "text.size": 0.05, "text.color": "#ff17171a", "text.bgOpacity": 1, "text.bgColor": "#ffffd60a", "text.bgRadius": 0.5, "text.bgPadding": 0.45, animIn: "pop" } },
    { label: "Neon", style: { "text.text": "neon", "text.font": "Pacifico", "text.size": 0.11, "text.bold": false, "text.color": "#ffffe9fb", "text.glow": 0.9, "text.glowColor": "#ffff2d9b", animIn: "fade", animLoop: "pulse" } },
    { label: "Sunset", style: { "text.text": "Sunset", "text.font": "Righteous", "text.size": 0.11, "text.bold": false, "text.color": "#ffffd65c", "text.color2": "#ffff4d6d", "text.shadowOpacity": 0.5 } },
    { label: "Elegant", style: { "text.text": "Elegant", "text.font": "Playfair Display", "text.size": 0.09, "text.bold": false, "text.italic": true, "text.letterSpacing": 0.01, animIn: "letters_rise", animOut: "fade" } },
    { label: "Note", style: { "text.text": "a little note", "text.font": "Caveat", "text.size": 0.09, "text.bold": true, animIn: "typewriter" } },
    { label: "Marker", style: { "text.text": "Marker", "text.font": "Permanent Marker", "text.size": 0.09, "text.bold": false, "text.color": "#ffffffff", "text.bgOpacity": 0.9, "text.bgColor": "#ffe4321f", "text.bgRadius": 0.05, "text.bgPadding": 0.25 } },
    { label: "Terminal", style: { "text.text": "> hello_world", "text.font": "Space Mono", "text.size": 0.055, "text.color": "#ff5dff9b", "text.bgOpacity": 0.8, "text.bgRadius": 0.1, animIn: "typewriter" } },
    { label: "Arcade", style: { "text.text": "LEVEL 1", "text.font": "Press Start 2P", "text.size": 0.06, "text.bold": false, "text.color": "#ff62e6ff", "text.shadowOpacity": 1, "text.shadowBlur": 0, "text.shadowDistance": 0.1, "text.shadowColor": "#ff3a2bff", animIn: "letters_jump" } },
    { label: "Comic", style: { "text.text": "BOOM", "text.font": "Bangers", "text.size": 0.14, "text.bold": false, "text.color": "#ffffef3e", "text.color2": "#ffff7a1a", "text.strokeWidth": 0.12, rotation: -6, animIn: "drop", animLoop: "jitter" } },
    { label: "Subtitle", style: { "text.text": "Subtitle text", "text.font": "Poppins", "text.size": 0.05, "text.bold": true, "text.strokeWidth": 0.12, y: 0.36 } }
]
texts.find(t => t.label === "Arcade").style.animIn = "letters_pop"

// Colour looks: the same settings the colour page edits.
const filterGroups = [
    { name: "Natural", looks: [
        { label: "Clear", look: { contrast: 0.12, vibrance: 0.22, highlights: -0.1, shadows: 0.1, sharpness: 0.2 } },
        { label: "Warm day", look: { temperature: 0.22, vibrance: 0.18, contrast: 0.06, highlights: -0.08 } },
        { label: "Cool air", look: { temperature: -0.2, tint: 0.03, contrast: 0.08, exposure: 0.04 } },
        { label: "Soft skin", look: { temperature: 0.08, shadows: 0.18, contrast: -0.08, hslOrangeLum: 0.18, hslOrangeSat: -0.12 } },
        { label: "Greenery", look: { hslGreenSat: 0.3, hslYellowHue: 0.25, hslGreenLum: 0.1, contrast: 0.08 } }
    ] },
    { name: "Film", looks: [
        { label: "Teal & amber", look: { contrast: 0.16, liftR: -0.05, liftG: 0.01, liftB: 0.07, gainR: 0.08, gainG: 0.02, gainB: -0.08, saturation: 0.05 } },
        { label: "Faded", look: { fade: 0.35, contrast: -0.08, saturation: -0.18, temperature: 0.06, grain: 0.15 } },
        { label: "Bleach", look: { saturation: -0.5, contrast: 0.4, highlights: 0.1, grain: 0.12 } },
        { label: "Night blue", look: { exposure: -0.12, temperature: -0.32, saturation: -0.15, contrast: 0.18, vignette: -0.3 } },
        { label: "Golden hour", look: { temperature: 0.4, tint: 0.05, exposure: 0.05, shadows: 0.12, vibrance: 0.15, vignette: -0.12 } }
    ] },
    { name: "Retro", looks: [
        { label: "Instant", look: { fade: 0.25, temperature: 0.18, tint: -0.06, contrast: 0.06, vignette: -0.3, liftB: 0.08 } },
        { label: "Slide '72", look: { contrast: 0.25, saturation: 0.2, temperature: 0.14, gammaR: 0.05, gammaB: -0.05, grain: 0.18 } },
        { label: "Magenta print", look: { tint: 0.24, fade: 0.2, saturation: -0.08, grain: 0.2 } },
        { label: "Dusty", look: { temperature: 0.26, saturation: -0.35, fade: 0.3, highlights: -0.15 } }
    ] },
    { name: "Black & white", looks: [
        { label: "Plain grey", look: { saturation: -1 } },
        { label: "Noir", look: { saturation: -1, contrast: 0.5, vignette: -0.4, grain: 0.2 } },
        { label: "Silver", look: { saturation: -1, contrast: 0.12, highlights: 0.2, shadows: 0.15 } },
        { label: "Sepia", look: { saturation: -1, gainR: 0.12, gainB: -0.16, liftR: 0.05, liftB: -0.05, fade: 0.1 } }
    ] },
    { name: "Strong", looks: [
        { label: "Vivid", look: { saturation: 0.35, contrast: 0.2, vibrance: 0.2 } },
        { label: "Candy", look: { saturation: 0.25, tint: 0.14, exposure: 0.08, fade: 0.12 } },
        { label: "Matrix", look: { tint: -0.35, contrast: 0.25, saturation: -0.2, exposure: -0.06 } },
        { label: "Cyber", look: { liftB: 0.16, liftR: 0.05, gainR: 0.1, gainG: -0.06, gainB: 0.08, contrast: 0.2, saturation: 0.18 } }
    ] }
]
const speedCurves = [
    { label: "Ramp up", points: [[0, 0.6], [0.45, 0.8], [0.6, 2.6], [1, 3]] },
    { label: "Ramp down", points: [[0, 3], [0.4, 2.6], [0.55, 0.8], [1, 0.6]] },
    { label: "Hero", points: [[0, 2.4], [0.35, 2.4], [0.45, 0.4], [0.65, 0.4], [0.75, 2.4], [1, 2.4]] },
    { label: "Montage", points: [[0, 0.7], [0.18, 3.4], [0.32, 0.6], [0.55, 0.6], [0.72, 3.4], [1, 0.7]] },
    { label: "Bullet", points: [[0, 4], [0.38, 4], [0.48, 0.25], [0.6, 0.25], [0.7, 4], [1, 4]] },
    { label: "Heartbeat", points: [[0, 1], [0.2, 2.5], [0.3, 0.7], [0.5, 2.5], [0.6, 0.7], [0.8, 2.5], [1, 1]] }
]
const blends = [["normal", "Normal"], ["multiply", "Multiply"], ["screen", "Screen"], ["overlay", "Overlay"], ["soft_light", "Soft light"], ["hard_light", "Hard light"], ["add", "Add"],
    ["darken", "Darken"], ["lighten", "Lighten"], ["color_dodge", "Colour dodge"], ["color_burn", "Colour burn"], ["difference", "Difference"], ["exclusion", "Exclusion"], ["color", "Colour"], ["luminosity", "Luminosity"]].map(b => ({ id: b[0], label: b[1] }))
