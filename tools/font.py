#!/usr/bin/python3
"""Bake only the glyphs needed by the dashboard, using the build host."""

from PIL import Image, ImageDraw, ImageFont

font = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
sizes = {
    "small": (11, " %./0123456789:ABCDEFGHIJKLMNOPQRSTUVWXYZhsx-"),
    "body": (12, " %./0123456789:ABCDEFGHIJKLMNOPQRSTUVWXYZhsx-"),
    "clockface": (13, "0123456789:"),
    "heading": (15, " .-0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ%"),
    "large": (23, "-.0123456789"),
}
bitmap = bytearray()
for name, (size, letters) in sizes.items():
    face = ImageFont.truetype(font, size, layout_engine=ImageFont.Layout.BASIC)
    print(f"static const struct glyph {name}[128] = {{")
    for c in letters:
        x, y, right, bottom = face.getbbox(c, anchor="ls")
        width, height = right - x, bottom - y
        advance = round(face.getlength(c))
        print(f"    ['{c}'] = {{{len(bitmap)}, {x}, {y}, {width}, {height}, {advance}}},")
        if width and height:
            image = Image.new("L", (width, height))
            ImageDraw.Draw(image).text((-x, -y), c, 255, font=face, anchor="ls")
            bitmap.extend(image.tobytes())
    print("};")

assert len(bitmap) < 65536
print("static const uint8_t coverage[] = {")
for i in range(0, len(bitmap), 24):
    print("    " + ",".join(map(str, bitmap[i:i+24])) + ",")
print("};")
