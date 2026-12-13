"""Compile the supplied Deluxe campaign into the fixed-width levels.h records."""
import argparse
from io import BytesIO
from PIL import Image
from pathlib import Path
import re
import struct
from zlib import crc32

from catalog_saf import normalized, read_archive, xml_root


GROUP = struct.Struct("<8i8f9i18i14f")
STAGE = struct.Struct("<32s8s10i6f3i6f")
GROUPS, PLACEMENTS = 15, 6
EXTRA = struct.Struct("<8f2i6fi64s256s224s64s64s")
STAGE_BYTES = STAGE.size + GROUPS * GROUP.size + EXTRA.size
BONUS_GOALS = [38, 40, 40, 54, 6, 48, 25, 16, 60, 40]

# Indices match sprites.h. Animation directories identify variants of the same fish.
SPRITES = (
    "angelfish", "brineshrimp", "surgeonfish", "lion", "angler", "johndory",
    "orca", "barracuda", "marlin", "parrot", "pufferfish", "shark", "tuna",
    "mermaid", "jellyfish", "mine", "oyster", "pearl", "blackpearl",
    "2xbubble", "furybubble", "fishbubble", "shieldbubble", "speedbubble",
    "starbubble", "stunbubble",
)
BACKDROPS = ("sunkentreasure", "starfish", "potterycave", "deepsea", "lostcity", "bigridge")
EDGES = ("offstagelr", "offstagebottom", "offstagetop")
KINDS = {
    "BrineShrimp": 0, "SoldierFish": 0, "ChaserFish": 1, "Shark": 1, "FlyByFish": 2,
    "Barracuda": 3, "PufferFish": 5, "GoldenMinnow": 6, "PoisonMinnow": 7,
    "BasicJellyFish": 8, "Mine": 9, "Oyster": 10,
}

# Keep the Deluxe briefings and their line breaks around the control hints.
# Stage 9 spells M0USE with a zero. Suction starts on a press on PSP.
CONTROL_HINTS = {
    "click your left\nmouse button": "press\nCross or L",
    "by clicking\nthe left mouse button": "by pressing\nCross or L",
    " Hold down the\nRIGHT M0USE BUTTON": "\nPress Square or R",
    "use the right mouse button": "press Square or R",
    "(left mouse button)": "(Cross or L)",
    "tap the left mouse button": "tap Cross or L",
    "right-click": "press Square or R",
}


def screen_copy(screen, key, limit):
    raw = next(n.attrib["string"] for n in screen.findall("textSub") if n.get("name") == key)
    text = "\n".join(line.strip() for line in raw.strip().split("\\n")).rstrip()
    if key in ("para1", "para2"):
        # Replace the opening mouse tutorial as a whole to fit two lines.
        text = re.sub(r"Use your mouse to\n[^.]*\.",
                      "Use the analog stick\nor D-pad to steer Andy through these waters.", text)
        for source, replacement in CONTROL_HINTS.items():
            text = text.replace(source, replacement)
    if len(text) >= limit:
        raise ValueError(f"Oversized prompt {text!r}")
    return text.encode("ascii")


def illustration(screen, default):
    path = next((normalized(n.get("file")) for n in screen.iter("image")
                 if n.get("name") == "extraButton"), "")
    if "greenfish" in path:
        return SPRITES.index("brineshrimp")
    if "puff_cycle" in path:
        return 28
    return next((i for i, key in enumerate(SPRITES) if "/" + key in path), default)


def hotspot(template):
    return map(float, template.get("hotSpot", "0,0,0,0").split(","))


def sprite(template):
    return SPRITES.index(normalized(template["animPath"]).rstrip("/").split("/")[-1])


