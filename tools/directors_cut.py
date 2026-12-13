"""Convert either verified Director's Cut ZIP to PSP stage records.

The caller owns the DLC container. This module reads the archive in place,
never extracts files and only reads the XML and frame headers it needs.
"""
import hashlib
from io import BytesIO
from pathlib import Path
import re
import struct
from xml.etree import ElementTree as ET
from zipfile import ZipFile

from PIL import Image

from pack_levels import BACKDROPS, EDGES, EXTRA, KINDS, SPRITES, STAGE, hotspot, normalized

HASHES = {
    "da05611b00560b58608b398d5312492e559550c500e8c38cad512d3c8c4fe468": "PC",
    "572bc0ed2fd6308c6ae5e4a28ba03120a2dec70a4d35dd86c7db6cd394f263b2": "Xbox",
}
MODES = (None, "timedBonus", "challenge", "bonus", "survival")
STAGES, GROUPS, PLACEMENTS = 80, 60, 19
PREFIX = struct.Struct("<4i")  # mode, map X, map Y, index into BACKGROUNDS
GROUP = struct.Struct("<8i8f9i57i14f")
STAGE_BYTES = STAGE.size + GROUPS * GROUP.size + EXTRA.size
RECORD_BYTES = PREFIX.size + STAGE_BYTES
BACKGROUNDS = (
    "sunkentreasure", "starfish", "potterycave", "sunkentreasuredark", "coralreef",
    "underwatercave", "deepsea", "bigridge", "lostcity", "verydeepsea", "lostcity2",
    "giantarch", "sharkreef", "sunkenridge", "finalboss",
)
# The stock renderer and mixer need a fallback even when there is a DLC overlay.
_BASE_BG = (0, 1, 2, 0, 1, 2, 3, 5, 4, 3, 4, 5, 5, 0, 3)
_TRACKS = (1, 1, 2, 3, 4, 1, 2, 3, 4)
_PLAYER = ("angelfish", "lion", "pufferfish", "angler", "johndory",
           "marlin", "orca", "shark", "angler", "lion")
_BUBBLES = {
    "BonusBubble2X": "2xbubble", "BonusBubbleFreeLife": "fishbubble",
    "BonusBubbleSpeed": "speedbubble", "BonusBubbleStar": "starbubble",
    "BonusBubbleStun": "stunbubble", "BonusBubbleShield": "shieldbubble",
    "BonusBubbleFeedingFury": "furybubble",
}
# Preserve source animation paths for the art pass. These IDs control the
# native behaviors and supply a similar silhouette when no override exists.
_FALLBACKS = {
    "angelfish": "angelfishb angelarcade clownfish clownblack butterflyfish bannerfish",
    "brineshrimp": "brinearcade brinearcade2 artemia tinygoby seahorse minnowred "
                   "snappingshrimp snappingshrimp2",
    "surgeonfish": "surgeonfishyellowtail sweetlips harlequinsweetlips harlequinsweetlipsadult",
    "lion": "lionarcade lioncolor",
    "angler": "anglerarcade anglermale viperfish lanternfish",
    "johndory": "jdb johndorysuck mola",
    "orca": "orcaarcade orca2 dolphin graywhale minke",
    "barracuda": "barracudablue pearlfish",
    "marlin": "marlinb marlinc marlind marline bluemarlin bluemarlin2",
    "parrot": "parrotcolor humphead latimeria",
    "pufferfish": "pufferfisharcade torpedoray torpedorayatlantic",
    "shark": "hammerhead tiger tigersr greatwhiteshark spottedshark whaleshark mermaidevil",
    "tuna": "tunab tunac bonito albacore bluefintuna mahimahi",
    "jellyfish": "boxjellyfish1 upsidedownjelly jellyfishc invisiblejellyfish",
    "mine": "mine3 mine4 minehidden",
    "oyster": "oyster- oysterb oysterb-",
}
_SPRITE = {name: i for i, name in enumerate(SPRITES)}
for _base, _variants in _FALLBACKS.items():
    _SPRITE.update(dict.fromkeys(_variants.split(), _SPRITE[_base]))
