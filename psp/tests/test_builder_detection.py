"""Exercise mounted-card suggestions with simulated drives and temporary folders."""
import ctypes
import getpass
import os
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import builder_install as installer
from builder import nearby_archives
from builder_xbox import LIVE_NAME, MEMBER


class DetectionTests(unittest.TestCase):
    def setUp(self):
        self.root = Path(self.enterContext(TemporaryDirectory())).resolve()

    def card(self, name):
        root = self.root / name
        for folder in ("GAME", "SAVEDATA"):
            (root / "PSP" / folder).mkdir(parents=True)
        return root

    def test_one_folder_locates_original_archives_without_guessing(self):
        game = self.root / "Game Files"
        game.mkdir()
        (game / "FFArchive.saf").touch()
        (self.root / "other.7z").touch()
        (self.root / "other.zip").touch()
        self.assertEqual(nearby_archives(str(game)), ("", ""))
        xbox = self.root / (MEMBER.split("/")[0] + ".7z")
        expansion = self.root / "FFD (Xbox).zip"
        xbox.touch()
        expansion.touch()
        for source in (game, self.root):
            self.assertEqual(nearby_archives(str(source)), (str(xbox), str(expansion)))
        (game / LIVE_NAME).touch()
        (game / "FFD (PC).zip").touch()
        self.assertEqual(nearby_archives(str(game)), ("", ""))

    def suggest(self, *mounts):
        with patch.object(installer, "_mounted_cards", return_value=mounts):
            return installer.suggested_output()

    def test_one_card_multiple_cards_and_duplicates(self):
        card = self.card("Memory Stick")
        self.assertEqual(self.suggest(), "")
        self.assertEqual(self.suggest(card, card), str(card))
        self.assertFalse((card / "PSP/GAME/FeedingFrenzy").exists())
        self.assertEqual(self.suggest(card, self.card("Second")), "")

    def test_incomplete_missing_or_obstructed(self):
        partial = self.root / "partial"
        (partial / "PSP/GAME").mkdir(parents=True)
        absent = self.root / "ejected"
        invalid = self.card("invalid")
        (invalid / "PSP/GAME/FeedingFrenzy").touch()
        self.assertEqual(self.suggest(partial, absent, invalid), "")
        (partial / "PSP/SAVEDATA").touch()
        self.assertEqual(self.suggest(partial), "")
        card = self.card("valid")
        self.assertEqual(self.suggest(partial, absent, invalid, card), str(card))

    def test_unsafe_link_or_access_error_is_skipped(self):
        unsafe, denied, valid = self.card("link"), self.card("denied"), self.card("valid")
        check = installer._exists

        def exists(path, *, directory=False):
            if path == unsafe / "PSP/SAVEDATA":
                raise ValueError("link")
            if path == denied:
                raise PermissionError()
            return check(path, directory=directory)

        with patch.object(installer, "_exists", exists):
            self.assertEqual(self.suggest(unsafe, denied, valid), str(valid))

    def test_windows_skips_network_and_fixed_before_inspecting_contents(self):
        card = self.card("card")
        drives = ["network", "fixed", "missing", str(card)]
        drive_type = Mock(side_effect=[4, 3, OSError(), 2])
        api = SimpleNamespace(kernel32=SimpleNamespace(GetDriveTypeW=drive_type))
        with patch.object(sys, "platform", "win32"), \
                patch.object(os, "listdrives", return_value=drives, create=True) as listing, \
                patch.object(ctypes, "windll", api, create=True), \
                patch.object(installer, "target_for", wraps=installer.target_for) as target:
            self.assertEqual(installer.suggested_output(), str(card))
            target.assert_called_once_with(card)
            listing.side_effect = OSError()
            self.assertEqual(installer.suggested_output(), "")

    def test_desktop_mount_locations_and_card_named_psp(self):
        card = self.card("PSP")
        plain = self.card("unmounted")
        original = Path.iterdir
        for platform, base in (("darwin", "/Volumes"), ("linux", "/run/media/user"),
                               ("linux", "/media/user"), ("linux", "/media")):
            def children(path):
                if path == Path(base):
                    return iter((plain, card))
                if path.is_relative_to(self.root):
                    return original(path)
                raise PermissionError()

            with self.subTest(platform=platform, base=base), \
                    patch.object(sys, "platform", platform), \
                    patch.object(getpass, "getuser", return_value="user"), \
                    patch.object(Path, "iterdir", children), \
                    patch.object(Path, "is_mount", lambda path: path == card):
                self.assertEqual(installer.suggested_output(), str(card))
                self.assertEqual(installer.target_for(card), card / "PSP/GAME/FeedingFrenzy")
                self.assertEqual(installer.target_for(card / "PSP"), installer.target_for(card))


if __name__ == "__main__":
    unittest.main()
