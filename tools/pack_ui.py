"""Compile the Deluxe strings and XMB artwork from local resources."""
import argparse
from io import BytesIO
from pathlib import Path

import textwrap
import struct
from PIL import Image

from pack_art import PSP, SEQUENCES, read_archive, sprite, installed_package, scaled
from reef import background, resources, reef_data
from localize import LANGUAGES, language_data
from catalog_saf import xml_root


def compile_strings(archive, package=None):
    """Keep game text in the user-generated package, along with the original art."""
    data = bytearray(b"FFT3")
    xbox = resources(package)

    def add(s, width):
        payload = s.encode("ascii", "replace")
        if len(payload) >= width:
            raise ValueError(f"Cannot fit {s!r} in {width} bytes")
        data.extend(payload.ljust(width, b"\0"))

    def text(n):
        return "\n".join(line.strip() for line in n.get("string", "").split("\\n"))

    def strings(path):
        return {n.get("name"): text(n)
                for n in xml_root(archive["config/" + path + ".xml"].data).iter() if n.get("name")}

    facts = xml_root(archive["config/tooltips/funfacts.xml"].data)
    if len(facts) != 51:
        raise ValueError("Unexpected number of fun facts")
    for n in facts:
        add(textwrap.fill(n.get("string").replace("screen savers","aquarium scenes"), width=52), 256)
    ranks = strings("gamestrings")
    for i in range(21):
        add(ranks[f"rankString{i}"], 32)
    add(strings("credits")["col1"], 256)
    add(strings("credits")["col2"], 256)
    # Keep each FFT3 win record at 512 bytes. Older banks have zeroes
    # after the help paragraph, so the PSP can use its short fallback.
    menu = xml_root(archive["config/mainmenu.xml"].data)
    win = strings("gamewon")
    for body, helper, banner in (("helpText", "newGameHelper", "congrat"),
                                 ("timedText", "timedGameHelper", "timedMode")):
        add(win[body].replace("screen savers","aquarium scenes"), 320)
        add(text(menu.find(f".//group[@name='{helper}']/text")), 112)
        add(win[banner], 80)
    for i in range(6):
        add(ranks[f"saverName{i}"], 32)
    data.extend(reef_data(archive,xbox))
    data.extend(struct.pack("<I",len(LANGUAGES) if xbox else 0))
    if xbox:
        for code in LANGUAGES:
            data.extend(language_data(xbox,code))
    return bytes(data)


def compile_icon(archive):
    """Keep the original logo's proportions and fit the XMB tile to its edges."""
    logo = sprite(archive, 'resources/menus/logo.png')
    # The Windows menu adds a diffuse shadow with stray coloured pixels.
    # Remove it before sampling so those colours cannot bleed into the edge.
    mask = logo.getchannel("A").point(lambda a: (a - 160) * 3)
    # The XMB pulses the PNG rectangle, even where its pixels are clear.
    # Size it from the solid logo so the edge of a shadow cannot enlarge it.
    bounds = mask.point(lambda a: 255 if a >= 192 else 0).getbbox()
    if not bounds:
        raise ValueError("The game logo has no visible pixels")
    logo.putalpha(mask)
    logo = logo.crop(bounds)
    logo.thumbnail((144, 80), Image.Resampling.LANCZOS)
    # Clear faint ringing from the filter, retaining antialiased edges.
    logo.putalpha(logo.getchannel("A").point(lambda a: 0 if a < 16 else a))
    icon = Image.new("RGBA", logo.size)
    icon.alpha_composite(logo)
    out = BytesIO()
    icon.save(out, format='PNG', optimize=True)
    return out.getvalue()


def compile_save_icon(icon_png):
    """Saved Data Utility stretches icons to 144 by 80, unlike the Game menu."""
    canvas = Image.new("RGBA", (144, 80))
    with Image.open(BytesIO(icon_png)) as logo:
        canvas.alpha_composite(logo, ((canvas.width - logo.width)//2, (canvas.height - logo.height)//2))
    out = BytesIO()
    canvas.save(out, format="PNG", optimize=True)
    return out.getvalue()


def compile_xmb_background(archive):
    """Render one Starfish reef scene behind the PSP's own icon and label."""
    # Leave open water across the centre for the XMB. Use the same Deluxe
    # resources for both editions so the launcher works without Xbox art.
    scene = background(archive, {}, "starfish").crop((0, 47, 480, 319))
    fish = sprite(archive, "resources/" + SEQUENCES["ANGEL"][0].format(1))
    scene.alpha_composite(scaled(fish, .88, .88), (320, 145))
    bubble = sprite(archive, "resources/fx/bubbleparticle0.png")
    for x, y, size in ((317, 182, 6), (306, 169, 10), (310, 155, 5)):
        scene.alpha_composite(bubble.resize((size, size), Image.Resampling.LANCZOS), (x, y))
    out = BytesIO()
    scene.save(out, format="PNG", optimize=True)
    return out.getvalue()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('destination', type=Path)
    parser.add_argument('--xbla', type=Path)
    parser.add_argument('--windows-only', action='store_true')
    args = parser.parse_args()
    gen = PSP / "generated"
    gen.mkdir(exist_ok=True)
    args.destination.mkdir(exist_ok=True, parents=True)
    archive = read_archive()
    package = None if args.windows_only else args.xbla or installed_package()
    (args.destination / 'type.bin').write_bytes(compile_strings(archive,package))
    icon = compile_icon(archive)
    (gen / 'ICON0.PNG').write_bytes(icon)
    (gen / 'SAVEICON.PNG').write_bytes(compile_save_icon(icon))
    (gen / 'PIC1.PNG').write_bytes(compile_xmb_background(archive))
    print("Deluxe screen text, XMB icon and reef background built from FFArchive.saf")


if __name__ == '__main__':
    main()