def geometry(archive, template):
    path = normalized(template["animPath"]).rstrip("/") + "/swim/swim_cycle.1.jpg"
    if path not in archive:
        return (*radii(template), 0, 0, 0, 0)
    with Image.open(BytesIO(archive[path].data)) as frame:
        w, h = frame.size
    left, top, right, bottom = map(float, template.get("collision", f"0,0,{w},{h}").split(","))
    # Frames in the supplied game face left. Body centers in the PSP engine
    # face right, so a positive bodyX is toward the head.
    return ((right-left)/2, (bottom-top)/2, w/2, h/2, (w-left-right)/2, (top+bottom-h)/2)


def radii(template):
    if "collision" in template:
        left, top, right, bottom = map(float, template["collision"].split(","))
        return (right - left) / 2, (bottom - top) / 2
    # Reuse the species box for missing variants. Approximate the unboxed minnow
    # by its body, excluding the tail, and bubbles by their visible diameter.
    return {"barracuda": (98.5, 28), "tuna": (81.5, 33.5),
            "brineshrimp": (24, 12)}.get(SPRITES[sprite(template)], (18, 18))


def bounds(value):
    parts = [float(n) for n in value.strip("()").split(",")]
    if len(parts) not in (1, 2) or parts[0] > parts[-1]:
        raise ValueError(f"Invalid range {value}")
    return parts[0], parts[-1]


def spawn_rates(group, sizes):
    # Largest applicable size wins. For duplicate thresholds (stage 31 sharks)
    # prefer the last declaration. Ignore thresholds beyond the final playable size.
    rules = {}
    for node in group.findall("spawnInfo"):
        lo, hi = bounds(node.attrib["respawnFreq"])
        rules[float(node.attrib["playerSize"])] = (
            int(node.attrib["maxCount"]), max(1, int(lo * 30 + 0.5)), max(1, int(hi * 30 + 0.5)))
    rows = []
    for size in sizes:
        key = max((k for k in rules if k <= size), default=None)
        rows.append(rules.get(key, (0, 0, 0)))
    return [v for column in zip(*rows) for v in column]


def pack_group(archive, group, sizes):
    path = normalized(group.attrib["template"])
    # Some Windows templates repeat sightDist. Read only the opening tag,
    # choosing the final value rather than rejecting the entire template.
    tag = re.match(rb"\s*<fish\b[^>]*>", archive[path].data)
    if not tag:
        raise ValueError(f"Expected a fish template in {path}")
    fish = dict(re.findall(r'(\w+)\s*=\s*"([^"]*)"', tag[0].decode("ascii")))
    cls = fish["class"]
    if path.endswith("/sharkbossflyby.xml"):
        kind = 4
    elif path.endswith("/oysterfast.xml"):
        kind = 11
    else:
        kind = 12 if cls.startswith("BonusBubble") else KINDS[cls]
    fixed = []
    for node in group.findall("staticSpawn"):
        x, y = map(int, node.attrib["pos"].split(","))
        fixed.extend((x, y, int(node.attrib["doRespawn"] == "true")))
    if len(fixed) > 3 * PLACEMENTS:
        raise ValueError(f"Too many fixed placements for {path}")
    fixed.extend([0] * (3 * PLACEMENTS - len(fixed)))
    rx, ry, *frame = geometry(archive, fish)
    return GROUP.pack(
        sprite(fish), kind, int(fish["foodValue"]), int(group.attrib["poolSize"]),
        group.get("mode") == "onlyUneaten", int(fish.get("schoolSize", 0)),
        EDGES.index(fish["spawnType"].lower()), int(fish.get("hsvOffset", "0").split(",")[0]),
        float(fish["size"]), float(fish["scale"]), *bounds(fish["maxSpeedX"]),
        float(fish["sightDist"]), bounds(fish["maxSpeedY"])[1], rx, ry,
        *spawn_rates(group, sizes), *fixed, *hotspot(fish),
        *bounds(fish.get("wanderStateChangeFreq", "0")),
        *bounds(fish.get("wanderMoveChangeFreq", "0")),
        float(fish.get("accelRate", 0)), float(fish.get("dragRate", 0)), *frame)


