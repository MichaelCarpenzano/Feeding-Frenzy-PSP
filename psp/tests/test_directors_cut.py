"""Stage-level checks with the local, unmodified Director's Cut release ZIPs."""
from collections import Counter
from io import BytesIO
import math
import os
from pathlib import Path
import re
import struct
import sys
import tempfile
import unittest
from xml.etree import ElementTree
from zipfile import ZipFile
from zlib import crc32

import numpy as np
from PIL import Image

PSP = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PSP.parent / "tools"))
import directors_cut as dc
import dlc_pack


def unpack(payload, index):
    offset = index * dc.RECORD_BYTES
    mode = dc.PREFIX.unpack_from(payload, offset)
    offset += dc.PREFIX.size
    stage = dc.STAGE.unpack_from(payload, offset)
    offset += dc.STAGE.size
    groups = [dc.GROUP.unpack_from(payload, offset + i * dc.GROUP.size)
              for i in range(stage[10])]
    offset += dc.GROUPS * dc.GROUP.size
    return mode, stage, groups, dc.EXTRA.unpack_from(payload, offset)


class DirectorsCut(unittest.TestCase):
    def test_foreign_zip_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp, "FFD (PC).zip")
            path.write_bytes(b"PK")
            for convert in (dc.compile_levels, dc.art_sources):
                with self.assertRaisesRegex(ValueError, "unmodified"):
                    convert(path)

    def test_layout(self):
        self.assertEqual((dc.PREFIX.size, dc.STAGE.size, dc.GROUP.size, dc.EXTRA.size),
                         (16, 140, 384, 740))
        self.assertEqual(dc.RECORD_BYTES, 23936)
        self.assertEqual(dlc_pack.MAP_SIZE, 686560)

    def test_pack_header_and_integrity(self):
        # Exercise the envelope without requiring either expansion ZIP.
        fixed = 80*dlc_pack.STRIDE + 15*dlc_pack.BG_SIZE + dlc_pack.NPC_SIZE + dlc_pack.HERO_SIZE
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp, dlc_pack.FILENAME)
            length = fixed + 9*dlc_pack.MAP_SIZE
            checksum = crc32(bytes(length))
            for tag in (1, 3, 2):
                header = dlc_pack.HEADER.pack(
                    b"FFDC", tag, 80, dlc_pack.STRIDE, 0, 15, 1, length, checksum,
                    dlc_pack.TITLE.encode(), 1, 9, 0, 0, 0, 0, 0)[:-4]
                with path.open("wb") as out:
                    out.write(header + struct.pack("<I", crc32(header)))
                    out.truncate(dlc_pack.HEADER.size+length)
                if tag == 2:
                    self.assertEqual(dlc_pack.validate_pack(path), 2)
                else:
                    with self.assertRaisesRegex(ValueError, "Unsupported"):
                        dlc_pack.validate_pack(path)
            with path.open("r+b") as out:
                out.seek(-1, 2)
                out.write(b"\x01")
            with self.assertRaisesRegex(ValueError, "checksum"):
                dlc_pack.validate_pack(path)
            with path.open("r+b") as out:
                out.truncate(dlc_pack.HEADER.size + length - 1)
            with self.assertRaisesRegex(ValueError, "truncated"):
                dlc_pack.validate_pack(path)

    def check_scrolling_map(self, art, index, fish, left, top):
        data = art.challenge_map(index)
        self.assertEqual(len(data), dlc_pack.MAP_SIZE)
        words = np.frombuffer(data, dtype="<u2")
        a = words[:386*480].reshape(480, 386)
        b = words[386*480:644*480].reshape(480, 258)
        card = words[644*480:].reshape(140, 244)
        np.testing.assert_array_equal(a[:, 0], a[:, 1])
        np.testing.assert_array_equal(b[:, -1], b[:, -2])
        np.testing.assert_array_equal(a[:, -2:], b[:, :2])
        chart = np.hstack((a[:, 1:-1], b[:, 1:-1]))
        self.assertTrue(np.all(chart >> 12 == 15))
        self.assertTrue(np.all(((chart[440:457, 232:409] >> 8) & 15) >= 6))
        self.assertFalse(card[[0, -1], :].any() or card[:, [0, -1]].any())

        # Validate against the original marker at the unscaled XML position.
        with Image.open(BytesIO(art[f"resources/menus/infoframe{index}.jpg"].data)) as src:
            original = src.convert("RGBA")
        with Image.open(BytesIO(art["resources/menus/mapbg.jpg"].data)) as src:
            clean = np.array(src.convert("RGBA"))
        marker = original.crop((left, top, left+fish.width, top+fish.height))
        marker.alpha_composite(fish)
        visible = np.asarray(fish)[:, :, 3] == 255
        self.assertTrue(visible.any())
        expected = np.asarray(marker, dtype=np.int16)
        region = chart[top:top+fish.height, left:left+fish.width]
        for channel in range(3):
            actual = ((region >> (4*channel)) & 15).astype(np.int16)*17
            self.assertLessEqual(np.abs(actual-expected[:, :, channel])[visible].max(), 16)

        # Recombining the detached caption and the clean backdrop should
        # recover the original type, ornaments and shadows within one step.
        bg = clean[105:243, :242, :3].astype(float)
        src = np.asarray(original)[105:243, :242, :3]
        crop = card[1:-1, 1:-1]
        alpha = (crop >> 12)/15
        self.assertTrue(np.all(alpha[36:114, 22:211] == 1))
        self.assertEqual(alpha[0, 0], 0)
        if index == 7:
            for x, y in ((18, 126), (220, 126), (18, 225), (216, 225)):
                self.assertGreater(alpha[y-105, x], 0)
        for channel in range(3):
            rgb = ((crop >> (4*channel)) & 15)*17
            diff = np.abs(bg[:, :, channel]*(1-alpha) + rgb*alpha - src[:, :, channel])
            self.assertLessEqual(max(diff[:120, :214].max(), diff[:48].max(),
                                     diff[alpha > 0].max()), 17)
        restored = dlc_pack.pixels4444(clean, True)
        np.testing.assert_array_equal(chart[120:225, 14:215], restored[120:225, 14:215])

    def check_markers(self, path, variant):
        with ZipFile(path) as archive:
            data = dc._Archive(archive, variant)
            art = dlc_pack.Resources(archive)
            stages = ElementTree.fromstring(data.read("config/stages/stagemanifest.xml")).findall("stage")
            for number, index in dlc_pack.CHALLENGES.items():
                with self.subTest(stage=number, panel=index):
                    folder = dc.normalized(stages[number-1].get("path"))
                    start = data.read(f"config/stages/{folder}/startscreen.xml")
                    include = dc._tag(re.search(rb"<include\b[^>]*>", start)[0])
                    # These layouts contain unescaped markup in placeholders.
                    layout = re.sub(rb"<!--.*?-->", b"", data.read(dc.normalized(include["file"])), flags=re.S)
                    group = dc._tag(re.search(rb'<group name="continueBtnGroup"[^>]*>', layout)[0])
                    button = dc._tag(re.search(rb'<imageButton name="continueBtn"[^>]*>', layout)[0])
                    self.assertEqual(button["action"], "stageStart")
                    self.assertIn(f"infoframe{index}.jpg".encode(), layout.lower())
                    left, top = (int(group[k])+int(button.get(k, 0)) for k in "xy")
                    fish = dlc_pack.sprite(art, button["overImg"])
                    self.check_scrolling_map(art, index, fish, left, top)

    def check_campaign(self, variant):
        local = PSP / ".builder" / "expanded40" / variant.lower() / f"FFD ({variant}).zip"
        path = Path(os.getenv(f"FFD_{variant.upper()}_ZIP") or local)
        if not path.exists():
            self.skipTest(f"Missing local {variant} archive")
        records = dc.compile_levels(path)
        art = dc.art_sources(path)
        self.assertEqual(len(records), 80 * dc.RECORD_BYTES)
        self.assertEqual(len(art), 80)
        stages = [unpack(records, i) for i in range(80)]
        self.assertEqual(Counter(meta[0] for meta, *_ in stages),
                         {0: 50, 1: 13, 2: 9, 3: 5, 4: 3})
        self.assertEqual({i for i, (meta, *_) in enumerate(stages, 1) if meta[0] == 2},
                         set(dlc_pack.CHALLENGES))
        self.assertEqual({meta[3] for meta, *_ in stages}, set(range(15)))
        self.assertEqual(sum(len(g) for _, _, g, _ in stages), 1163)
        self.assertEqual([j for j, (_, s, _, _) in enumerate(stages, 1) if s[11]], [66, 76, 80])
        self.assertEqual([s[9] for _, s, _, _ in stages if s[8]],
                         [38, 40, 40, 54, 50, 6, 48, 25, 16, 30, 60, 40, 75])
        self.assertEqual([j for j, (_, s, _, _) in enumerate(stages, 1) if not s[7]],
                         [24, 25, 26, 48, 49, 73])
        for j, ((meta, s, groups, extra), (bg, player, variants)) in enumerate(zip(stages, art), 1):
            with self.subTest(stage=j):
                self.assertEqual(bg, "resources/backdrops/" + dc.BACKGROUNDS[meta[3]])
                self.assertRegex(player, r"^resources/player([1-9]|10)$")
                self.assertEqual(len(variants), len(groups))
                for folder, hsv in variants:
                    self.assertTrue(folder.startswith("resources/"))
                    self.assertEqual(len(hsv), 3)
                    self.assertTrue(all(math.isfinite(component) for component in hsv))
                self.assertTrue(s[0].split(b"\0")[0] and s[1].split(b"\0")[0])
                self.assertEqual(s[8], meta[0] == 1)
                self.assertEqual(s[9], sum(g[3] for g in groups if g[4]) if s[8] else s[20])
                self.assertTrue(1 <= s[10] <= 60)
                self.assertTrue(0 <= s[7] <= 5999)
                self.assertTrue(all(0 < n and math.isfinite(n) for n in s[18:27]))
                self.assertTrue(s[18] <= s[19] <= s[20] and s[21] <= s[22] <= s[23])
                self.assertTrue(extra[-2].strip(b"\0") and extra[-1].strip(b"\0"))
                self.assertNotRegex(b" ".join(extra[-5:]).lower(), rb"m[0o]use|click|space bar")
                for g in groups:
                    self.assertTrue(0 <= g[0] < 26 and 0 <= g[1] <= 12 and 1 <= g[3] <= 1000)
                    self.assertTrue(0 < g[9] <= 3 and g[14] > 0 and g[15] > 0)
                    self.assertTrue(all(0 <= g[19+i] <= g[22+i] <= 3000000 for i in range(3)))
                    if g[1] in (10, 11):
                        for i in range(25, 82, 3):
                            if g[i]:
                                self.assertTrue(0 < g[i] <= s[2] and 0 < g[i+1] <= s[3])
                if meta[0] in (0, 2):
                    # Each playable tier needs a way to gain food. The C test
                    # checks actual consumption, including finite populations.
                    for t in range(3):
                        self.assertTrue(any(g[2] > 0 and
                            ((g[1] in (0, 1, 2, 5, 6) and g[8] < s[21+t] and g[16+t])
                             or (g[1] in (10, 11) and g[25])) for g in groups))
        self.assertEqual(stages[74][1][10], 60)
        self.assertEqual(stages[78][1][7], 5999)
        self.assertEqual(stages[-1][1][0].rstrip(b"\0"), b"Final Match")
        self.assertEqual(stages[79][1][18:21], (500, 1500, 2000))
        self.assertEqual(stages[8][2][2][3], 5)
        self.assertIn(b"suction", stages[46][3][-2])
        self.assertIn(b"predators", stages[66][3][-2])
        self.assertEqual(stages[77][2][0][16:19], (7, 5, 5))
        self.assertEqual(sum(bool(g[i]) for g in stages[66][2] for i in range(25, 82, 3)), 19)
        self.check_markers(path, variant)

    def test_pc(self):
        self.check_campaign("PC")

    def test_xbox(self):
        self.check_campaign("Xbox")


if __name__ == "__main__":
    unittest.main()
