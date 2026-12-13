"""Check transactions with synthetic content and a temporary engine and Memory Stick."""
from hashlib import sha256
import json
from pathlib import Path
import stat
import struct
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import builder
import builder_core as core
import builder_install as installer


def release(marker=b".ffdlc", background=b"reef"):
    keys = b"TITLE\0APP_VER\0"
    title = b"Feeding Frenzy\0"
    sfo = (struct.pack("<4s4I", b"\0PSF", 0x101, 52, 52 + len(keys), 2)
           + struct.pack("<HHIII", 0, 0x204, len(title), len(title), 0)
           + struct.pack("<HHIII", 6, 0x204, 6, 6, len(title))
           + keys + title + b"00.66\0")
    code = (b"\x7fELF\x01\x01" + bytes(12) + b"\x08\x00" + bytes(32)
            + b"art.bin\0type.bin\0levels.bin\0sound.bin\0ms0:/PSP/SAVEDATA/FFPS00001DATA00\0" + marker)
    return core.make_eboot(sfo, b"icon", code, background)


def build_pack(source, destination, progress):
    variant = source.read_bytes()
    progress(50, "Compiling campaign")
    if variant not in (b"PC", b"Xbox"):
        raise ValueError("Bad ZIP")
    destination.write_bytes(b"pack " + variant)


def validate_pack(path):
    data = path.read_bytes()
    if data in (b"pack PC", b"pack Xbox"):
        return 2
    raise ValueError("Bad pack")