_BOSSES = ("sharkbossflyby.xml", "orcaboss.xml", "mermaidevil.xml")
_DECOR = {"openbraincoral", "openbraincoral2", "caribbeanopenbraincoral", "torpedoarea"}


def _folder(template):
    return normalized(template["animPath"]).rstrip("/")


def _tag(raw):
    # Some templates repeat attributes. The last declaration wins as in the
    # Deluxe converter. Keep this local to the two fingerprinted archives.
    return dict(re.findall(r'(\w+)\s*=\s*"([^"]*)"', raw.decode("cp1252")))


class _Archive:
    def __init__(self, archive, edition):
        prefix = f"FFD ({edition})/"
        self.zip = archive
        self.members = {normalized(n[len(prefix):]): n for n in archive.namelist()
                        if n.startswith(prefix) and not n.endswith("/")}
        self.templates = {}
        self.frames = {}

    def read(self, key):
        return self.zip.read(self.members[key])

    def fish(self, key):
        key = normalized(key)
        if key not in self.templates:
            opening = re.search(rb"<(?:fish|playerFish)\b[^>]*>", self.read(key))
            if not opening:
                raise ValueError(f"Missing fish template in {key}")
            self.templates[key] = _tag(opening[0])
        return self.templates[key]

    def geometry(self, fish):
        folder = _folder(fish)
        frame = folder + "/swim/swim_cycle.1.jpg"
        if frame not in self.frames:
            size = (0, 0)
            if frame in self.members:
                with Image.open(BytesIO(self.read(frame))) as image:
                    size = image.size
            self.frames[frame] = size
        w, h = self.frames[frame]
        collision = fish.get("collision")
        if collision:
            x0, y0, x1, y1 = map(float, collision.split(","))
            if x1 > x0 and y1 > y0:
                return ((x1-x0)/2, (y1-y0)/2, w/2, h/2,
                        (w-x0-x1)/2 if w else 0, (y0+y1-h)/2 if h else 0)
        # Unboxed swimmers should be edible even if a template omits a box.
        return (w/2 or 18, h/2 or 18, w/2, h/2, 0, 0)


def _stage(data, number, item):
    key = "config/stages/" + normalized(item.get("path")) + "/stage.xml"
    raw = data.read(key)
    if number in (22, 25, 26, 31, 42, 50, 72, 75):
        raw = re.sub(rb'"(?=[a-zA-Z]+\s*=)', b'" ', raw)
    if number == 74:
        raw = raw.replace(b'displayMenuImage="false" displayMenuImage="false"',
                          b'displayMenuImage="false"')
    return ET.fromstring(raw)


def _campaign(path, compile_record):
    # Verify the same file handle we read. ZIP members are never filesystem paths.
    result = []
    with Path(path).open("rb") as source:
        digest = hashlib.sha256()
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(chunk)
        edition = HASHES.get(digest.hexdigest())
        if not edition:
            raise ValueError("Expected an unmodified FFD (PC) or FFD (Xbox) 4.0 ZIP")
        source.seek(0)
        with ZipFile(source) as archive:
            data = _Archive(archive, edition)
            stages = ET.fromstring(data.read("config/stages/stagemanifest.xml")).findall("stage")
            if len(stages) != STAGES:
                raise ValueError("Expected 80 Director's Cut stages")
            for number, item in enumerate(stages, 1):
                try:
                    stage = _stage(data, number, item)
                    player = data.fish(stage.find("playerFish").get("config"))
                    bg = normalized(stage.find("environment").get("bgLayout")).rsplit("/", 1)[0]
                    groups = [(o, data.fish(o.get("template"))) for o in stage.findall("enemyFish")]
                    if compile_record:
                        result.append(_record(data, number, item, stage, player, bg, groups))
                    else:
                        variants = []
                        for _, fish in groups:
                            offsets = tuple(map(float, fish.get("hsvOffset", "0,0,0").split(",")))
                            variants.append((_folder(fish), offsets))
                        result.append((bg, _folder(player), variants))
                except (KeyError, ValueError, ET.ParseError, struct.error) as exc:
                    raise ValueError(f"Director's Cut stage {number} ({item.get('name')}): {exc}") from exc
    return result


