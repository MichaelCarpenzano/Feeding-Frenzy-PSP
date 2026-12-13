"""Exercise the manual download with synthetic data and no GUI or device."""
from contextlib import redirect_stderr, redirect_stdout
from io import StringIO
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import convert


class ManualBuildTests(unittest.TestCase):
    def setUp(self):
        self.root = Path(self.enterContext(TemporaryDirectory(prefix="FF café "))).resolve()
        self.output = self.root / "new output"
        self.target = self.output / "FeedingFrenzy"
        self.args = ["--source", str(self.root), "--output", str(self.output)]
        self.err = self.enterContext(redirect_stderr(StringIO()))
        self.enterContext(redirect_stdout(StringIO()))
        self.enterContext(patch.object(convert.core, "ENGINE", self.root))
        self.files = {name: name.encode() for name in
                      ("EBOOT.PBP", "art.bin", "type.bin", "levels.bin", "sound.bin")}
        self.compile = self.enterContext(patch.object(convert.core, "_base_files", return_value=self.files))
        for name in ("frenzy.prx", "PARAM.SFO", "layout.json"):
            (self.root / name).write_bytes(b"{}")

    def test_plain_output_and_no_overwrite(self):
        self.assertEqual(convert.main(self.args), 0)
        self.assertEqual(list(self.output.iterdir()), [self.target])
        self.assertEqual({p.name: p.read_bytes() for p in self.target.iterdir()}, self.files)
        save = self.target / "ff-profile.dat"
        save.write_bytes(b"progress")
        self.assertEqual(convert.main(self.args), 1)
        self.assertIn("empty output", self.err.getvalue())
        self.compile.assert_called_once()
        self.assertEqual(save.read_bytes(), b"progress")

    def test_both_options_and_existing_empty_folder(self):
        self.output.mkdir()

        def pack(source, path, progress):
            self.assertEqual(source, Path("FFD (PC).zip"))
            path.write_bytes(b"pack")

        with patch.dict(sys.modules, dlc_pack=SimpleNamespace(build_pack=pack)):
            args = [*self.args, "--xbla", "World.7z", "--directors-cut", "FFD (PC).zip"]
            self.assertEqual(convert.main(args), 0)
        self.assertEqual(self.compile.call_args.args[:3], (self.root, self.target, Path("World.7z")))
        self.assertEqual((self.target / convert.core.DLC_FILE).read_bytes(), b"pack")

    def test_failed_expansion_publishes_nothing(self):
        def fail(source, path, progress):
            path.write_bytes(b"partial")
            raise ValueError("Wrong ZIP")

        with patch.dict(sys.modules, dlc_pack=SimpleNamespace(build_pack=fail)):
            self.assertEqual(convert.main([*self.args, "--directors-cut", "bad.zip"]), 1)
        self.assertIn("Wrong ZIP", self.err.getvalue())
        self.assertEqual(list(self.output.iterdir()), [])

    def test_failed_verification_publishes_nothing(self):
        with patch.object(Path, "read_bytes", return_value=b"corrupt"):
            self.assertEqual(convert.main(self.args), 1)
        self.assertIn("verify", self.err.getvalue())
        self.assertEqual(list(self.output.iterdir()), [])

    def test_missing_engine_points_to_release(self):
        (self.root / "frenzy.prx").unlink()
        self.assertEqual(convert.main(self.args), 1)
        self.assertIn("Releases", self.err.getvalue())
        self.assertFalse(self.output.exists())


if __name__ == "__main__":
    unittest.main()