def compile_levels(archive) -> bytes:
    manifest = xml_root(archive["config/stages/stagemanifest.xml"].data)
    mermaid = xml_root(archive["config/fish/mermaid.xml"].data)
    star = xml_root(archive["config/fish/fallingbonus.xml"].data)
    player = ""
    data = bytearray()
    bonus_goals = []
    count = groups = rules = placements = 0
    for item in manifest:
        if item.tag == "fishChange":
            player = item.attrib["name"]
        if item.tag != "stage":
            continue
        count += 1
        path = "config/stages/" + normalized(item.attrib["path"]) + "/stage.xml"
        stage = xml_root(archive[path].data)
        title = item.attrib["name"].encode("ascii")
        enemies = stage.findall("enemyFish")
        bonus = stage.get("type") == "timedBonus"
        tiers = stage.findall("playerFish/size")
        if len(title) >= 32 or len(player) >= 8 or len(enemies) > GROUPS or len(tiers) != (2 if bonus else 4):
            raise ValueError(f"Unsupported stage layout in {path}")
        thresholds = [int(t.attrib["targetScore"]) for t in tiers[1:]]
        playable = tiers[:-1]
        if bonus:
            playable *= 3
            thresholds *= 3
            goal = sum(int(g.attrib["poolSize"]) for g in enemies if g.get("mode") == "onlyUneaten")
            bonus_goals.append(goal)
        else:
            goal = thresholds[-1]
        sizes = [float(t.attrib["size"]) for t in playable]
        scales = [float(t.attrib["scale"]) for t in playable]
        player_path = normalized(stage.find("playerFish").attrib["config"])
        template = xml_root(archive[player_path].data).attrib
        backdrop = normalized(stage.find("environment").attrib["bgLayout"]).split("/")[-2]
        track = normalized(stage.find("music").attrib["gameMusic"])
        minutes, seconds = map(int, stage.attrib["time"].split(":"))
        rx, ry, *frame = geometry(archive, template)
        data.extend(STAGE.pack(
            title, player.encode("ascii"), int(stage.attrib["stageWidth"]), int(stage.attrib["stageHeight"]),
            int(re.fullmatch(r"resources/music/track([1-4])\.wav", track)[1]), BACKDROPS.index(backdrop),
            sprite(template), 60 * minutes + seconds, bonus, goal, len(enemies), count == 40,
            *(float(template[k]) for k in ("accelRate", "maxSpeedX", "drag", "fluidDrag")), rx, ry, *thresholds, *sizes, *scales))
        for enemy in enemies:
            data.extend(pack_group(archive, enemy, sizes))
            groups += 1
            rules += len(enemy.findall("spawnInfo"))
            placements += len(enemy.findall("staticSpawn"))
        data.extend(bytes(GROUP.size * (GROUPS - len(enemies))))
        screen = xml_root(archive[path.replace("/stage.xml", "/startscreen.xml")].data)
        data.extend(EXTRA.pack(
            *hotspot(template), *frame, int(template.get("eatFinishFrame", 3)), illustration(screen, sprite(template)),
            *bounds(mermaid.get("maxSpeedX")), float(mermaid.get("accelRate")), float(mermaid.get("scale")),
            float(star.get("accelRate")), float(star.get("scale")), int(star.get("foodValue")),
            screen_copy(screen, "tagline", 64), screen_copy(screen, "para1", 256),
            screen_copy(screen, "para2", 224), screen_copy(screen, "objectiveText", 64),
            screen_copy(screen, "timeObjectiveText", 64)))
    if (count, groups, rules, placements) != (40, 343, 646, 45) or bonus_goals != BONUS_GOALS:
        raise ValueError("Expected the complete 40-stage Windows Deluxe campaign")
    return struct.pack("<4sIII", b"FFL2", count, STAGE_BYTES, crc32(data)) + data


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    target = parser.parse_args().destination / "levels.bin"
    payload = compile_levels(read_archive())
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(payload)
    print(f"{target} ({len(payload):,} bytes, 40 stages, 343 groups, 646 spawn rules, 45 placements)")
