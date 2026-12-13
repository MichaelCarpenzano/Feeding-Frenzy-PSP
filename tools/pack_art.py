"""Pack the campaign as linear PSP GU_PSM_4444 textures. Requires Pillow and NumPy."""

import argparse
from io import BytesIO
import os
from pathlib import Path
import re
import struct
import sys
from xml.etree import ElementTree

import numpy as np
from PIL import Image


PSP = Path(__file__).resolve().parents[1] / "psp"
from catalog_saf import normalized, read_archive

SIZE = 512
BUTTON_SCALE = 272 / 480
# Same page order as BackdropId. Big Ridge occupies four consecutive pages.
SCENES = ("sunkentreasure", "starfish", "potterycave", "deepsea", "lostcity", "bigridge")
SWIMS = {
    "ANGEL": ("angelfish", 15), "MINNOW": ("brineshrimp", 15),
    "SURGEON": ("surgeonfish", 14), "LION": ("lion", 14),
    "ANGLER": ("angler", 15), "JD": ("johndory", 15), "ORCA": ("orca", 15),
    "BARRACUDA": ("barracuda", 14), "MARLIN": ("marlin", 15),
    "PARROT": ("parrot", 14), "PUFFER": ("pufferfish", 15), "SHARK": ("shark", 14),
    "TUNA": ("tuna", 15), "MERMAID": ("mermaid", 20),
}
SEQUENCES = {
    **{name: (f"{folder}/swim/swim_cycle.{{}}.jpg", count)
       for name, (folder, count) in SWIMS.items()},
    "JELLY": ("jellyfish/jelly.{}.jpg", 15),
    "MINE": ("mine/mine0.jpg", 1),
    "OYSTER": ("oyster/open.{}.jpg", 5),
    "PEARL": ("oyster/pearl.jpg", 1),
    "BLACK_PEARL": ("oyster/blackpearl.jpg", 1),
    "2X": ("bonus/2xbubble1.jpg", 1),
    "FURY": ("bonus/furybubble1.png", 1),
    "LIFE": ("bonus/fishbubble1.png", 1),
    "SHIELD": ("bonus/shieldbubble1.png", 1),
    "SPEED": ("bonus/speedbubble1.jpg", 1),
    "STAR": ("bonus/starbubble1.png", 1),
    "STUN": ("bonus/stunbubble1.png", 1),
    "TIME": ("bonus/timebubble1.jpg", 1),
    "MYSTERY": ("bonus/mysterybubble1.jpg", 1),
    "PUFF": ("pufferfish/puff/puff_cycle.{}.jpg", 6),
    "EXPLODE": ("mine/explode.{}.jpg", 5),
}


def installed_package():
    base = os.environ.get("LOCALAPPDATA")
    if base:
        folder = Path(base) / "Programs/Xenia-Canary/games/Feeding Frenzy/584107F1/000D0000"
        return next(iter(sorted(folder.glob("F2727*"))), None)


