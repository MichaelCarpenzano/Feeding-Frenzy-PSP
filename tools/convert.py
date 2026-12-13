"""Build a local FeedingFrenzy folder to copy into PSP/GAME by hand."""

import argparse
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory

if sys.version_info < (3, 12):
    sys.exit("Use Python 3.12 or newer to convert the game files.")

import builder_core as core


def _progress(percent, text):
    print(f"{percent:3}%  {text}", flush=True)


def build(source: Path, output: Path, *, xbla: Path | None = None,
          directors_cut: Path | None = None, progress=_progress) -> Path:
    """Publish only a complete, verified folder. Never merge with a previous build."""
    output = output.resolve()
    if output.exists() and (not output.is_dir() or any(output.iterdir())):
        raise ValueError(f"Choose a new or empty output folder. {output} is already in use.")
    if not all((core.ENGINE / name).is_file() for name in ("layout.json", "PARAM.SFO", "frenzy.prx")):
        raise ValueError("Missing PSP engine files. Extract the complete manual download from Releases.")

    target = output / "FeedingFrenzy"
    layout = json.loads((core.ENGINE / "layout.json").read_text(encoding="utf-8"))
    report = progress if directors_cut is None else lambda p, text: progress(p // 2, text)
    files = core._base_files(source, target, xbla, layout, report)

    output.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=output, prefix=".convert-") as temp:
        staged = Path(temp) / target.name
        staged.mkdir()
        report(90, "Writing and verifying the five game files")
        for name, data in files.items():
            path = staged / name
            path.write_bytes(data)
            if not data or path.read_bytes() != data:
                raise OSError(f"Could not verify {name}. Check the free space in {output}.")

        if directors_cut is not None:
            from dlc_pack import build_pack

            pack = staged / core.DLC_FILE
            pack.parent.mkdir()
            build_pack(directors_cut, pack, progress=lambda p, text: progress(50 + p // 2, text))

        if any(item != Path(temp) for item in output.iterdir()):
            raise FileExistsError("The output folder changed during conversion. Choose an empty folder.")
        staged.rename(target)
    return target


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True, help="Windows Deluxe 5.7.18.1 game folder")
    parser.add_argument("--output", type=Path, required=True, help="new or empty folder on your computer")
    parser.add_argument("--xbla", type=Path, help="optional World XBLA .7z archive or LIVE file")
    parser.add_argument("--directors-cut", type=Path, metavar="ZIP",
                        help="optional Deluxe 4.0 FFD (PC).zip or FFD (Xbox).zip")
    args = parser.parse_args(argv)
    try:
        folder = build(**vars(args))
    except ImportError as exc:
        print(f"Conversion failed. {exc}\nInstall the packages in tools/requirements.txt.", file=sys.stderr)
        return 1
    except Exception as exc:
        print(f"Conversion failed. {exc}", file=sys.stderr)
        return 1
    print(f"Copy the entire {folder} folder into PSP/GAME/ on your Memory Stick.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
