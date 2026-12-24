.pragma library
// Canvas shapes and frame rates offered throughout the app.
const canvases = [
    { id: "16:9", label: "16:9", w: 1920, h: 1080, hint: "YouTube, TV" },
    { id: "9:16", label: "9:16", w: 1080, h: 1920, hint: "TikTok, Reels, Shorts" },
    { id: "1:1", label: "1:1", w: 1080, h: 1080, hint: "Instagram post" },
    { id: "4:5", label: "4:5", w: 1080, h: 1350, hint: "Instagram portrait" },
    { id: "4:3", label: "4:3", w: 1440, h: 1080, hint: "Classic" },
    { id: "21:9", label: "21:9", w: 2560, h: 1080, hint: "Cinema" }
]
const rates = [
    { id: "24000/1001", label: "23.976" }, { id: "24/1", label: "24" }, { id: "25/1", label: "25" }, { id: "30000/1001", label: "29.97" },
    { id: "30/1", label: "30" }, { id: "50/1", label: "50" }, { id: "60000/1001", label: "59.94" }, { id: "60/1", label: "60" }, { id: "120/1", label: "120" }
]
function rateId(fps) {
    let best = "30/1", d = 1
    for (const r of rates) { const [n, k] = r.id.split("/"); if (Math.abs(n / k - fps) < d) { d = Math.abs(n / k - fps); best = r.id } }
    return best
}
function ratioId(w, h) {
    for (const c of canvases) if (Math.abs(c.w / c.h - w / h) < 0.005) return c.id
    return "custom"
}