def xbox_images(package, bundle, extent, wanted):
    """Read selected files from one of the two XPR2 bundles in 584107F1."""
    with package.open("rb") as f:
        if f.read(4) != b"LIVE":
            raise ValueError("Expected a LIVE package")
        f.seek(0xC000)
        entries = [f.read(64) for _ in range(64)]
        entry = next((e for e in entries if e[:40].rstrip(b"\0") == bundle.encode("ascii")), None)
        if not entry or not entry[40] & 0x40:
            raise ValueError(f"Expected contiguous {bundle} in the first file table")
        first = int.from_bytes(entry[47:50], "little")
        length = int.from_bytes(entry[52:56], "big")
        if (first, length) != extent:
            raise ValueError("Unrecognized LIVE layout. Use --windows-only for this installation")
        data = bytearray()
        for block in range(first, first + (length + 4095) // 4096):
            # Both extents are entirely beyond the first level-1 hash table.
            f.seek((12 + block + block // 170 + 1) * 4096)
            data.extend(f.read(4096))
    if len(data) < length:
        raise ValueError(f"Truncated {bundle}")
    magic, size, _, count = struct.unpack_from(">4sIII", data)
    if magic != b"XPR2" or size + 12 != length or 16 + 16 * count > length:
        raise ValueError(f"Invalid {bundle}")
    images = {}
    for i in range(count):
        kind, start, n, name = struct.unpack_from(">4sIII", data, 16 + i * 16)
        key = normalized(data[12 + name:data.index(0, 12 + name, length)].decode("ascii"))
        if kind == b"USER" and (key in wanted if wanted is not None else n and key.startswith(
                ("resources/backdrops/", "resources/splash/", "config/stages/", "localisation/",
                 "config/credits", "resources/menus/infotext14_", "resources/hud/textfont_",
                 "resources/hud/hudbg", "resources/hud/digifont_figs.",
                 "resources/hud/frenzyfontwhite_figs.", "resources/hud/growmetermarkerflipy."))):
            if key in images or not n or start + n > size:
                raise ValueError(f"Invalid {bundle} member: {key}")
            images[key] = data[12 + start:12 + start + n]
    if wanted is not None and (missing := set(wanted) - images.keys()):
        raise ValueError(f"Missing images in {bundle}: " + ", ".join(sorted(missing)))
    return images


def award_images(package):
    """Reserve the same transparent slots for builds without the Xbox artwork."""
    icons = [f"resources/achievements/ach_{i:02}.png" for i in range(1, 13)]
    shells = [f"resources/menus/genericbutton{state}.png" for state in ("normal", "high")]
    border = "resources/menus/infoframe.png"
    popup = "resources/menus/popupbg.png"
    paths = set(icons + shells + [border, popup])
    images = xbox_images(package, "resources.xpr", (848, 11984908), paths) if package else {}

    def frame(path, size, scale):
        if not package:
            return Image.new("RGBA", tuple(round(n * scale) for n in size))
        with Image.open(BytesIO(images[path])) as src:
            if src.format != "PNG" or src.mode != "RGBA" or src.size != size:
                raise ValueError(f"Unexpected Xbox menu artwork: {path}")
            return scaled(src, scale, scale)

    return {
        "AWARD_ICON": [frame(path, (64, 64), .75) for path in icons],
        "RESULT_BUTTON": [frame(path, (187, 66), BUTTON_SCALE) for path in shells],
        # Both use the original opacity and the same slots in either build.
        "GUIDE_BG": [frame(popup, (590, 391), .6)],
        "RESULT_FRAME": [frame(border, (556, 447), .5)],
    }


def sprite(archive, path):
    path = normalized(path)
    with Image.open(BytesIO(archive[path].data)) as src:
        rgba = src.convert("RGBA")
    if path.endswith(".jpg"):
        folder, base = path[:-4].rsplit("/", 1)
        with Image.open(BytesIO(archive[f"{folder}/_{base}.png"].data)) as mask:
            # The rock masks are indexed, mine masks are RGB, and minnows use alpha.
            if mask.mode not in ("L", "P", "RGB", "RGBA"):
                raise ValueError(f"Unexpected mask for {path}")
            # _infoframe.png is an indexed matte with white transparent pixels
            # (PNG tRNS). Other indexed mattes, e.g. _popupbg.png, use luminance.
            if mask.mode == "RGBA" or "transparency" in mask.info:
                alpha = mask.convert("RGBA").getchannel("A")
            else:
                alpha = mask.convert("L")
            if path == "resources/backdrops/lostcity/mg.jpg" and alpha.size == (680, 191):
                # The JPEG only covers the upper left of this larger matte.
                alpha = alpha.crop((0, 0, 620, 153))
            if alpha.size != rgba.size:
                raise ValueError(f"Mismatched mask for {path}")
            rgba.putalpha(alpha)
    return rgba


def scaled(image, sx=0.6, sy=0.6):
    if sx < 0:
        image = image.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
    if sy < 0:
        image = image.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
    size = round(image.width * abs(sx)), round(image.height * abs(sy))
    return image.resize(size, Image.Resampling.LANCZOS)


def pixels4444(rgba, dither=False):
    # Ordered rounding reduces bands in the large water gradient.
    values = rgba.astype(np.uint16)
    if dither:
        matrix = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]], np.uint16)
        h, w = values.shape[:2]
        values[..., :3] += np.tile(matrix, ((h+3) // 4, (w+3) // 4))[:h, :w, None]
        values[..., 3] += 8
    else:
        values += 8
    r, g, b, a = (values // 17).transpose(2, 0, 1)
    return (r | g << 4 | b << 8 | a << 12).astype("<u2")


def pack4444(rgba, dither=False):
    """The UI compiler also uses this conversion for its separate font page."""
    return pixels4444(rgba, dither).tobytes()


class Page:
    """Maximal free rectangles, including the unused side of a Big Ridge tile."""

    def __init__(self, scene=None):
        self.data = np.zeros((SIZE, SIZE), dtype="<u2")
        if scene is None:
            self.free = [(0, 0, SIZE, SIZE)]
        else:
            h, w = scene.shape
            self.data[:h, :w] = scene
            self.free = [(0, h, SIZE, SIZE-h)]
            if w < SIZE:
                self.free.append((w, 0, SIZE-w, SIZE))

    def reserve(self, width, height):
        fits = [r for r in self.free if r[2] >= width and r[3] >= height]
        if not fits:
            return None

        def waste(rect):
            dx, dy = rect[2]-width, rect[3]-height
            return min(dx, dy), max(dx, dy)

        x, y, _, _ = min(fits, key=waste)
        # Split every free region touched by this allocation. Regions can
        # overlap, so retain only those not contained in another region.
        pieces = []
        for left, top, w, h in self.free:
            right, bottom = left+w, top+h
            if right <= x or bottom <= y or x+width <= left or y+height <= top:
                pieces.append((left, top, w, h))
                continue
            if left < x:
                pieces.append((left, top, x-left, h))
            if top < y:
                pieces.append((left, top, w, y-top))
            if x+width < right:
                pieces.append((x+width, top, right-x-width, h))
            if y+height < bottom:
                pieces.append((left, y+height, w, bottom-y-height))
        self.free = []
        for i, (left, top, w, h) in enumerate(pieces):
            if any(j != i and a <= left and b <= top and a+c >= left+w and b+d >= top+h
                   for j, (a, b, c, d) in enumerate(pieces)):
                continue
            self.free.append((left, top, w, h))
        return x+2, y+2

    def place(self, image, dither=False):
        w, h = image.size
        position = self.reserve(w+4, h+4)
        if position is None:
            return None
        x, y = position
        pixels = pixels4444(np.asarray(image), dither)
        self.data[y-2:y+h+2, x-2:x+w+2] = np.pad(pixels, 2, "edge")
        return x, y, w, h


def scene_pages(archive, xbox):
    from reef import background
    pages = []
    for name in SCENES:
        pixels = pixels4444(np.asarray(background(archive, xbox, name)), dither=True)
        if name != "bigridge":
            # Sample the 480 x 360 scene at (0,0). GU_CLAMP handles the top and left.
            pages.append(Page(np.pad(pixels, ((0, 2), (0, 2)), "edge")))
        else:
            # Quantize before splitting. Sample each 384 x 288 tile at (1,1).
            # Its one-pixel border contains the adjacent tile's pixels for GU_LINEAR.
            padded = np.pad(pixels, 1, "edge")
            for y in (0, 288):
                for x in (0, 384):
                    pages.append(Page(padded[y:y+290, x:x+386]))
    return pages


def artwork(archive):
    images = {}
    offsets = {}
    for key, (path, count) in SEQUENCES.items():
        # All swim and puff frames face left on Windows. Keep the full canvas.
        sx = -0.6 if key in SWIMS or key == "PUFF" else 0.6
        cx = cy = 0
        for i in range(1, count + 1):
            filename = "resources/" + path.format(i)
            image = scaled(sprite(archive, filename), sx, 0.6)
            alpha = np.asarray(image)[..., 3]
            ys, xs = np.nonzero(alpha >= 32)
            if not len(xs) or alpha.min() >= 9:
                raise ValueError(f"Unexpected alpha in {filename}")
            # Average the visible center only for swimmers. Other objects keep their
            # authored pivot so opening an oyster, for example, cannot move its base.
            if key in SWIMS:
                cx += int(xs.min() + xs.max()) + 1 - image.width
                cy += int(ys.min() + ys.max()) + 1 - image.height
            images[key, i] = image
        offsets[key] = round(cx / (2 * count)), round(cy / (2 * count))
    logo = sprite(archive, "resources/menus/logo.png")
    logo.thumbnail((230, 88), Image.Resampling.LANCZOS)
    images["LOGO", 1] = logo
    images["BUBBLE", 1] = scaled(sprite(archive, "resources/fx/bubbleparticle0.png"))
    return images, offsets


def menu_scene(archive):
    """Cover the wide display with the menu reef, keeping the seabed in view."""
    bg = Image.open(BytesIO(archive["resources/menus/mainbg.jpg"].data)).convert("RGBA")
    return bg.resize((480, 360), Image.Resampling.LANCZOS).crop((0, 88, 480, 360))


HUD_GROWTH_EXTRA = 158
HUD_SCORE_EXTRA = 50


def hud_plate(archive):
    """Widen the two meter wells while preserving the source's vertical shading."""
    src = Image.open(BytesIO(archive["resources/hud/hudbg.jpg"].data)).convert("RGBA")
    if src.size != (640, 84):
        raise ValueError("Unexpected HUD dimensions")
    # Repeat two complete 79-pixel motifs in the growth well. Reflect a
    # narrower piece inside the score and ability wells to join both edges.
    # Every piece includes all 84 rows, including the original lower border.
    def strip(left, right):
        return src.crop((left, 0, right, src.height))

    well = strip(502 - HUD_SCORE_EXTRA // 2, 502)
    plate = Image.new("RGBA", (src.width + HUD_GROWTH_EXTRA + HUD_SCORE_EXTRA, src.height))
    x = 0
    for part in (strip(0, 243), strip(243 - HUD_GROWTH_EXTRA, 243), strip(243, 502),
                 well.transpose(Image.Transpose.FLIP_LEFT_RIGHT), well, strip(502, src.width)):
        plate.paste(part, (x, 0))
        x += part.width
    return plate.resize((480, 48), Image.Resampling.LANCZOS)


def map_images(archive):
    """Keep both native halves and extract the text from the flattened header."""
    layout = ElementTree.fromstring(archive["config/maplayout.xml"].data)
    node = layout.find("image[@name='chooseHeader']")
    x, y = int(node.get("x")), int(node.get("y"))
    base = Image.open(BytesIO(archive["resources/menus/mapbg.jpg"].data)).convert("RGBA")
    header = Image.open(BytesIO(archive[normalized(node.get("file"))].data)).convert("RGB")
    if base.size != (640, 480) or (x, y, *header.size) != (176, 104, 301, 119):
        raise ValueError("Unexpected map layout")

    # The old loading well is baked into the JPEG. Preserve it as a separate
    # screen-space title strip so it won't scroll under the stage 15 marker.
    bar = base.crop((232, 440, 409, 457))
    pixels = np.array(base)
    # Follow the original water gradient between the two bordering scanlines,
    # carrying over the surface detail from the adjacent open water.
    water = pixels[422:439, 270:409, :3].astype(np.float32)
    detail = water - water.mean(axis=1, keepdims=True)
    t = np.arange(1, 18, dtype=np.float32)[:, None, None]/18
    fill = (1-t)*pixels[439, 232:409, :3] + t*pixels[457, 232:409, :3]
    fill += np.pad(detail, ((0, 0), (38, 0), (0, 0)), "reflect")
    pixels[440:457, 232:409, :3] = np.clip(fill, 0, 255).round().astype(np.uint8)
    # Both tiles have one neighboring column on either side. At the join these
    # are pixels 320 and 319 from the original map, for GE linear filtering.
    padded = np.pad(pixels, ((0, 0), (1, 1), (0, 0)), "edge")
    tiles = [Image.fromarray(padded[:, left:left+322]) for left in (0, 320)]

    # The two JPEG files differ in chroma even in empty water. Estimate the
    # lettering and shadow coverage from luma first, also using chroma on the
    # gold title. Undo the original background contribution in partially
    # covered pixels to avoid a blue rectangle when the map pans underneath.
    bg = np.asarray(base, dtype=np.float32)[y:y+header.height, x:x+header.width, :3]
    pixels = np.asarray(header, dtype=np.float32)
    diff = pixels - bg
    luma = .299*diff[..., 0] + .587*diff[..., 1] + .114*diff[..., 2]
    water = .299*bg[..., 0] + .587*bg[..., 1] + .114*bg[..., 2]
    alpha = np.clip(np.maximum((luma-8)/(247-water), (-luma-8)/(water-8)), 0, 1)
    rgb = np.zeros_like(bg)
    rgb[luma >= 0] = 255
    # The upper 83 rows contain the gold type and dark blue outline. Below
    # that the white subtitle can use the monochrome coverage directly.
    gold = (pixels[..., 0] + pixels[..., 1])*.5 - pixels[..., 2]
    ink = (gold > 10) | (luma < -45)
    ink[83:] = False
    delta = np.abs(diff).max(axis=2)
    alpha[ink] = np.clip(np.maximum((np.abs(luma[ink])-8)/68, (delta[ink]-43)/108), 0, 1)
    rgb[ink] = np.clip(bg[ink] + diff[ink]/np.maximum(alpha[ink, None], .25), 0, 255)
    overlay = np.dstack((rgb, alpha*255)).round().astype(np.uint8)
    return tiles, Image.fromarray(overlay), bar


def bite_splats(archive):
    """The English Deluxe and XBLA copies of these definitions and PNGs match."""
    xml = ElementTree.fromstring(archive["config/eatsplats.xml"].data)
    images, motion = [], []
    for size in ("Mini", "Small", "Large"):
        for number in (1, 2, 3):
            name = f"chompSplat{size}{number}"
            node = xml.find(f"splat[@name='{name}']")
            if node is None or node.find("extForce").get("force") != "0,0":
                raise ValueError(f"Unexpected bite effect: {name}")
            # Prefilter once for the 0.6 world scale. The GU handles the pop.
            images.append(scaled(sprite(archive, node.find("resource").get("path"))))
            scale, opacity, velocity = (node.find(tag) for tag in ("scale", "opacity", "velocity"))
            lo, hi = velocity.get("startX").strip("()").split(",")
            values = (node.get("lifeTime"), scale.get("startScale"), scale.get("endScale"),
                      scale.get("startAlpha"), scale.get("endAlpha"), opacity.get("startOp"),
                      opacity.get("endOp"), lo, hi, velocity.get("startY"), node.find("acceleration").get("rate"))
            motion.append("    {" + ",".join(f"{float(v)}f" for v in values) + "},")
    return images, [
        "typedef struct { float life,scale0,scale1,t0,t1,alpha0,alpha1,vx0,vx1,vy,accel; } ChompMotion;",
        "static const ChompMotion ART_CHOMP_FX[] = {",
        *motion, "};",
    ]


def classic_images(archive):
    """Single frames and ordered variants for the title, map, HUD and dialogs."""
    def resource(path):
        return sprite(archive, "resources/" + path)

    def jpeg(path, scale):
        im = Image.open(BytesIO(archive["resources/" + path].data)).convert("RGBA")
        return scaled(im, scale, scale)

    def menu(name):
        return resource("menus/" + name + ".png")

    def hud(name):
        return resource("hud/" + name + ".png")

    menu_xml = ElementTree.fromstring(archive["config/mainmenu.xml"].data)
    buttons = menu_xml.findall("group[@name='mainButtons']/imageButton")
    if [b.get("action") for b in buttons] != ["newGame", "timeGame", "options", "highScores", "quit"]:
        raise ValueError("Unexpected main menu button order")
    # Use prefiltered textures for the tiny lettering on the glass buttons.
    main = [scaled(sprite(archive, node.get(state)), BUTTON_SCALE, BUTTON_SCALE)
            for node in buttons if node.get("action") != "quit" for state in ("upImg", "overImg")]
    tiles, choose, bar = map_images(archive)
    ui = {
        "PLAIN_BG": [menu_scene(archive)],
        "MAIN_BUTTON": main,
        "MAP": tiles,
        "MAP_BAR": [bar],
        "MAP_FISH": [menu(f"map/map{fish}btn_{status}")
                     for fish in ("angel", "lion", "angler", "jd", "orca")
                     for status in ("dark", "normal", "high")],
        "MAP_PIN": [menu("map/checkpoint" + t) for t in ("off", "on", "checked", "high")],
        "MAP_CHOOSE": [choose],
        "POPUP": [resource("menus/popupbg.jpg")],
        "INFOFRAME": [scaled(resource("menus/infoframe.jpg"), .75, .75)],
        "BUTTON": [menu("genericbutton" + t) for t in ("normal", "high")],
        "SMALL_BUTTON": [menu("smallgenericbutton" + t) for t in ("normal", "high")],
        "NAME_ENTRY": [menu("nameentrybg")],
        "CHECK": [menu("checkbutton" + t) for t in ("normal", "high", "checkednormal", "checkedhigh")],
        "ANDY": [resource("menus/screenextras/andybutton.jpg")],
        "LEVEL_BURST": [scaled(resource("fx/starburst.png"))],
        "SPARKLE": [resource(f"fx/general/sparkle{t}.png") for t in ("0", "1", "b0", "b1")],
        "STUN_STARS": [resource(f"fx/stun/stars.{i}.png") for i in range(1, 11)],
        "STAR_PARTICLE": [resource("fx/starparticle0.png")],
        "HUD": [hud_plate(archive)],
        "LIFE_PLUG": [jpeg("hud/hudlifecounterplug.jpg", 1)],
        "HUD_BUBBLE": [hud("hudbubble")],
        "HUD_FISH": [resource(folder + "/hudimage.png") for folder, _ in SWIMS.values()
                     if folder != "mermaid"],
        "MARKER": [hud("growmetermarker")],
        # The supplied illustrated meter is the only filled sample of the HUD bars.
        "METER": [jpeg("menus/screenextras/abilitymeter.jpg", 1).crop((46, 9, 95, 15))],
        "HELP_GREEN": [hud("playerbubblegreen")],
        "HELP_RED": [hud("playerbubblered")],
        "DANGER": [hud("dangersign")],
        "TIMER": [hud("timerbg")],
        "TIMER_SPLAT": [hud("hudtimersplatimg")],
        "COUNTER": [hud("counterbg")],
        "MENU_FONT": [menu("menufont")],
        "INFO_FONT": [hud("textfont")],
        "SCORE_FONT": [hud("scorefont")],
        "FRENZY_FONT": [hud("frenzyfontwhite")],
        "PARA_FONT": [menu("infotext14")],
        "BUTTON_FONT": [hud("buttonfont")],
        "SMALL_FONT": [hud("hudfont")],
    }
    for key in ("ANGEL", "LION", "ANGLER", "JD", "ORCA"):
        folder = SWIMS[key][0]
        ui["BITE_" + key] = [scaled(resource(f"{folder}/eat/eat_cycle.{i}.jpg"), -.6, .6)
                             for i in range(1, 7)]
    return ui


def stage_extras(archive, images):
    """Pack only the illustrated portions of each introduction, in draw order."""
    manifest = ElementTree.fromstring(archive["config/stages/stagemanifest.xml"].data)
    positions = []
    for stage, node in enumerate(manifest.findall("stage"), 1):
        file = "config/stages/" + normalized(node.get("path")) + "/startscreen.xml"
        # Read just the image/group tags. Some unrelated text uses literal '<'.
        text = re.sub(r"<!--.*?-->", "", archive[file].data.decode("cp1252"), flags=re.S)
        groups = [(0, 0, 1, 1)]
        for tag in re.findall(r"<(?:/?group|image)\b[^>]*>", text):
            if tag.startswith("</group"):
                groups.pop()
                continue
            gx, gy, mx, my = groups[-1]
            item = ElementTree.fromstring(tag if tag.endswith("/>") else tag[:-1] + "/>")
            x, y = gx + mx * float(item.get("x", 0)), gy + my * float(item.get("y", 0))
            sx, sy = mx * float(item.get("scaleX", 1)), my * float(item.get("scaleY", 1))
            if item.tag == "group":
                groups.append((x, y, sx, sy))
                continue
            art = sprite(archive, item.attrib["file"])
            if item.get("pivot") == "center":
                x -= art.width * abs(sx) / 2
                y -= art.height * abs(sy) / 2
            if mx < 0:
                x -= art.width * abs(sx)
            images["EXTRA", len(positions)] = scaled(art, sx*272/480, sy*272/480)
            positions.append((stage, round(240+(x-320)*272/480), round(y*272/480),
                              round(float(item.get("opacity", 1))*255)))
    return positions


def campaign_styles(archive):
    """Preserve spawn order, while indexing UI slots by first edible tier."""
    manifest = ElementTree.fromstring(archive["config/stages/stagemanifest.xml"].data)
    species = {folder: name for name, (folder, _) in SWIMS.items()}
    species["jellyfish"] = "JELLY"
    styles = {}
    group_styles, prey = [], []
    for node in manifest.findall("stage"):
        path = "config/stages/" + normalized(node.get("path")) + "/stage.xml"
        root = ElementTree.fromstring(archive[path].data)
        sizes = [float(t.get("size")) for t in root.findall("playerFish/size")[:-1]]
        groups = root.findall("enemyFish")
        ids, slots = [], []
        for index, group in enumerate(groups):
            template = normalized(group.get("template"))
            # Match the level compiler, including duplicated sightDist attributes.
            tag = re.match(rb"\s*<fish\b[^>]*>", archive[template].data)
            fish = dict(re.findall(r'(\w+)\s*=\s*"([^"]*)"', tag[0].decode("ascii")))
            hsv = tuple(map(float, fish.get("hsvOffset", "0,0,0").split(",")))
            if any(hsv):
                name = species[normalized(fish["animPath"]).rstrip("/").split("/")[-1]]
                key = name, hsv
                if key not in styles:
                    styles[key] = (len(styles)+1, 0.)
                variant, scale = styles[key]
                styles[key] = variant, max(scale, min(1., float(fish["scale"])))
                ids.append(variant)
            else:
                ids.append(0)
            if group.get("displayMenuImage", "true") == "true":
                size = float(fish["size"])
                tier = next((i for i, limit in enumerate(sizes) if size < limit), len(sizes))
                if template.endswith("/sharkbossflyby.xml"):
                    tier = 2
                elif fish["class"] == "Barracuda":
                    tier = len(sizes)
                slots.append((fish["class"] == "PoisonMinnow", tier, size, index))
        if len(slots) > 4 or len(ids) > 15:
            raise ValueError(f"Unexpected group count in {path}")
        prey.append([s[-1] for s in sorted(slots)] + [-1] * (4-len(slots)))
        group_styles.append(ids)
    return styles, group_styles, prey


def hsv_sprite(image, hsv):
    """Rotate hue in degrees and add the signed saturation and value offsets."""
    h, s, v = image.convert("RGB").convert("HSV").split()
    h = h.point([(i+round(hsv[0]*255/360)) % 255 for i in range(256)])
    s = s.point([max(0, min(255, i+round(hsv[1]*255))) for i in range(256)])
    v = v.point([max(0, min(255, i+round(hsv[2]*255))) for i in range(256)])
    result = Image.merge("HSV", (h, s, v)).convert("RGB")
    result.putalpha(image.getchannel("A"))
    return result


def variant_frames(images, ui, styles):
    # Pre-filter to the largest displayed size of each skin. No per-frame HSV
    # conversion, palette swaps or extra texture allocations are needed on PSP.
    for (name, hsv), (index, scale) in styles.items():
        for sequence in ([name, "PUFF"] if name == "PUFFER" else [name]):
            ui[f"SKIN_{index}_{sequence}"] = [
                scaled(hsv_sprite(images[sequence, i], hsv), scale, scale)
                for i in range(1, SEQUENCES[sequence][1]+1)
            ]
        if name != "JELLY":
            hud = ui["HUD_FISH"][list(SWIMS).index(name)]
            images["SKIN_HUD", index] = hsv_sprite(hud, hsv)


def variant_tables(styles, group_styles, prey, frames, offsets):
    lines = ["static const signed char ART_PREY[40][4] = {"]
    lines.extend("    {" + ",".join(map(str, row)) + "}," for row in prey)
    lines += ["};", "static const unsigned char ART_SKIN[40][15] = {"]
    lines.extend("    {" + ",".join(map(str, row)) + "}," for row in group_styles)
    lines += ["};", "typedef struct { Animation swim,puff; Frame hud; float scale; } FishVariant;",
              "static const FishVariant ART_VARIANTS[] = {", "    {.scale=1.f},"]
    for (name, _), (index, scale) in styles.items():
        def animation(sequence):
            dx, dy = offsets[sequence]
            count = SEQUENCES[sequence][1]
            return (f"{{ART_SKIN_{index}_{sequence}, {count}, "
                    f"{round(dx*scale)}, {round(dy*scale)}}}")

        fields = [".swim="+animation(name), f".scale={scale}f"]
        if name == "PUFFER":
            fields.append(".puff="+animation("PUFF"))
        if name != "JELLY":
            fields.append(".hud="+frames["SKIN_HUD", index])
        lines.append("    {" + ", ".join(fields) + "},")
    lines += [
        "};",
        "static inline const Animation *art_skin_animation(int id,int sprite){",
        "    if(!id)return &ART_SPRITES[sprite];",
        "    return sprite==SPR_PUFF?&ART_VARIANTS[id].puff:&ART_VARIANTS[id].swim;",
        "}",
        "static inline Frame art_skin_hud(int id,int sprite){",
        "    return id?ART_VARIANTS[id].hud:ART_HUD_FISH[sprite];",
        "}",
    ]
    return lines


def classic_tables(archive, ui, frames, offsets, extras):
    lines = [f"enum {{ HUD_GROWTH_EXTRA={HUD_GROWTH_EXTRA}, HUD_SCORE_EXTRA={HUD_SCORE_EXTRA} }};"]
    for key, seq in ui.items():
        values = [frames[key, i] for i in range(len(seq))]
        if len(seq) == 1:
            lines.append(f"static const Frame ART_{key} = {values[0]};")
        else:
            lines.append(f"static const Frame ART_{key}[] = {{")
            lines.extend("    " + v + "," for v in values)
            lines.append("};")
    lines += ["#define ART_ANDY_EAT ART_BITE_ANGEL",
              "static const Animation ART_BITE[SPR_COUNT] = {"]
    for key in ("ANGEL", "LION", "ANGLER", "JD", "ORCA"):
        dx, dy = offsets[key]
        lines.append(f"    [SPR_{key}] = {{ART_BITE_{key}, 6, {dx}, {dy}}},")
    lines.append("};")
    manifest = ElementTree.fromstring(archive["config/stages/stagemanifest.xml"].data)
    positions = [tuple(map(int, node.get("mapPos").split(","))) for node in manifest.findall("stage")]
    if len(positions) != 40:
        raise ValueError("Expected 40 stage coordinates")
    lines.append("static const short ART_MAP_POS[40][2] = {")
    lines.extend(f"    {{{x},{y}}}," for x, y in positions)
    lines.append("};")
    lines.append("static const struct { int stage,x,y,alpha; Frame art; } ART_EXTRAS[] = {")
    for i, pos in enumerate(extras):
        fields = ",".join(map(str, pos))
        lines.append("    {" + fields + "," + frames["EXTRA", i] + "},")
    lines.append("};")

    # The glyphs have one guard pixel on each side. XML a/b/c are the left
    # bearing, ink width and right bearing. Row breaks are comments in the file.
    lines.append("typedef struct { short u,v,w,h,bearing,advance; } ClassicGlyph;")
    for key, path in (("MENU", "menus/menufont"), ("INFO", "hud/textfont"),
                      ("SCORE", "hud/scorefont"), ("FRENZY", "hud/frenzyfontwhite"),
                      ("PARA", "menus/infotext14"), ("BUTTON", "hud/buttonfont"),
                      ("SMALL", "hud/hudfont")):
        xml = archive[f"resources/{path}.xml"].data
        font = ElementTree.fromstring(xml)
        gap = int(font.get("gap"))
        height = int(font.get("height")) + 2 * gap
        width, atlas_h = ui[key + "_FONT"][0].size
        rows = re.split(rb"<!--\s*row \d+\s*-->", xml)[1:]
        if len(rows) * height != atlas_h:
            raise ValueError(f"Unexpected font layout in {path}")
        lines.append(f"static const ClassicGlyph ART_{key}_GLYPHS[128] = {{")
        for i, row in enumerate(rows):
            u = 0
            for data in re.findall(rb"<glyph\b[^>]+/>", row):
                node = ElementTree.fromstring(data)
                ch, a, b, c = (int(node.get(k)) for k in ("char", "a", "b", "c"))
                w = b + 2 * gap
                if 32 <= ch < 127:
                    lines.append(f"    [{ch}] = {{{u},{i*height},{w},{height},{a-gap},{a+b+c}}},")
                u += w
            if u > width:
                raise ValueError(f"Row {i} exceeds the width of {path}")
        lines.append("};")
    return lines


def compile_art(archive, package):
    from fish_anim import fish_images, fish_tables
    from aquarium import aquarium_tables
    from reef import resources, background, plants, opening
    xbox = resources(package)
    pages = scene_pages(archive, xbox)
    images, offsets = artwork(archive)
    ui = classic_images(archive)
    ui.update(award_images(package))
    # The PSP diagram is authored in artwork/handheld.svg. The pre-rendered
    # sprite ships with the builder, so users need no SVG renderer.
    assets = Path(sys._MEIPASS) if getattr(sys, "frozen", False) else PSP
    with Image.open(assets / "artwork" / "handheld.png") as handheld:
        if handheld.size != (300,150):
            raise ValueError("Unexpected PSP control diagram dimensions")
        ui["HANDHELD"] = [handheld.convert("RGBA")]
    ui["MAIN_BG"] = [background(archive, xbox, "menu")]
    ui["REEF"] = [scaled(sprite(archive, path)) for path in plants(archive)]
    ui["SPLASH"] = [opening(xbox)]
    ui["GLASS"] = [sprite(archive, "resources/fx/bubbleletterbubble.png")]
    ui["CHOMP"], chomp_motion = bite_splats(archive)
    styles, group_styles, prey = campaign_styles(archive)
    variant_frames(images, ui, styles)
    poses = fish_images(archive, images, styles, SWIMS, sprite, scaled, hsv_sprite)
    images.update({(key, i): im for key, seq in ui.items() for i, im in enumerate(seq)})
    extras = stage_extras(archive, images)
    frames = {}
    # Sort once. Equal-size frames retain their sequence order.
    for key, image in sorted(images.items(), key=lambda pair: (-pair[1].width*pair[1].height, -pair[1].width)):
        dither = key[0] in ("MAIN_BG", "PLAIN_BG", "MAP", "POPUP", "GUIDE_BG", "SPLASH")
        for index, page in enumerate(pages):
            rect = page.place(image, dither)
            if rect:
                break
        else:
            index = len(pages)
            pages.append(Page())
            rect = pages[-1].place(image, dither)
            if rect is None:
                raise ValueError(f"Frame too large: {key}")
        frames[key] = "{" + ",".join(map(str, (index, *rect))) + "}"
    if len(pages) > 30:
        raise ValueError(f"Texture budget exceeds 15 MiB ({len(pages)} pages)")

    header = [
        "/* Generated by tools/pack_art.py. Coordinates exclude padding. */",
        "#ifndef FF_ART_H", "#define FF_ART_H", '#include "sprites.h"',
        f"#define ART_PAGES {len(pages)}",
        "typedef struct { int page,x,y,w,h; } Frame;",
        "typedef struct { const Frame *frames; int count,dx,dy; } Animation;",
    ]
    table = []
    for name, (_, count) in SEQUENCES.items():
        header.append(f"static const Frame ART_{name}[] = {{")
        header.extend("    " + frames[name, i] + "," for i in range(1, count + 1))
        header.append("};")
        dx, dy = offsets[name]
        table.append(f"    [SPR_{name}] = {{ART_{name}, {count}, {dx}, {dy}}},")
    header += ["static const Animation ART_SPRITES[SPR_COUNT] = {", *table, "};",
               "static const Frame ART_LOGO = " + frames["LOGO", 1] + ";",
               "static const Frame ART_BUBBLE = " + frames["BUBBLE", 1] + ";"]
    header += classic_tables(archive, ui, frames, offsets, extras)
    # Keep the original art.bin byte layout. The title renderer typesets
    # its extra buttons once in unused atlas space, including on old installs.
    header.append("static const Frame ART_EXPANDED[] = {")
    for _ in range(4):
        rect = pages[-1].reserve(66, 66)
        if not rect:
            raise ValueError("No room for Director's Cut title buttons")
        header.append(f"    {{{len(pages)-1},{rect[0]},{rect[1]},62,62}},")
    header.append("};")
    header += chomp_motion
    header += variant_tables(styles, group_styles, prey, frames, offsets)
    header += fish_tables(poses, frames, offsets)
    header += aquarium_tables(archive, styles) + ["#endif", ""]
    return b"".join(page.data.tobytes() for page in pages), "\n".join(header).encode("ascii")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    source = parser.add_mutually_exclusive_group()
    source.add_argument("--windows-only", action="store_true", help="Use the Windows backdrop")
    source.add_argument("--xbla", type=Path, help="Path to the supplied LIVE file")
    args = parser.parse_args()
    package = None if args.windows_only else args.xbla or installed_package()
    data, header = compile_art(read_archive(), package)
    args.destination.mkdir(parents=True, exist_ok=True)
    (PSP / "generated").mkdir(exist_ok=True)
    (PSP / "generated/art.h").write_bytes(header)
    target = args.destination / "art.bin"
    target.write_bytes(data)
    print(f"{target} ({len(data):,} bytes, {'Xbox 360' if package else 'Windows'} backdrop)")


if __name__ == "__main__":
    main()