def art_sources(path):
    """Return the backdrop, player and (folder, HSV offset) pairs in stage order."""
    return _campaign(path, compile_record=False)


def compile_levels(path) -> bytes:
    """Return 80 records of PREFIX + STAGE + 60 GROUP + EXTRA, no outer header."""
    return b"".join(_campaign(path, compile_record=True))


def _range(value):
    # Six Fury spawners in the last chapter have a stray '.0' on the upper
    # bound. Two original shark/hammerhead periods have their endpoints reversed.
    value = re.sub(r"(\d+\.5)\.0(?=\))", r"\1", value)
    pair = [float(n) for n in value.strip("()").split(",")]
    return min(pair), max(pair)


def _rules(group, sizes):
    rows = {}
    for node in group.findall("spawnInfo"):
        lo, hi = _range(node.get("respawnFreq"))
        # A 999999999-second sentinel exceeds signed 32-bit tick range.
        rows[float(node.get("playerSize"))] = (
            int(node.get("maxCount")),
            *(max(1, round(min(100000.0, n) * 30)) for n in (lo, hi)))
    active = [rows.get(max((k for k in rows if k <= size), default=None), (0, 0, 0))
              for size in sizes]
    return [v for col in zip(*active) for v in col]


def _group(data, group, fish, sizes, width, keep_minnows=False):
    path = normalized(group.get("template")).split("/")[-1]
    name = _folder(fish).split("/")[-1]
    cls = fish["class"]
    decor = name.startswith("mbg") or name in _DECOR
    # The cucumber's half-point reward would vanish in a PSP integer slot.
    value = float(fish["foodValue"])
    food = max(1, int(value)) if value > 0 else int(value)
    if decor:
        sprite, kind = _SPRITE["starbubble"], 12
    elif cls in _BUBBLES:
        # Mystery bubbles and tickets carry a real effect in the XML class.
        sprite, kind = _SPRITE[_BUBBLES[cls]], 12
    else:
        sprite = _SPRITE[name]
        if path in _BOSSES:
            kind = 4
        elif path == "oysterfast.xml":
            kind = 11
        elif cls == "SuicideFish":
            kind = 7 if food < 0 else 1
        else:
            kind = 0 if cls == "AngelFish" else KINDS[cls]
    if kind < 7:
        food = max(0, food)
    fixed = []
    for node in group.findall("staticSpawn"):
        x, y = (int(float(n)) for n in node.get("pos").split(","))
        if not decor:
            fixed.extend((x, y, int(node.get("doRespawn") == "true")))
    if len(fixed) > 3 * PLACEMENTS:
        raise ValueError(f"Too many placements for {path}")
    # The two rightmost shells in each of stages 67 and 72 are outside
    # stageWidth. Fit just that group, retaining its horizontal order and
    # the half-width of a scaled 100-pixel shell at the right edge.
    if kind in (10, 11) and fixed and max(fixed[::3]) > width:
        factor = (width - 50 * float(fish["scale"])) / max(fixed[::3])
        fixed[::3] = [round(x * factor) for x in fixed[::3]]
    fixed.extend([0] * (3 * PLACEMENTS - len(fixed)))
    rates = [0]*9 if decor else _rules(group, sizes)
    if keep_minnows:
        # Andy Challenge needs 700 points in the last PSP tier, but the
        # remaining finite prey give at most 560. Retain the preceding
        # minnow cap and delay so eating the limited fish early is safe.
        for i in (2, 5, 8):
            rates[i] = rates[i-1]
    # Stage 9's clownfish lacks a poolSize. Its largest spawn cap is five.
    pool = int(group.get("poolSize") or max(rates[:3]))
    if not 1 <= pool <= 1000:
        raise ValueError(f"Invalid pool size for {path}")
    edge = EDGES.index(fish["spawnType"].lower().replace("offscreenlr", "offstagelr"))
    rx, ry, *frame = data.geometry(fish)
    return GROUP.pack(
        sprite, kind, food, pool, group.get("mode") == "onlyUneaten",
        int(fish.get("schoolSize", 0)), edge, int(fish.get("hsvOffset", "0").split(",")[0]),
        float(fish["size"]), 1 if decor else float(fish["scale"]), *_range(fish["maxSpeedX"]),
        float(fish.get("sightDist", 0)), max(map(abs, _range(fish["maxSpeedY"]))), rx, ry,
        *rates, *fixed, *hotspot(fish),
        *_range(fish.get("wanderStateChangeFreq", "0")),
        *_range(fish.get("wanderMoveChangeFreq", "0")),
        float(fish["accelRate"]), float(fish.get("dragRate", 0)), *frame)


