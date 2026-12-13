"""Offline Director's Cut converter. Only FFDC data records reach the PSP."""
from __future__ import annotations

import hashlib
from io import BytesIO
from pathlib import Path
import re
import struct
from types import SimpleNamespace
from zipfile import ZipFile
from zlib import crc32

import numpy as np
from PIL import Image

import directors_cut as dc
from pack_art import pack4444, pixels4444, sprite, hsv_sprite


TITLE = "Feeding Frenzy: Director's Cut"
FILENAME = "Feeding Frenzy - Director's Cut.ffdlc"
HEADER = struct.Struct("<4s8I64s6II")
STRIDE = 24000
BG_SIZE, NPC_SIZE, HERO_SIZE = 512*352*2, 128*128*2+8, 512*144*2+8
CHALLENGES = {9: 2, 19: 8, 28: 3, 37: 4, 42: 9, 47: 10, 57: 5, 67: 6, 78: 7}
# infoFrame number -> map button stem and top-left on the original 640x480
# panel. Both verified editions use these stageStartBase layouts. Include
# the child button's offset within continueBtnGroup for the two anglers.
CHALLENGE_MARKERS = {
    2: ("lion", 208, 267), 3: ("angler", 445, 372), 4: ("jd", 506, 249),
    5: ("orca", 499, 135), 6: ("angel", 396, 78), 7: ("angel2", 131, 225),
    8: ("puffer", 354, 296), 9: ("anglerb", 445, 376), 10: ("marlin", 215, 141),
}
MAP_SIZE = ((386+258)*480 + 244*140)*2
assert HEADER.size == 128 and dc.RECORD_BYTES+64 == STRIDE


def validate_pack(path: Path) -> int:
    """Check FFDC v2 dimensions, field limits and checksums before installation."""
    with Path(path).open("rb") as f:
        data = f.read(HEADER.size)
        if len(data) != HEADER.size or crc32(data[:-4]) != int.from_bytes(data[-4:], "little"):
            raise ValueError("Incomplete or damaged Director's Cut header")
        magic, ver, count, stride, variant, bgs, actors, length, crc, title, heroes, panels, *_ = HEADER.unpack(data)
        if (magic != b"FFDC" or ver != 2 or count != 80 or stride != STRIDE or variant > 1
                or bgs != 15 or not 1 <= actors <= 255 or not 1 <= heroes <= 32
                or title.rstrip(b"\0") != TITLE.encode()
                or panels != len(CHALLENGES)
                or length != count*stride + bgs*BG_SIZE + actors*NPC_SIZE + heroes*HERO_SIZE + panels*MAP_SIZE):
            raise ValueError("Unsupported Director's Cut data format")
        remaining, value = length, 0
        while remaining:
            block = f.read(min(remaining, 262144))
            if not block:
                raise ValueError("Director's Cut data is truncated")
            remaining -= len(block)
            value = crc32(block, value)
        if value != crc or f.read(1):
            raise ValueError("Director's Cut checksum or file length is incorrect")
        return ver


def _detach_caption(chart, clean, index):
    """Lift the original caption onto a transparent layer and restore its backdrop."""
    # The title extends left of its frame on the Mutant Angelfish map.
    # Andy has two extra question bubbles at the top and two coins below.
    # Stay clear of the arrow to Leon and the missing Angel under Andy.
    bounds = [(14, 120, 220, 228)]
    if index == 6:
        bounds.append((0, 120, 236, 154))
    elif index == 7:
        bounds.extend(((0, 105, 242, 154), (3, 208, 37, 243), (196, 208, 234, 243)))
    card = chart[105:243, :242, :3].astype(np.float32)
    for left, top, right, bottom in bounds:
        chart[top:bottom, left:right] = clean[top:bottom, left:right]
    bg = chart[105:243, :242, :3].astype(np.float32)

    # Recover edge coverage from the RGB change relative to the available
    # range in each channel. Ignore JPEG noise. Inside the solid frame keep
    # every pixel, including letters whose colors match the old backdrop.
    diff = card - bg
    room = np.where(diff > 0, 255-bg, bg)
    coverage = (np.abs(diff)-8) / np.maximum(1, room-8)
    alpha = np.clip(coverage.max(axis=2), 0, 1)
    alpha[140-105:221-105, 19:215] = 1
    # Remove the original shoreline color from translucent pixels so it
    # cannot produce a pale outline when the text moves over darker water.
    rgb = bg + diff / np.maximum(.1, alpha[..., None])
    caption = np.zeros((140, 244, 4), dtype=np.uint8)
    caption[1:-1, 1:-1, :3] = np.clip(rgb, 0, 255).round().astype(np.uint8)
    caption[1:-1, 1:-1, 3] = (alpha*255).round().astype(np.uint8)
    return caption


