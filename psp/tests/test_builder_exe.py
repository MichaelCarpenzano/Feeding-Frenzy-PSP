"""Exercise the packaged GUI executable through its unattended interface."""
import hashlib
from io import BytesIO
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from zlib import crc32

PSP = Path(__file__).resolve().parents[1]
EXE = PSP / "dist/FeedingFrenzyPSP-Builder.exe"
REFERENCE = PSP / "dist/FeedingFrenzy"
COMMON = ("EBOOT.PBP", "sound.bin", "levels.bin")
sys.path.insert(0, str(PSP.parent / "tools"))
from pack_sound import CLIPS


@unittest.skipUnless(sys.platform == "win32" and EXE.is_file(), "Build the Windows executable first")
@unittest.skipUnless((PSP.parent / "Game Files/FFArchive.saf").is_file() and
                     (REFERENCE / "EBOOT.PBP").is_file() and (PSP / "generated/art.h").is_file(),
                     "Build a local reference with psp/build.py to run packaged installer tests")
class PackagedTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="PSP café ")
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.stick = self.root / "Memory Stick"
        self.stick.mkdir()
        self.game = self.stick / "PSP/GAME/FeedingFrenzy"
        self.save = self.stick / "PSP/SAVEDATA/FFPS00001DATA00/DATA.BIN"
        self.save.parent.mkdir(parents=True)
        self.save.write_bytes(b"player data")
        self.exe = self.root / EXE.name
        shutil.copyfile(EXE, self.exe)
        self.source = self.root / "Deluxe/Game Files"
        for name in ["FFArchive.saf", *("resources/" + f for f in CLIPS)]:
            out = self.source / name
            out.parent.mkdir(exist_ok=True, parents=True)
            shutil.copyfile(PSP.parent / "Game Files" / name, out)
        self.assertEqual(sum(p.is_file() for p in self.source.rglob("*")), 1 + len(CLIPS))

    def invoke(self, *extra, success=True):
        env = dict(os.environ, PATH=str(Path(os.environ["SystemRoot"]) / "System32"))
        for key in ("PYTHONPATH", "PYTHONHOME", "VIRTUAL_ENV", "PSPDEV", "XBLA_7Z", "XBLA_LIVE"):
            env.pop(key, None)
        log = self.root / "log.txt"
        log.unlink(missing_ok=True)
        proc = subprocess.run([self.exe, "--source", self.source.parent, "--output", self.stick,
                               "--report", log, *extra], cwd=self.root, env=env,
                              timeout=110, creationflags=subprocess.CREATE_NO_WINDOW)
        transcript = log.read_text(encoding="utf-8")
        self.assertEqual(self.save.read_bytes(), b"player data")
        self.assertEqual(proc.returncode, 0 if success else 1, transcript)
        if success:
            self.assertIn("PSP Builder 0.6.6", transcript)
            self.assertIn("40/40 stages", transcript)
            self.assertIn("five game files", transcript)
        return transcript

    def check_campaign(self):
        for name in COMMON:
            self.assertEqual((self.game / name).read_bytes(), (REFERENCE / name).read_bytes())
        from PIL import Image
        from pack_art import read_archive
        from pack_ui import compile_icon
        boot = (self.game / "EBOOT.PBP").read_bytes()
        offsets = struct.unpack_from("<8I", boot, 8)
        icon = boot[offsets[1]:offsets[2]]
        self.assertEqual(icon, compile_icon(read_archive(self.source / "FFArchive.saf")))
        with Image.open(BytesIO(icon)) as tile:
            self.assertEqual((tile.format, tile.mode, tile.size), ("PNG", "RGBA", (144, 57)))
            self.assertFalse(tile.info.get("interlace"))
            alpha = tile.getchannel("A")
            # The XMB pulses the whole tile. No transparent perimeter or
            # barely visible pixels should enlarge the logo's bounds.
            self.assertEqual(alpha.point(lambda a: 255 if a >= 128 else 0).getbbox(),
                             (0, 0, *tile.size))
            self.assertEqual(alpha.getextrema(), (0, 255))
            self.assertFalse(any(alpha.histogram()[1:16]))
            self.assertTrue(any(alpha.histogram()[16:255]))
            with Image.open(BytesIO(boot[offsets[7]:])) as saved:
                self.assertEqual((saved.format, saved.mode, saved.size), ("PNG", "RGBA", (144, 80)))
                self.assertEqual(saved.getbbox(), (0, 11, 144, 68))
                self.assertEqual(saved.crop(saved.getbbox()).tobytes(), tile.tobytes())
        with Image.open(BytesIO(boot[offsets[4]:offsets[5]])) as pic1:
            self.assertEqual((pic1.format, pic1.size), ("PNG", (480, 272)))
            self.assertFalse(pic1.info.get("interlace"))
            self.assertEqual(pic1.convert("RGBA").getchannel("A").getextrema(), (255, 255))
        data = (self.game / "levels.bin").read_bytes()
        magic, count, size, checksum = struct.unpack_from("<4sIII", data)
        self.assertEqual((magic, count), (b"FFL2", 40))
        self.assertEqual(len(data), 16 + count * size)
        self.assertEqual(crc32(data[16:]), checksum)
        self.assertEqual((self.game / "sound.bin").read_bytes()[:4], b"FS04")

    def check_assets(self, live=None):
        # Use the same Pillow version as the frozen builder for pixel comparisons.
        from pack_art import compile_art, read_archive
        from pack_ui import compile_strings
        archive = read_archive(self.source / "FFArchive.saf")
        strings = (self.game / "type.bin").read_bytes()
        self.assertEqual(strings, compile_strings(archive, live))
        if live is not None:
            self.assertEqual(strings, (REFERENCE / "type.bin").read_bytes())
        expected, layout = compile_art(archive, live)
        actual = (self.game / "art.bin").read_bytes()
        self.assertEqual(hashlib.sha256(actual).digest(), hashlib.sha256(expected).digest())
        self.assertEqual(layout, (PSP / "generated/art.h").read_bytes())
        return actual

    def test_windows_only_and_invalid_input(self):
        before = (self.source / "FFArchive.saf").read_bytes()
        self.invoke()
        self.assertEqual({p.name for p in self.game.iterdir()}, {*COMMON, "art.bin", "type.bin"})
        self.check_campaign()
        art = self.check_assets()
        self.assertEqual((self.source / "FFArchive.saf").read_bytes(), before)
        sample = self.source / "resources/music/track4.wav"
        sample.write_bytes(b"\0" * sample.stat().st_size)
        self.assertIn("track4.wav", self.invoke("--update", success=False))
        self.assertEqual((self.game / "art.bin").read_bytes(), art)
        sample.unlink()
        self.assertIn("Missing game files", self.invoke("--update", success=False))

    def test_full_update_repairs_missing_data_and_keeps_other_files(self):
        self.invoke()
        (self.game / "levels.bin").unlink()
        (self.game / "art.bin").write_bytes(b"interrupted copy")
        notes = self.game / "notes.txt"
        notes.write_bytes(b"keep")
        self.invoke("--update")
        self.assertEqual(notes.read_bytes(), b"keep")
        self.check_campaign()
        self.check_assets()

    @unittest.skipUnless(os.getenv("XBLA_7Z"), "Optional Xbox archive unavailable")
    def test_enhanced_update(self):
        from builder_xbox import resolve_xbla
        self.invoke()
        standard = (self.game / "art.bin").read_bytes()
        standard_strings = (self.game / "type.bin").read_bytes()
        self.assertIn("already exist", self.invoke(success=False))
        self.invoke("--update", "--xbla", os.environ["XBLA_7Z"])
        self.check_campaign()
        live = resolve_xbla(Path(os.environ["XBLA_7Z"]), self.root / "comparison")
        enhanced = self.check_assets(live)
        self.assertNotEqual(standard_strings, (self.game / "type.bin").read_bytes())
        self.check_enhanced_art(standard, enhanced, (PSP / "generated/art.h").read_text("ascii"))

    @unittest.skipUnless(os.getenv("FFD_PC_ZIP") and os.getenv("FFD_XBOX_ZIP"),
                         "Optional Expanded / Deluxe 4.0 archives unavailable")
    def test_directors_cut_without_windows_files_after_install(self):
        from dlc_pack import FILENAME, HEADER, validate_pack
        pc, xbox = os.environ["FFD_PC_ZIP"], os.environ["FFD_XBOX_ZIP"]
        self.invoke("--directors-cut", pc)
        self.check_campaign()
        pack = self.game / "DLC" / FILENAME
        self.assertEqual(validate_pack(pack), 2)
        self.assertEqual(HEADER.unpack_from(pack.read_bytes())[4], 0)
        # The standalone tool receives neither Windows data nor Xbox artwork.
        self.source.rename(self.root / "unused")
        snapshot = {p.name: hashlib.sha256(p.read_bytes()).digest()
                    for p in self.game.iterdir() if p.is_file()}
        env = dict(os.environ, PATH=str(Path(os.environ["SystemRoot"]) / "System32"))
        for key in ("PYTHONPATH", "PYTHONHOME", "VIRTUAL_ENV", "FFD_PC_ZIP", "FFD_XBOX_ZIP"):
            env.pop(key, None)

        def manage(*args):
            log = self.root / "pack.log"
            log.unlink(missing_ok=True)
            proc = subprocess.run([self.exe, "--output", self.stick, "--report", log, *args],
                                  cwd=self.root, env=env, timeout=110, creationflags=subprocess.CREATE_NO_WINDOW)
            self.assertEqual(proc.returncode, 0, log.read_text(encoding="utf-8"))
            self.assertEqual(self.save.read_bytes(), b"player data")
            self.assertEqual(snapshot, {p.name: hashlib.sha256(p.read_bytes()).digest()
                                        for p in self.game.iterdir() if p.is_file()})

        manage("--directors-cut", xbox, "--update")
        self.assertEqual(validate_pack(pack), 2)
        self.assertEqual(HEADER.unpack_from(pack.read_bytes())[4], 1)
        manage("--remove-directors-cut")
        self.assertFalse(pack.exists())
        manage("--directors-cut", pc)
        self.assertEqual(validate_pack(pack), 2)
        self.assertEqual(HEADER.unpack_from(pack.read_bytes())[4], 0)

    def check_enhanced_art(self, standard, enhanced, layout):
        import numpy as np
        from pack_art import SIZE
        pc = np.frombuffer(standard, "<u2").reshape(-1, SIZE, SIZE)
        xbox = np.frombuffer(enhanced, "<u2").reshape(-1, SIZE, SIZE).copy()
        self.assertEqual(pc.shape, xbox.shape)
        # Compare even the space beside each padded backdrop, where sprites
        # share the first five scene pages and four Big Ridge pages.
        for i in range(9):
            w, h = (482, 362) if i < 5 else (386, 290)
            scene = (i, slice(h), slice(w))
            self.assertFalse(np.array_equal(pc[scene], xbox[scene]), f"Backdrop page {i}")
            xbox[scene] = pc[scene]
        for name, count, size in (("SPLASH", 1, (480, 272)), ("MAIN_BG", 1, (480, 272)),
                                  ("GUIDE_BG", 1, (354, 235)),
                                  ("AWARD_ICON", 12, (48, 48)),
                                  ("RESULT_BUTTON", 2, (106, 37)), ("RESULT_FRAME", 1, (278, 224))):
            table = layout.split("ART_" + name + ("[] = " if count > 1 else " = "), 1)[1].split(";", 1)[0]
            frames = re.findall(r"\{([0-9,]+)\}", table)
            self.assertEqual(len(frames), count)
            for row in frames:
                page, x, y, w, h = map(int, row.split(","))
                self.assertEqual((w, h), size)
                # Include the two-pixel guard on all four sides.
                area = (page, slice(y - 2, y + h + 2), slice(x - 2, x + w + 2))
                self.assertEqual(pc[area].shape, (h + 4, w + 4))
                if name == "MAIN_BG":
                    self.assertTrue(((pc[area] >> 12) == 15).all(), "Incomplete Windows menu backdrop")
                    self.assertFalse(np.array_equal(pc[area], xbox[area]))
                else:
                    self.assertFalse(pc[area].any())
                if name in ("SPLASH", "MAIN_BG"):
                    self.assertTrue(((xbox[area] >> 12) == 15).all(), f"Incomplete Xbox {name}")
                else:
                    self.assertTrue((xbox[area] >> 12).any())
                xbox[area] = pc[area]
        self.assertTrue(np.array_equal(pc, xbox), "Unexpected changes outside the optional art")


if __name__ == "__main__":
    unittest.main()
