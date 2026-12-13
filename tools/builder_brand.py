"""Geometric fish mark and header for the installer. No original game artwork."""
from PIL import Image, ImageDraw

NAVY = "#072d46"
DEEP = "#074465"
SEA = "#007570"
INK = "#112f42"
MUTED = "#486578"
GOLD = "#ffbc53"


def fish(draw, x, y, width, fill, eye=NAVY):
    def pt(u, v):
        return round(x + u * width), round(y + v * width)

    draw.polygon([pt(.6, 0), pt(1, -.24), pt(.94, 0), pt(1, .24)], fill)
    draw.polygon([pt(.24, -.16), pt(.34, -.32), pt(.61, -.19)], fill)
    draw.ellipse([pt(0, -.225), pt(.77, .225)], fill)
    draw.ellipse([pt(.135, -.09), pt(.218, -.007)], eye)


def icon_image():
    image = Image.new("RGBA", (512, 512))
    draw = ImageDraw.Draw(image)
    draw.rounded_rectangle((0, 0, 511, 511), radius=116, fill=NAVY)
    draw.ellipse((76, 107, 123, 154), fill="#72ddd7")
    draw.ellipse((137, 61, 167, 91), fill="#72ddd7")
    fish(draw, 54, 280, 404, GOLD)
    return image.resize((128, 128), Image.Resampling.LANCZOS)


def header_image(width, height):
    # Right-aligned illustration behind the window heading.
    scale = height * 3 / 115
    w, h = width * 3, height * 3
    image = Image.new("RGB", (w, h), NAVY)
    pen = ImageDraw.Draw(image)
    for x, y, size, color in [(235, 37, 370, "#0a3854"), (159, 70, 254, DEEP)]:
        pen.ellipse((w - x * scale, y * scale, w + (size - x) * scale, (y + size) * scale), color)
    for x, y, size, color in [(192, 48, 81, GOLD), (110, 81, 53, "#68dfcb"),
                               (71, 34, 34, "#38afa9")]:
        fish(pen, w - x * scale, y * scale, size * scale, color)
    for x, y, size in [(218, 43, 3), (231, 24, 5), (138, 88, 3), (151, 75, 2)]:
        cx, cy, r = w - x * scale, y * scale, size * scale
        pen.ellipse((cx-r, cy-r, cx+r, cy+r), outline="#66ced0", width=round(scale * 1.4))
    return image.resize((width, height), Image.Resampling.LANCZOS)
