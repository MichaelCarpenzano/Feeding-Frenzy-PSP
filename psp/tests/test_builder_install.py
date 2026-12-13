"""Run with python -B psp/tests/test_builder_install.py. All writes use temp folders."""

from pathlib import Path
import stat
import struct
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import builder_install as installer


def make_pbp(title=b"Feeding Frenzy", extra=b""):
    value = title + b"\0"
    sfo = (struct.pack("<4s4I", b"\0PSF", 0x101, 36, 42, 1)
           + struct.pack("<HHIII", 0, 0x204, len(value), len(value), 0)
           + b"TITLE\0" + value)
    elf = (b"\x7fELF\x01\x01" + bytes(12) + b"\x08\x00" + bytes(32)
           + b"art.bin\0sound.bin\0type.bin\0ff-best.dat\0" + extra)
    start = 40 + len(sfo)
    return struct.pack("<4s9I", b"\0PBP", 0x10000, 40, *([start] * 6), start + len(elf)) + sfo + elf


def legacy_payload(tag=b"0"):
    return {"EBOOT.PBP": make_pbp(extra=tag), "art.bin": b"a" + tag,
            "sound.bin": b"s" + tag, "type.bin": b"t" + tag}


def payload(tag=b"1"):
    return legacy_payload(tag) | {"levels.bin": b"l" + tag,
                                  "EBOOT.PBP": make_pbp(extra=b"levels.bin\0" + tag)}


class InstallerTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.game = self.root / "PSP" / "GAME" / "FeedingFrenzy"

    def contents(self):
        return {p.name: p.read_bytes() for p in self.game.iterdir()}

    def test_preview_and_all_destination_levels(self):
        self.assertEqual(installer.target_for(self.root), self.game)
        self.assertFalse(self.game.parent.parent.exists())
        self.game.mkdir(parents=True)
        for chosen in (self.root, self.game.parents[1], self.game.parent, self.game):
            self.assertEqual(installer.target_for(chosen), self.game)
        with self.assertRaises(FileNotFoundError):
            installer.target_for(self.root / "missing")
        plain = self.root / "FeedingFrenzy"
        plain.mkdir()
        self.assertEqual(installer.target_for(plain), plain / "PSP/GAME/FeedingFrenzy")
        (plain / "EBOOT.PBP").write_bytes(make_pbp())
        self.assertEqual(installer.target_for(plain), plain)

    def test_mixed_case_card_copy_reuses_existing_tree(self):
        existing = self.root / "Psp" / "game" / "feedingfrenzy"
        existing.mkdir(parents=True)
        (existing / "ff-progress.dat").write_bytes(b"progress")
        installed = installer.install(self.root, payload())
        self.assertTrue(installed.samefile(existing))
        self.assertEqual((existing / "ff-progress.dat").read_bytes(), b"progress")
        self.assertEqual((existing / "EBOOT.PBP").read_bytes(), payload()["EBOOT.PBP"])

    def test_macos_temp_links_only_allow_standard_targets(self):
        link = SimpleNamespace(st_mode=stat.S_IFLNK)
        with patch.object(sys, "platform", "darwin"), patch.object(Path, "lstat", return_value=link):
            for name in ("var", "tmp"):
                alias = Path("/") / name
                with patch.object(Path, "resolve", return_value=Path("/private") / name):
                    self.assertTrue(installer._exists(alias, directory=True))
                    with self.assertRaises(ValueError):
                        installer._exists(self.root / name, directory=True)
                with patch.object(Path, "resolve", return_value=Path("/other")), self.assertRaises(ValueError):
                    installer._exists(alias, directory=True)

    def test_pbp_validation(self):
        good = make_pbp()
        installer.validate_eboot(good)
        installer.validate_eboot(payload()["EBOOT.PBP"])
        current = make_pbp(extra=b"ms0:/PSP/SAVEDATA/FFPS00001DATA00\0")
        installer.validate_eboot(current.replace(b"ff-best.dat", bytes(11)))
        for bad in [b"", good[:-1], good.replace(b"TITLE", b"OTHER"),
                    good.replace(b"\x7fELF", b"FAIL"), make_pbp(b"Another title"),
                    make_pbp(extra=b"smoke.txt"), good.replace(b"ff-best.dat", b"other.bin\0\0")]:
            with self.assertRaises(ValueError):
                installer.validate_eboot(bad)

    def test_xmb_background_has_its_own_pbp_section(self):
        from builder_core import make_eboot
        original = make_pbp()
        fields = struct.unpack_from("<8I", original, 8)
        sfo, code = original[40:fields[1]], original[fields[6]:]
        self.assertEqual(make_eboot(sfo, b"", code), original)
        boot = make_eboot(sfo, b"icon", code, b"reef", b"save icon")
        offsets = (*struct.unpack_from("<8I", boot, 8), len(boot))
        self.assertEqual([boot[a:b] for a, b in zip(offsets, offsets[1:])],
                         [sfo, b"icon", b"", b"", b"reef", b"", code, b"save icon"])

    def test_bad_package_leaves_destination_untouched(self):
        for bad in [payload() | {"../art.bin": b"x"}, payload() | {"sound.bin": b""},
                    legacy_payload(), payload() | {"levels.bin": b""},
                    {"EBOOT.PBP": make_pbp()}, payload() | {"EBOOT.PBP": b"not a PBP"}]:
            with self.assertRaises(ValueError):
                installer.install(self.root, bad)
        self.assertEqual(list(self.root.iterdir()), [])

    def test_fresh_install_and_update_preserve_other_files(self):
        slot = self.root / "PSP" / "SAVEDATA" / "FFPS00001DATA00"
        slot.mkdir(parents=True)
        native = {"PARAM.SFO": b"title", "ICON0.PNG": b"icon", "DATA.BIN": b"progress"}
        for name, data in native.items():
            (slot / name).write_bytes(data)
        self.assertEqual(installer.install(self.root, payload()), self.game)
        self.assertEqual(self.contents(), payload())
        saves = {"ff-best.dat": b"score", "ff-best.bak": b"backup", "notes.txt": b"keep",
                 "ff-progress.dat": b"progress", "ff-progress.bak": b"previous progress"}
        for name, data in saves.items():
            (self.game / name).write_bytes(data)
        with self.assertRaises(FileExistsError):
            installer.install(self.root, payload(b"2"))
        self.assertEqual(self.contents(), payload() | saves)
        installer.install(self.game, payload(b"2"), overwrite=True)
        self.assertEqual(self.contents(), payload(b"2") | saves)
        self.assertEqual({p.name: p.read_bytes() for p in slot.iterdir()}, native)

    def test_only_changed_files_are_written_to_the_card(self):
        installer.install(self.root, payload())
        new = payload() | {"EBOOT.PBP": make_pbp(extra=b"levels.bin\0pic1")}
        with patch.object(installer, "_publish_new", wraps=installer._publish_new) as write:
            installer.install(self.root, new, overwrite=True)
            self.assertEqual([call.args[1].name for call in write.call_args_list], ["EBOOT.PBP"])
            write.reset_mock()
            installer.install(self.root, new, overwrite=True)
            write.assert_not_called()
        self.assertEqual(self.contents(), new)

    def test_upgrade_four_file_release_stages_levels_and_publishes_boot_last(self):
        self.game.mkdir(parents=True)
        saves = {"ff-best.dat": b"high scores", "ff-best.bak": b"backup", "notes.txt": b"keep"}
        old = legacy_payload() | saves
        for name, data in old.items():
            (self.game / name).write_bytes(data)
        with self.assertRaises(FileExistsError):
            installer.install(self.game, payload())
        self.assertEqual(self.contents(), old)

        original = Path.rename
        work = self.game / ".ff-install"
        published = []

        def observe(path, destination):
            if path == self.game / "EBOOT.PBP":
                self.assertEqual({p.name: p.read_bytes() for p in work.iterdir()}, payload())
            if path.parent == work and destination.parent == self.game:
                published.append(path.name)
            return original(path, destination)

        with patch.object(Path, "rename", observe):
            installer.install(self.game, payload(), overwrite=True)
        self.assertEqual(set(published), set(payload()))
        self.assertEqual(published[-1], "EBOOT.PBP")
        self.assertEqual(self.contents(), payload() | saves)

    def test_legacy_rollback_removes_new_levels_and_restores_old_game(self):
        self.game.mkdir(parents=True)
        old = legacy_payload() | {"ff-best.dat": b"score", "ff-best.bak": b"old score"}
        for name, data in old.items():
            (self.game / name).write_bytes(data)
        original = Path.rename

        def fail_launcher(path, destination):
            if path.name == "EBOOT.PBP" and destination == self.game / "EBOOT.PBP":
                self.assertEqual((self.game / "levels.bin").read_bytes(), payload()["levels.bin"])
                raise PermissionError("Simulated failure after installing levels")
            return original(path, destination)

        with patch.object(Path, "rename", fail_launcher), self.assertRaises(PermissionError):
            installer.install(self.root, payload(), overwrite=True)
        self.assertEqual(self.contents(), old)

    def test_refuse_foreign_or_unidentified_package(self):
        self.game.mkdir(parents=True)
        (self.game / "art.bin").write_bytes(b"other")
        for boot in (None, b"unknown", make_pbp(b"Other Game")):
            if boot:
                (self.game / "EBOOT.PBP").write_bytes(boot)
            before = self.contents()
            with self.assertRaises(FileExistsError):
                installer.install(self.root, payload(), overwrite=True)
            self.assertEqual(self.contents(), before)

    def test_reparse_point_in_directory_or_release_file(self):
        installer.install(self.root, payload())
        original = Path.lstat
        for link in (self.game.parents[1], self.game.parent, self.game,
                     self.game / "art.bin", self.game / "levels.bin"):
            def lstat(path):
                info = original(path)
                if path == link:
                    return SimpleNamespace(st_mode=info.st_mode,
                                           st_file_attributes=stat.FILE_ATTRIBUTE_REPARSE_POINT)
                return info
            with patch.object(Path, "lstat", lstat), self.assertRaises(ValueError):
                installer.install(self.root, payload(b"2"), overwrite=True)
            self.assertEqual(self.contents(), payload())

    def test_rollback_when_publication_fails(self):
        installer.install(self.root, payload())
        (self.game / "ff-best.dat").write_bytes(b"keep")
        before = self.contents()
        original = Path.rename

        def fail_second(path, destination):
            if path.name == "sound.bin" and destination == self.game / "sound.bin":
                raise PermissionError("Simulated locked destination")
            return original(path, destination)

        with patch.object(Path, "rename", fail_second), self.assertRaises(PermissionError):
            installer.install(self.root, payload(b"2"), overwrite=True)
        self.assertEqual(self.contents(), before)

    def test_partial_update_and_fresh_install_rollback(self):
        self.game.mkdir(parents=True)
        (self.game / "ff-best.dat").write_bytes(b"keep")
        original = installer._verify

        def fail_final(path, data):
            if path == self.game / "art.bin":
                raise OSError("Simulated read failure")
            original(path, data)

        for name in (None, "EBOOT.PBP"):
            if name:
                (self.game / name).write_bytes(make_pbp())
            before = self.contents()
            with patch.object(installer, "_verify", fail_final), self.assertRaises(OSError):
                installer.install(self.root, payload(), overwrite=True)
            self.assertEqual(self.contents(), before)

    def test_target_change_during_staging(self):
        installer.install(self.root, payload())
        original = installer._verify
        foreign = make_pbp(b"Another title")

        def change_eboot(path, data):
            original(path, data)
            if path.name == "type.bin":
                (self.game / "EBOOT.PBP").write_bytes(foreign)

        with patch.object(installer, "_verify", change_eboot), self.assertRaises(FileExistsError):
            installer.install(self.root, payload(b"2"), overwrite=True)
        self.assertEqual(self.contents(), payload() | {"EBOOT.PBP": foreign})

    def test_file_created_during_publication_survives_rollback(self):
        publish = installer._publish_new

        def collision(staged, destination):
            if destination == self.game / "sound.bin":
                destination.write_bytes(b"other file")
            publish(staged, destination)

        with patch.object(installer, "_publish_new", collision), self.assertRaises(FileExistsError):
            installer.install(self.root, payload())
        self.assertEqual(self.contents(), {"sound.bin": b"other file"})

    def test_verify_failure_on_stage_or_installed_bytes(self):
        installer.install(self.root, payload())
        original = Path.read_bytes
        for final in (False, True):
            def corrupt(path):
                if path.name == "levels.bin" and (path.parent == self.game) == final:
                    return b"corrupt"
                return original(path)
            with patch.object(Path, "read_bytes", corrupt), self.assertRaisesRegex(OSError, "Verification"):
                installer.install(self.root, payload(b"2"), overwrite=True)
            self.assertEqual(self.contents(), payload())

    def test_preserve_backups_when_rollback_fails(self):
        installer.install(self.root, payload())
        work = self.game / ".ff-install"
        original = installer._verify

        def fail_final(path, data):
            if path == self.game / "art.bin":
                raise OSError("Simulated read failure")
            original(path, data)

        with patch.object(installer, "_verify", fail_final), \
                patch.object(Path, "replace", side_effect=OSError("Drive lost")), \
                self.assertRaisesRegex(OSError, "Rollback incomplete"):
            installer.install(self.root, payload(b"2"), overwrite=True)
        for name, data in payload().items():
            self.assertEqual((work / (name + ".old")).read_bytes(), data)
        with self.assertRaisesRegex(OSError, "unfinished"):
            installer.install(self.root, payload(), overwrite=True)


if __name__ == "__main__":
    unittest.main()
