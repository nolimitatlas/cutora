"""Makes the app icons from assets/brand/icon-source.png (the logo on a rounded square, on black).

    make_app_icon.py   (needs Pillow)

- assets/brand/icon.png: the rounded square with the black around it made transparent, 1024 px.
- ios/Assets.xcassets: the iPhone and iPad icon, square; iOS rounds the corners.
- android/res/mipmap-*: Android launcher icons. An adaptive icon (Android 8 and later) is two layers that
  each launcher crops to its own shape (circle, squircle...), keeping only the middle 66 of 108 units
  safe; the logo is placed inside that, on the square's own dark colour, so nothing is cut off.
"""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter

root = Path(__file__).resolve().parent.parent
src = Image.open(root / "assets/brand/icon-source.png").convert("RGB")
w, h = src.size

# The background is the black connected to the image's edges.
bw = src.convert("L").point(lambda v: 255 if v > 4 else 0)  # the black has a little noise
for corner in ((0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1)):
    if bw.getpixel(corner) == 0:
        ImageDraw.floodfill(bw, corner, 128)
mask = bw.point(lambda v: 0 if v == 128 else 255).filter(ImageFilter.GaussianBlur(0.8))
icon = src.copy()
icon.putalpha(mask)
bbox = mask.point(lambda v: 255 if v > 8 else 0).getbbox()
icon = icon.crop(bbox)
side = max(icon.size)
square = Image.new("RGBA", (side, side), (0, 0, 0, 0))
square.paste(icon, ((side - icon.width) // 2, (side - icon.height) // 2))
square.resize((1024, 1024), Image.LANCZOS).save(root / "assets/brand/icon.png")

# Adaptive layers: the inside of the square, without its glowing rim, faded into the square's colour.
inner = 0.09  # of the square's size: the rim and its glow
x0, y0, x1, y1 = bbox
k = round((x1 - x0) * inner)
inside = src.crop((x0 + k, y0 + k, x1 - k, y1 - k))
edge = [inside.getpixel((x, y)) for x in range(0, inside.width, 8) for y in (2, inside.height - 3)]
edge += [inside.getpixel((x, y)) for y in range(0, inside.height, 8) for x in (2, inside.width - 3)]
edge.sort(key=sum)
colour = edge[len(edge) // 2]
fade = Image.new("L", inside.size, 0)
m = round(inside.width * 0.08)
ImageDraw.Draw(fade).rounded_rectangle((m, m, inside.width - m, inside.height - m), m * 2, fill=255)
fade = fade.filter(ImageFilter.GaussianBlur(m * 0.6))
inside.putalpha(fade)

res = root / "android/res"
for name, dpi in (("mdpi", 1), ("hdpi", 1.5), ("xhdpi", 2), ("xxhdpi", 3), ("xxxhdpi", 4)):
    d = res / f"mipmap-{name}"
    d.mkdir(parents=True, exist_ok=True)
    full = round(108 * dpi)
    fg = Image.new("RGBA", (full, full), (0, 0, 0, 0))
    logo = round(full * 0.60)  # the logo's dark square; its contents stay inside the safe middle
    fg.alpha_composite(inside.resize((logo, logo), Image.LANCZOS), ((full - logo) // 2, (full - logo) // 2))
    fg.save(d / "ic_launcher_foreground.png")
    square.resize((round(48 * dpi),) * 2, Image.LANCZOS).save(d / "ic_launcher.png")  # before Android 8
(res / "values").mkdir(parents=True, exist_ok=True)
(res / "values/ic_launcher_background.xml").write_text(
    '<?xml version="1.0" encoding="utf-8"?>\n<resources>\n'
    f'    <color name="ic_launcher_background">#{colour[0]:02x}{colour[1]:02x}{colour[2]:02x}</color>\n</resources>\n')
(res / "mipmap-anydpi-v26").mkdir(parents=True, exist_ok=True)
(res / "mipmap-anydpi-v26/ic_launcher.xml").write_text(
    '<?xml version="1.0" encoding="utf-8"?>\n'
    '<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">\n'
    '    <background android:drawable="@color/ic_launcher_background"/>\n'
    '    <foreground android:drawable="@mipmap/ic_launcher_foreground"/>\n'
    '</adaptive-icon>\n')
print("background colour", colour, "icon box", bbox)

# iOS: one opaque 1024 px square; the system rounds its corners itself.
ios = root / "ios/Assets.xcassets/AppIcon.appiconset"
ios.mkdir(parents=True, exist_ok=True)
flat = Image.new("RGBA", (1024, 1024), colour + (255,))
logo = round(1024 * 0.92)
flat.alpha_composite(inside.resize((logo, logo), Image.LANCZOS), ((1024 - logo) // 2, (1024 - logo) // 2))
flat.convert("RGB").save(ios / "icon-1024.png")
(ios / "Contents.json").write_text('{\n  "images" : [ { "filename" : "icon-1024.png", "idiom" : "universal", "platform" : "ios", "size" : "1024x1024" } ],\n'
                                   '  "info" : { "author" : "xcode", "version" : 1 }\n}\n')
(root / "ios/Assets.xcassets/Contents.json").write_text('{\n  "info" : { "author" : "xcode", "version" : 1 }\n}\n')