def _ascii(value):
    text = " ".join(value.replace("\\n", " ").split())
    text = text.translate(str.maketrans({"‘": "'", "’": "'", "“": '"', "”": '"',
                                        "–": "-", "—": "-", "…": "..."}))
    return text.encode("ascii", "replace").decode("ascii")


def _briefing(data, item, number, mode):
    path = "config/stages/" + normalized(item.get("path")) + "/startscreen.xml"
    # Three screens contain malformed attributes on other image/layout nodes.
    xml = re.sub(rb"<!--.*?-->", b"", data.read(path), flags=re.S)
    fields = [_tag(tag) for tag in re.findall(rb'<textSub\b[^>]*>', xml)]
    text = {t["name"]: _ascii(t["string"]) for t in fields}
    tagline = text["tagline"]
    intro, advice = text["para1"], text["para2"]
    intro = intro.replace("Use your mouse", "Use the analog stick or D-pad")
    if number == 1:
        intro = intro.partition(" Click ")[0]  # PC-only link to the help panel.
    advice = (advice.replace("Click your left mouse button", "Press Cross or L")
              .replace("the left mouse button", "Cross or L")
              .replace("left mouse button", "Cross or L")
              .replace("Hold down the SPACE BAR", "Press Square or R")
              .replace("Hold down the RIGHT M0USE BUTTON", "Press Square or R"))
    if number == 68:
        # Drop the PC-specific growth meter hint and fix the last sentence.
        advice = advice.rsplit(". ", 1)[-1].replace("wach", "watch")
    # The challenge screens use a graphic instead of body text. Fill just
    # the missing objective line with the native win condition.
    objective = text["objectiveText"]
    if not objective:
        objective = ("Grow large enough to advance.", "Eat as many as you can before time runs out.",
                     "Reach the growth target.", "Collect tickets for extra lives.",
                     "Survive until the timer reaches zero.")[mode]
        if number == 47:
            objective = "Use Square or R to catch prey with J.D.'s suction."
        elif number == 67:
            objective = "Lure predators into eating all 19 pearls."
        elif number in (66, 76, 80):
            objective = "Grow large enough to eat the boss."
    # Retain long paragraphs across the two text fields. The two overlong
    # briefings lose only incidental prose, preserving their play instructions.
    if number == 76:
        intro = re.sub(r", [^,]+,", ",", intro, count=1)
        advice = re.sub(r"(?<=\. )[^.]+\.\.\. ", "", advice, count=1)
    elif number == 77:
        intro = re.sub(r"(?<=\. )[^,]+, ", "", intro, count=1)
        advice = re.sub(r"(?<=! )[^.]+\.\.\. ", "", advice, count=1)
    if len(intro) > 255 or len(advice) > 223:
        body = " ".join((intro, advice)).strip()
        low = max(1, len(body) - 224)
        cuts = [i for i in range(low, min(256, len(body))) if body[i] == " "]
        if not cuts:
            raise ValueError("Briefing exceeds PSP text capacity")
        split = min(cuts, key=lambda i: (body[i-1] not in ".!?", abs(2*i-len(body))))
        intro, advice = body[:split], body[split+1:]
    values = (tagline, intro, advice, objective, text["timeObjectiveText"] or objective)
    if any(len(s) >= limit for s, limit in zip(values, (64, 256, 224, 64, 64))):
        raise ValueError("Briefing exceeds PSP text capacity")
    return [s.encode("ascii") for s in values]