class DirectorTests(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory(prefix="FF PSP café ")
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.output = self.root / "Stick"
        self.output.mkdir()
        self.game = self.output / "PSP/GAME/FeedingFrenzy"
        self.pack = self.game / "DLC/Feeding Frenzy - Director's Cut.ffdlc"
        self.base = {"EBOOT.PBP": release(), "art.bin": b"a" * (512 * 512 * 2),
                     "type.bin": b"FFT3" + bytes(16000), "sound.bin": b"audio", "levels.bin": b"levels"}
        self.layout = {"art_pages": 1, "base": {
            name: sha256(self.base[name]).hexdigest() for name in ("sound.bin", "levels.bin")}}
        (self.root / "layout.json").write_text(json.dumps(self.layout), encoding="utf-8")
        self.pc, self.xbox = (self.root / f"FFD ({name}).zip" for name in ("PC", "Xbox"))
        self.pc.write_bytes(b"PC")
        self.xbox.write_bytes(b"Xbox")
        module = SimpleNamespace(build_pack=build_pack, validate_pack=validate_pack)
        self.enterContext(patch.dict(sys.modules, dlc_pack=module))
        self.enterContext(patch.object(core, "ENGINE", self.root))

    def contents(self):
        return {p.relative_to(self.game): p.read_bytes() for p in self.game.rglob("*") if p.is_file()}

    def install(self):
        installer.install(self.output, self.base)
        (self.game / "notes.txt").write_bytes(b"keep")
        self.pack.parent.mkdir()
        (self.pack.parent / "other.ffdlc").write_bytes(b"unrelated")
        return self.contents()

    def test_standalone_add_replace_remove_reinstall(self):
        original = self.install()
        self.assertEqual(core.convert(None, self.output, directors_cut=self.pc), self.game)
        self.assertEqual(self.pack.read_bytes(), b"pack PC")
        with self.assertRaises(FileExistsError):
            core.convert(None, self.game, directors_cut=self.xbox)
        self.assertEqual(self.pack.read_bytes(), b"pack PC")
        core.convert(None, self.game, directors_cut=self.xbox, overwrite=True)
        self.assertEqual(self.pack.read_bytes(), b"pack Xbox")
        core.convert(None, self.game.parent, remove_directors_cut=True)
        self.assertEqual(self.contents(), original)
        with self.assertRaises(FileNotFoundError):
            core.convert(None, self.output, remove_directors_cut=True)
        core.convert(None, self.game.parents[1], directors_cut=self.pc)
        self.pack.write_bytes(b"corrupted")
        core.convert(None, self.output, directors_cut=self.xbox, overwrite=True)
        installer.install(self.output, self.base, overwrite=True)
        self.assertEqual(self.pack.read_bytes(), b"pack Xbox")
        core.convert(None, self.output, remove_directors_cut=True)
        self.assertEqual(self.contents(), original)
        self.assertEqual((self.pc.read_bytes(), self.xbox.read_bytes()), (b"PC", b"Xbox"))

    def test_identical_reinstall_skips_writes(self):
        self.install()
        core.convert(None, self.output, directors_cut=self.pc)
        original = self.contents()
        with patch.object(installer, "_publish_new") as publish:
            core.convert(None, self.output, directors_cut=self.pc, overwrite=True)
            installer.install(self.output, self.base, overwrite=True)
            publish.assert_not_called()
        self.assertEqual(self.contents(), original)

    def test_full_update_preserves_or_replaces_pack_as_requested(self):
        self.install()
        core.convert(None, self.output, directors_cut=self.pc)
        changed = self.base | {"EBOOT.PBP": release(background=b"new reef"), "art.bin": b"b" * 524288}
        with patch.object(core, "_base_files", return_value=changed):
            core.convert(self.root, self.output, overwrite=True)
        self.assertEqual(self.pack.read_bytes(), b"pack PC")
        self.assertEqual((self.game / "EBOOT.PBP").read_bytes(), changed["EBOOT.PBP"])
        self.assertEqual((self.game / "art.bin").read_bytes(), changed["art.bin"])
        with patch.object(core, "_base_files", return_value=self.base):
            core.convert(self.root, self.output, directors_cut=self.xbox, overwrite=True)
        self.assertEqual((self.game / "EBOOT.PBP").read_bytes(), self.base["EBOOT.PBP"])
        self.assertEqual((self.game / "art.bin").read_bytes(), self.base["art.bin"])
        self.assertEqual(self.pack.read_bytes(), b"pack Xbox")

    def test_incompatible_pack_or_changed_launcher_keeps_installed_pack(self):
        self.install()
        boot = self.game / "EBOOT.PBP"
        self.pack.write_bytes(b"pack Xbox")
        incoming = self.root / "new.ffdlc"
        incoming.write_bytes(b"pack PC")
        with patch.object(sys.modules["dlc_pack"], "validate_pack", return_value=3), \
                self.assertRaises(ValueError):
            installer.manage_pack(self.output, self.layout, incoming, overwrite=True)
        self.assertEqual(self.pack.read_bytes(), b"pack Xbox")
        verify = installer._verify

        def swap_launcher(path, data):
            verify(path, data)
            boot.write_bytes(release(marker=b""))

        with patch.object(installer, "_verify", swap_launcher), self.assertRaises(ValueError):
            core.convert(None, self.output, directors_cut=self.pc, overwrite=True)
        self.assertEqual(self.pack.read_bytes(), b"pack Xbox")
        self.assertFalse((self.game / ".ff-install").exists())

    def test_combined_install_cli_and_independent_removal(self):
        log = self.root / "report.txt"
        args = ["--output", str(self.output), "--report", str(log)]
        with patch.object(core, "_base_files", return_value=self.base) as compile_base:
            self.assertEqual(builder.build_cli([*args, "--source", str(self.root),
                                                "--directors-cut", str(self.pc)]), 0)
            self.assertIn("40/40 stages and Director's Cut", log.read_text(encoding="utf-8"))
            self.assertEqual(self.pack.read_bytes(), b"pack PC")
            log.unlink()
            self.assertEqual(builder.build_cli([*args, "--directors-cut", str(self.xbox), "--update"]), 0)
            self.assertEqual(self.pack.read_bytes(), b"pack Xbox")
            log.unlink()
            self.assertEqual(builder.build_cli([*args, "--remove-directors-cut"]), 0)
            self.assertFalse(self.pack.exists())
            compile_base.assert_called_once()
        self.assertEqual(self.contents(), {Path(k): v for k, v in self.base.items()})

    def test_wrong_or_incomplete_base_and_conflicting_options(self):
        with self.assertRaises(ValueError):
            core.convert(None, self.output, directors_cut=self.pc)
        self.assertFalse(self.game.exists())
        self.install()
        self.pack.write_bytes(b"pack PC")
        for name, data in (("EBOOT.PBP", release().replace(b"00.66", b"99.99")), ("EBOOT.PBP", release(marker=b"")),
                           ("levels.bin", b"change"), ("sound.bin", b"audio?"),
                           ("art.bin", b"a"), ("type.bin", b"FFT3")):
            with self.subTest(name=name):
                (self.game / name).write_bytes(data)
                with self.assertRaises(ValueError):
                    core.convert(None, self.output, remove_directors_cut=True)
                (self.game / name).write_bytes(self.base[name])
        for args in ({"xbla": self.pc}, {"remove_directors_cut": True, "directors_cut": self.xbox}, {}):
            with self.assertRaises(ValueError):
                core.convert(None, self.output, **args)
        self.assertEqual(self.pack.read_bytes(), b"pack PC")

    def test_bad_zip_or_pack_never_publishes_the_base(self):
        bad = self.root / "bad.zip"
        bad.write_bytes(b"wrong edition")
        with patch.object(core, "_base_files", return_value=self.base):
            with self.assertRaisesRegex(ValueError, "Bad ZIP"):
                core.convert(self.root, self.output, directors_cut=bad)
        with self.assertRaisesRegex(ValueError, "Bad pack"):
            installer.install(self.output, self.base, pack=bad)
        self.assertFalse(self.game.exists())

    def test_publication_failure_restores_old_pack_and_base(self):
        self.install()
        self.pack.write_bytes(b"pack PC")
        original = self.contents()
        new = self.root / "new.ffdlc"
        new.write_bytes(b"pack Xbox")
        rename = Path.rename

        def fail_launcher(path, target):
            if path.name == "EBOOT.PBP" and target == self.game / "EBOOT.PBP":
                self.assertEqual(self.pack.read_bytes(), b"pack Xbox")
                raise PermissionError("Locked launcher")
            return rename(path, target)

        with patch.object(Path, "rename", fail_launcher), self.assertRaises(PermissionError):
            updated = self.base | {"levels.bin": b"new", "EBOOT.PBP": release(background=b"updated")}
            installer.install(self.output, updated, pack=new, overwrite=True)
        self.assertEqual(self.contents(), original)
        self.assertFalse((self.game / ".ff-install").exists())

    def test_verification_failure_or_concurrent_change(self):
        self.install()
        self.pack.write_bytes(b"pack PC")
        original = self.contents()
        verify = installer._verify

        def fail_final(path, data):
            if path == self.pack:
                raise OSError("Read failed")
            verify(path, data)

        with patch.object(installer, "_verify", fail_final), self.assertRaisesRegex(OSError, "Read failed"):
            core.convert(None, self.output, directors_cut=self.xbox, overwrite=True)
        self.assertEqual(self.contents(), original)

        def changed(path, data):
            verify(path, data)
            self.pack.write_bytes(b"another copy")

        with patch.object(installer, "_verify", changed), self.assertRaises(FileExistsError):
            core.convert(None, self.output, directors_cut=self.xbox, overwrite=True)
        self.assertEqual(self.pack.read_bytes(), b"another copy")

    def test_failed_removal_restores_the_pack(self):
        self.install()
        self.pack.write_bytes(b"pack PC")
        original = self.contents()
        unlink = Path.unlink

        def locked(path, *args, **kwargs):
            if path.name.endswith(".ffdlc.old") and path.exists():
                raise PermissionError("Pack locked")
            return unlink(path, *args, **kwargs)

        with patch.object(Path, "unlink", locked), self.assertRaisesRegex(PermissionError, "Pack locked"):
            core.convert(None, self.output, remove_directors_cut=True)
        self.assertEqual(self.contents(), original)
        self.assertFalse((self.game / ".ff-install").exists())

    def test_source_alias_and_read_only_pack_are_preserved(self):
        self.install()
        self.pack.write_bytes(self.pc.read_bytes())
        original = self.contents()
        with self.assertRaisesRegex(ValueError, "source archive"):
            core.convert(None, self.output, directors_cut=self.pack, overwrite=True)
        with self.assertRaisesRegex(ValueError, "source archive"):
            core.convert(self.root, self.output, xbla=self.game / "art.bin", overwrite=True)

        lstat = Path.lstat
        for mode, attributes in ((0o644, stat.FILE_ATTRIBUTE_READONLY), (0o444, 0)):
            def read_only(path):
                if path == self.pack:
                    return SimpleNamespace(st_mode=stat.S_IFREG | mode, st_nlink=1,
                                           st_file_attributes=attributes)
                return lstat(path)

            with patch.object(Path, "lstat", read_only), self.assertRaisesRegex(PermissionError, "read-only"):
                core.convert(None, self.output, remove_directors_cut=True)
        self.assertEqual(self.contents(), original)
        self.assertFalse((self.game / ".ff-install").exists())

    def test_refuses_reparse_points_and_interrupted_installs(self):
        self.install()
        self.pack.write_bytes(b"pack PC")
        original = self.contents()
        lstat = Path.lstat
        for link in (self.pack, self.pack.parent, self.game / "levels.bin"):
            def fake(path):
                info = lstat(path)
                if path == link:
                    return SimpleNamespace(st_mode=info.st_mode,
                                           st_file_attributes=stat.FILE_ATTRIBUTE_REPARSE_POINT)
                return info
            with patch.object(Path, "lstat", fake), self.assertRaises(ValueError):
                core.convert(None, self.output, remove_directors_cut=True)
        (self.game / ".ff-install").mkdir()
        with self.assertRaisesRegex(OSError, "unfinished"):
            core.convert(None, self.output, remove_directors_cut=True)
        self.assertEqual(self.contents(), original)


if __name__ == "__main__":
    unittest.main()