class Resources:
    """Read only known art members, without unpacking the Windows application."""
    def __init__(self, archive):
        self.zip = archive
        self.paths = {}
        for info in archive.infolist():
            name = info.filename.replace("\\", "/").lower()
            if "resources/" in name and not info.is_dir():
                self.paths[name[name.index("resources/"):]] = info

    def __getitem__(self, key):
        return SimpleNamespace(data=self.zip.read(self.paths[key]))

    def cycle(self, root, action):
        base = f"{root}/{action}/{action}_cycle."
        return [f"{base}{i}.jpg" for i in range(1, 41) if f"{base}{i}.jpg" in self.paths]

    def challenge_map(self, index):
        """FFDC v2 stores a native-resolution scrolling chart and a fixed caption."""
        with Image.open(BytesIO(self[f"resources/menus/infoframe{index}.jpg"].data)) as src:
            chart = np.array(src.convert("RGBA"))
        with Image.open(BytesIO(self["resources/menus/mapbg.jpg"].data)) as src:
            clean = np.asarray(src.convert("RGBA"))
        if chart.shape != (480, 640, 4) or clean.shape != chart.shape:
            raise ValueError(f"Unexpected size for challenge map {index}")
        caption = _detach_caption(chart, clean, index)

        # Fill the old loading strip from the bordering rows. Sample detail
        # from the clean chart to avoid copying any arrows or checkmarks.
        water = clean[422:439, 270:409, :3].astype(np.float32)
        detail = water - water.mean(axis=1, keepdims=True)
        t = np.arange(1, 18, dtype=np.float32)[:, None, None]/18
        fill = (1-t)*chart[439, 232:409, :3] + t*chart[457, 232:409, :3]
        fill += np.pad(detail, ((0, 0), (38, 0), (0, 0)), "reflect")
        chart[440:457, 232:409, :3] = np.clip(fill, 0, 255).round().astype(np.uint8)

        stem, left, top = CHALLENGE_MARKERS[index]
        fish = sprite(self, f"resources/menus/map{stem}btn_high.png")
        image = Image.fromarray(chart)
        image.alpha_composite(fish, (left, top))
        # Dither once before splitting. Each side of the texture seam then
        # has the exact neighboring column for the PSP's linear filter.
        pixels = pixels4444(np.asarray(image), True)
        padded = np.pad(pixels, ((0, 0), (1, 1)), "edge")
        return padded[:, :386].tobytes() + padded[:, 384:].tobytes() + pack4444(caption)

    def background(self, name):
        root = f"resources/backdrops/{name}/"
        with Image.open(BytesIO(self[root+"bgimg.jpg"].data)) as image:
            bg = image.convert("RGBA")
        # Bake the stage's own scenery and preserve the animated bubble layer
        # separately on the PSP. Images use top-left coordinates in the XML.
        for layer in ("mglayout.xml", "fglayout.xml"):
            if root+layer not in self.paths:
                continue
            xml = self[root+layer].data.decode("cp1252", "replace")
            xml = re.sub("<!--.*?-->", "", xml, flags=re.S)
            for tag in re.findall(r"<image\b[^>]*>", xml):
                a = dict(re.findall(r'(\w+)\s*=\s*"([^"]*)"', tag))
                path = a.get("file", "").lower().replace("\\", "/")
                if path not in self.paths or path.endswith("bgimg.jpg"):
                    continue
                try:
                    prop = sprite(self, path)
                except (KeyError, ValueError):
                    continue
                sx, sy = (float(a.get("scale"+c, 1)) for c in "XY")
                x, y = (float(a.get(c, 0)) for c in "xy")
                if sx < 0:
                    prop = prop.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
                if sy < 0:
                    prop = prop.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
                size = max(1, round(abs(sx)*prop.width)), max(1, round(abs(sy)*prop.height))
                bg.alpha_composite(prop.resize(size, Image.Resampling.LANCZOS), (round(x), round(y)))
        return pack4444(np.asarray(bg.resize((512, 352), Image.Resampling.LANCZOS)), True)

    def sheet(self, name, hero, hsv=(0, 0, 0)):
        if name == "resources/bonus/ticket":
            ticket = sprite(self, name+"1.png")
            sheet = Image.new("RGBA", (128, 128))
            for i in range(8):
                sheet.paste(ticket.resize((30, 30), Image.Resampling.LANCZOS), (i%4*32+1, i//4*32+1))
            return struct.pack("<4H", *ticket.size, 0, 0) + pack4444(np.asarray(sheet))
        swim = self.cycle(name, "swim")
        if not swim:
            raise ValueError(f"Missing animation in {name}")
        cell, columns = (48, 10) if hero else (32, 4)
        sheet = Image.new("RGBA", (512, 144) if hero else (128, 128))
        canvas = sprite(self, swim[0]).size
        turns = self.cycle(name, "turn")
        idle = self.cycle(name, "idle")
        bite = self.cycle(name, "eat")
        puff = self.cycle(name, "puff") if hero else []
        # The player has 15 swim, 5 turn, 6 bite and 4 idle cells. Smaller
        # fish use eight swim and up to seven turn cells plus an idle pose.
        batches = [(0, 15, swim), (15, 5, turns), (20, 6, bite), (26, 4, puff or idle)] if hero else [
            (0, 8, swim), (8, min(7, len(turns)), turns), (15, 1, idle)]
        for start, count, frames in batches:
            if not frames:
                continue
            for i in range(count):
                img = sprite(self, frames[i*len(frames)//count])
                if any(hsv):
                    img = hsv_sprite(img, hsv)
                if frames is not turns:
                    img = img.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
                slot = start+i
                pos = slot%columns*cell+1, slot//columns*cell+1
                sheet.paste(img.resize((cell-2, cell-2), Image.Resampling.LANCZOS), pos)
        return struct.pack("<4H", *canvas, min(len(turns), 5 if hero else 7),
                           bool(idle and not puff) | (bool(bite) << 1) | (bool(puff) << 2)) + pack4444(np.asarray(sheet))


def _stage_art(art, variants):
    """A stage has 16 slots. Use stock art for identical stock swimmers
    on crowded stages before giving up a distinct expansion template."""
    selected = {entry for entry in variants if
                (art.cycle(entry[0], "swim") or entry[0] == "resources/bonus/ticket")
                and entry[0].split("/")[-1] not in dc._DECOR}
    for species in ("brineshrimp", "surgeonfish", "lion", "angler", "orca", "barracuda", "tuna"):
        if len(selected) <= 16:
            break
        selected.discard(("resources/"+species, (0, 0, 0)))
    if len(selected) > 16:
        raise ValueError("Stage exceeds the PSP fish texture budget")
    return [v if v in selected else None for v in variants]


def build_pack(source_zip: Path, destination: Path, progress=None):
    """Write a single checked pack to an installer staging path."""
    def report(n, text):
        if progress:
            progress(n, text)

    source_zip, destination = Path(source_zip), Path(destination)
    if source_zip.resolve() == destination.resolve():
        raise ValueError("DLC destination cannot replace the source ZIP")
    report(0, "Checking the Director's Cut archive")
    digest = hashlib.sha256()
    with source_zip.open("rb") as fp:
        for block in iter(lambda: fp.read(1024*1024), b""):
            digest.update(block)
    variant = dc.HASHES.get(digest.hexdigest())
    if not variant:
        raise ValueError("Choose an unmodified FFD (PC).zip or FFD (Xbox).zip from Deluxe 4.0")
    report(5, "Converting all 80 stages")
    levels = dc.compile_levels(source_zip)
    sources = dc.art_sources(source_zip)
    if len(levels) != 80*dc.RECORD_BYTES or len(sources) != 80:
        raise ValueError("Incomplete Director's Cut manifest")
    body = bytearray()
    with ZipFile(source_zip) as archive:
        art = Resources(archive)
        heroes = sorted({s[1] for s in sources})
        sources = [(bg, hero, _stage_art(art, groups)) for bg, hero, groups in sources]
        actors = sorted({g for _, _, groups in sources for g in groups if g})
        if len(heroes)>32 or len(actors)>255:
            raise ValueError("Too many distinct fish animations")
        ids = {folder: i for i, folder in enumerate(actors, 1)}
        for n, (bg, hero, groups) in enumerate(sources):
            raw = levels[n*dc.RECORD_BYTES:(n+1)*dc.RECORD_BYTES]
            if bg.split("/")[-1] != dc.BACKGROUNDS[dc.PREFIX.unpack_from(raw)[3]]:
                raise ValueError(f"Backdrop mismatch at stage {n+1}")
            ability = {"player1": int(n+1>=78), "player2": 2, "player10": 2,
                       "player3": 3, "player4": 4, "player9": 4}.get(hero.split("/")[-1], 1)
            body += raw
            body += bytes(ids.get(g, 0) for g in groups).ljust(60, b"\0")
            body += bytes((heroes.index(hero)+1, ability, CHALLENGES.get(n+1, 1)-1, 0))
        for i, name in enumerate(dc.BACKGROUNDS):
            report(10+i, f"Converting reef {i+1} of 15")
            body += art.background(name)
        for i, (name, hsv) in enumerate(actors):
            report(25+55*i//len(actors), f"Converting fish {i+1} of {len(actors)}")
            body += art.sheet(name, False, hsv)
        for i, name in enumerate(heroes):
            report(80+17*i//len(heroes), f"Converting player {i+1} of {len(heroes)}")
            body += art.sheet(name, True)
        for i in range(2, 2+len(CHALLENGES)):
            body += art.challenge_map(i)
    header = HEADER.pack(b"FFDC", 2, 80, STRIDE, int(variant=="Xbox"), 15, len(actors),
                         len(body), crc32(body), TITLE.encode(), len(heroes), len(CHALLENGES), 0, 0, 0, 0, 0)
    report(98, "Verifying the PSP expansion")
    with destination.open("wb") as out:
        out.write(header[:-4]+struct.pack("<I", crc32(header[:-4])))
        out.write(body)
    validate_pack(destination)
    report(100, "Director's Cut pack ready")
