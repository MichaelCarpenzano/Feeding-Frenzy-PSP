"""Compile the Deluxe screensaver stages into deterministic swim schedules."""
from io import BytesIO
from math import ceil
from random import Random
import re
from xml.etree import ElementTree as ET

from PIL import Image
from catalog_saf import normalized


def limits(value):
    values = [float(part) for part in value.strip("()").split(",")]
    return values[0], values[-1]


def swim_group(archive, group, size, styles, species, rng):
    from pack_art import SEQUENCES
    # A few templates repeat sightDist. Extract the same tag as pack_levels.
    path = normalized(group.get("template"))
    tag = re.match(rb"\s*<fish\b[^>]*>", archive[path].data)
    fish = dict(re.findall(r'(\w+)\s*=\s*"([^"]*)"', tag[0].decode("ascii")))
    name = species[normalized(fish["animPath"]).strip("/").split("/")[-1]]
    hsv = tuple(map(float, fish.get("hsvOffset", "0,0,0").split(",")))
    skin = styles[name, hsv][0] if any(hsv) else 0
    rules = {float(n.get("playerSize")): n for n in group.findall("spawnInfo")}
    rule = rules[max(k for k in rules if k <= size)]
    capacity = min(int(group.get("poolSize")), int(rule.get("maxCount")))
    batch = min(capacity, int(fish.get("schoolSize", 1)))
    slots = ceil(capacity / batch)
    delay = limits(rule.get("respawnFreq"))
    edge = {"offstagelr": 0, "offscreenlr": 0, "offstagebottom": -1,
            "offstagetop": 1}[fish["spawnType"].lower()]
    speed = limits(fish["maxSpeedY" if edge else "maxSpeedX"])
    drift = limits(fish["maxSpeedX" if edge else "maxSpeedY"])[1]
    scale = float(fish["scale"])
    spacing = float(fish.get("schoolDist", 0))
    frame = "resources/" + SEQUENCES[name][0].format(1)
    with Image.open(BytesIO(archive[frame].data)) as image:
        extent = image.height if edge else image.width
    # The aquarium uses the original 480-unit stage height. The longer
    # widescreen traversal includes the last fish leaving each school.
    span = (480 if edge else 480*480/272) + extent*scale + 24
    # A slot is reused only after its last fish has exited. Close the loop
    # with the same constraint so the pool cap also holds at wraparound.
    waves = []
    ends = [0]*slots
    time = 0
    for i in range(12):
        slot = i % slots
        count = min(batch, capacity - slot*batch)
        time = max(ends[slot], time + max(1, round(30*rng.uniform(*delay))))
        length = ceil(30*(span + (count-1)*spacing)/rng.uniform(*speed))
        ends[slot] = time + length
        waves.append((time, length, count))
    period = max(time + 1, max(end - waves[i][0] for i, end in enumerate(ends)))
    entries = ",".join("{%d,%d,%d}" % w for w in waves)
    return (f"    {{SPR_{name},{skin},{edge},{scale}f,{spacing}f,{drift}f,{period},"
            f"{{{entries}}}}},")


def aquarium_tables(archive, styles=None):
    from pack_art import SCENES, SWIMS, campaign_styles
    if styles is None:
        styles = campaign_styles(archive)[0]
    species = {folder: key for key, (folder, _) in SWIMS.items()}
    species.update(jellyfish="JELLY", mine="MINE")
    manifest = ET.fromstring(archive["config/stages/ssmanifest.xml"].data)
    pages = manifest.findall("stage")
    if [normalized(n.get("path")) for n in pages] != ["ss_"+s for s in SCENES]:
        raise ValueError("Unexpected screensaver stages")
    lines = [
        "typedef struct { unsigned start; unsigned short duration,count; } AquariumWave;",
        "typedef struct { int sprite,skin,edge; float scale,spacing,drift;",
        "    unsigned period; AquariumWave waves[12]; } AquariumGroup;",
        "static const AquariumGroup ART_AQUARIUM[] = {",
    ]
    offsets = [0]
    for i, page in enumerate(pages):
        path = "config/stages/" + normalized(page.get("path")) + "/stage.xml"
        stage = ET.fromstring(archive[path].data)
        size = float(stage.find("playerFish/size").get("size"))
        rng = Random(0xfeed + i)
        groups = stage.findall("enemyFish")
        lines.extend(swim_group(archive, g, size, styles, species, rng) for g in groups)
        offsets.append(offsets[-1] + len(groups))
    lines += ["};", "static const unsigned char ART_AQUARIUM_OFFSET[] = {" +
              ",".join(map(str, offsets)) + "};"]
    return lines
