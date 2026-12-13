"""Set XBLA_7Z and XBLA_LIVE to include the optional local integration check."""

import hashlib
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import builder_xbox as xbox


class XboxSourceTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.scratch = Path(tmp.name) / "art source"
        self.sample = Path(tmp.name) / "input.7z"

    def test_bad_inputs_leave_no_scratch(self):
        for data in (b"", b"PK\x03\x04", b"LIVE"):
            with self.subTest(data=data):
                self.sample.write_bytes(data)
                with self.assertRaises(ValueError):
                    xbox.resolve_xbla(self.sample, self.scratch)
                self.assertEqual(data, self.sample.read_bytes())
        self.assertFalse(self.scratch.exists())

    def test_corrupt_live_with_expected_size(self):
        with self.sample.open("wb") as f:
            f.write(b"LIVE")
            f.truncate(xbox.LIVE_SIZE)
        with self.assertRaisesRegex(ValueError, "584107F1"):
            xbox.resolve_xbla(self.sample, self.scratch)
        self.assertFalse(self.scratch.exists())

    def test_wrong_member_payload(self):
        self.sample.write_bytes(b"7z\xbc\xaf\x27\x1c")
        with patch.object(xbox, "_read_archive", return_value=b"LIVE"):
            with self.assertRaisesRegex(ValueError, "584107F1"):
                xbox.resolve_xbla(self.sample, self.scratch)
        self.assertFalse(self.scratch.exists())

    def test_system_tools_stream_one_member_with_literal_paths(self):
        source = self.sample.with_name("-sample (World) $test.7z")
        for tool in ("7zz", "7z", "bsdtar", "tar"):
            def find(name):
                return f"/usr/bin/{tool}" if name == tool else None

            with self.subTest(tool=tool), patch.object(sys, "platform", "linux"), \
                    patch.object(xbox.shutil, "which", side_effect=find):
                command = xbox._archive_command(source)
                self.assertEqual(command[0], find(tool))
                self.assertEqual(command[-1], xbox.MEMBER)
                self.assertIn(str(source.absolute()), command)
                self.assertIn("-so" if tool.startswith("7") else "-xOf", command)

    def test_missing_archive_tool_suggests_live_file(self):
        self.sample.write_bytes(b"7z\xbc\xaf\x27\x1c")
        with patch.object(sys, "platform", "darwin"), patch.object(xbox.shutil, "which", return_value=None):
            with self.assertRaisesRegex(ValueError, xbox.LIVE_NAME):
                xbox.resolve_xbla(self.sample, self.scratch)
        self.assertFalse(self.scratch.exists())

    def test_failed_or_oversized_extraction_leaves_no_file(self):
        self.sample.write_bytes(b"7z\xbc\xaf\x27\x1c")
        for command in ("raise SystemExit(2)", "print('oversized')"):
            argv = [sys.executable, "-c", command]
            with self.subTest(command=command), patch.object(xbox, "_archive_command", return_value=argv), \
                    patch.object(xbox, "LIVE_SIZE", 4), self.assertRaises(ValueError):
                xbox.resolve_xbla(self.sample, self.scratch)
        self.assertFalse(self.scratch.exists())

    def test_restore_user_library_path_for_system_tools(self):
        with patch.object(sys, "platform", "linux"), patch.object(sys, "frozen", True, create=True), \
                patch.dict(os.environ, {"LD_LIBRARY_PATH": "/bundled", "LD_LIBRARY_PATH_ORIG": "/native"}):
            self.assertEqual(xbox.external_environment()["LD_LIBRARY_PATH"], "/native")
            del os.environ["LD_LIBRARY_PATH_ORIG"]
            self.assertNotIn("LD_LIBRARY_PATH", xbox.external_environment())
            self.assertEqual(os.environ["LD_LIBRARY_PATH"], "/bundled")

    @unittest.skipUnless(os.getenv("XBLA_7Z") and os.getenv("XBLA_LIVE"), "Xbox inputs unavailable")
    def test_supplied_files(self):
        source, live = Path(os.environ["XBLA_7Z"]), Path(os.environ["XBLA_LIVE"])
        self.assertEqual(live, xbox.resolve_xbla(live, self.scratch))
        self.assertFalse(self.scratch.exists())
        unpacked = xbox.resolve_xbla(source, self.scratch)
        self.assertEqual([unpacked], list(self.scratch.iterdir()))
        self.assertEqual(xbox.LIVE_SHA256, hashlib.sha256(unpacked.read_bytes()).hexdigest())


if __name__ == "__main__":
    unittest.main()