def _record(data, number, item, stage, player, bg, groups):
    mode = MODES.index(stage.get("type"))
    x, y = (round(float(v)) for v in item.get("mapPos").split(","))
    backdrop = BACKGROUNDS.index(bg.split("/")[-1])
    track = normalized(stage.find("music").get("gameMusic"))
    match = re.fullmatch(r"resources/music/track(\d)\.wav", track)
    music = _TRACKS[int(match[1])] if match else 4
    player_id = int(_folder(player).split("/")[-1].removeprefix("player"))
    sprite = _SPRITE[_PLAYER[player_id-1]]
    minutes, seconds = map(int, stage.get("time").split(":"))
    tiers = stage.findall("playerFish/size")
    if not 2 <= len(tiers) <= 5 or not 1 <= len(groups) <= GROUPS:
        raise ValueError("Unsupported stage layout")
    # PSP has three active tiers. Keep the initial, first growth and largest
    # playable sizes, including the boss-eating tier. The last XML row is
    # always the finish marker, not a size at which new fish can spawn.
    rows = (0, min(1, len(tiers)-2), len(tiers)-2)
    sizes = [float(tiers[i].get("size")) for i in rows]
    scales = [float(tiers[i].get("scale")) for i in rows]
    markers = (1, 3 if len(tiers) == 5 else min(2, len(tiers)-1), len(tiers)-1)
    thresholds = [int(tiers[i].get("targetScore")) for i in markers]
    bonus = mode == 1
    goal = sum(int(o.get("poolSize")) for o, _ in groups if o.get("mode") == "onlyUneaten") \
        if bonus else thresholds[-1]
    finale = any(normalized(o.get("template")).split("/")[-1] in _BOSSES for o, _ in groups)
    rx, ry, *frame = data.geometry(player)
    title = _ascii(item.get("name")).encode("ascii")
    name = _ascii(player["name"]).encode("ascii")
    if len(title) >= 32 or len(name) >= 8:
        raise ValueError("Stage or player name too long")
    record = bytearray(PREFIX.pack(mode, x, y, backdrop))
    record.extend(STAGE.pack(
        title, name, int(stage.get("stageWidth")), int(stage.get("stageHeight")),
        music, _BASE_BG[backdrop], sprite, minutes * 60 + seconds, bonus, goal,
        len(groups), finale, *(float(player[k]) for k in ("accelRate", "maxSpeedX", "drag", "fluidDrag")),
        rx, ry, *thresholds, *sizes, *scales))
    for i, (node, fish) in enumerate(groups):
        record.extend(_group(data, node, fish, sizes, int(stage.get("stageWidth")),
                             keep_minnows=number == 78 and i == 0))
    record.extend(bytes((GROUPS-len(groups))*GROUP.size))
    mermaid = data.fish("config/fish/mermaid.xml")
    star = data.fish("config/fish/fallingbonus.xml")
    record.extend(EXTRA.pack(
        *hotspot(player), *frame, int(player.get("eatFinishFrame", 3)), sprite,
        *_range(mermaid["maxSpeedX"]), float(mermaid["accelRate"]), float(mermaid["scale"]),
        float(star["accelRate"]), float(star["scale"]), int(star["foodValue"]),
        *_briefing(data, item, number, mode)))
    return record
