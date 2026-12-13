"""Package PSP 0.6.6 with the standalone campaign and optional pack loader."""
import argparse
import os
from pathlib import Path
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZipFile


HERE = Path(__file__).resolve().parent
GAME = HERE / "dist" / "FeedingFrenzy"
ZIP = GAME.parent / "FeedingFrenzy-PSP-0.6.6.zip"
FILES = ("EBOOT.PBP", "art.bin", "sound.bin", "type.bin", "levels.bin")
PREFIX = "PSP/GAME/FeedingFrenzy/"


def package():
    data = (GAME / FILES[0]).read_bytes()
    if len(data) < 40 or data[:4] != b"\0PBP":
        raise ValueError("Missing PBP header")
    offsets = struct.unpack_from("<8I", data, 8)
    if offsets[0] != 40 or sorted(offsets) != list(offsets) or offsets[-1] > len(data):
        raise ValueError("Invalid PBP offsets")
    limits = (*offsets, len(data))
    for index, name in ((1, "ICON0.PNG"), (4, "PIC1.PNG"), (7, "SAVEICON.PNG")):
        section = data[limits[index]:limits[index+1]]
        if not section or section != (HERE / "generated" / name).read_bytes():
            raise ValueError(f"Missing or stale XMB artwork in EBOOT.PBP: {name}")
    elf = data[offsets[6]:offsets[7]]
    if len(elf) < 52 or elf[:6] != b"\x7fELF\x01\x01" or struct.unpack_from("<H", elf, 18)[0] != 8:
        raise ValueError("Expected a 32-bit little-endian MIPS executable")
    if b"smoke.txt" in elf:
        raise ValueError("Refusing to package the scripted QA executable")
    if b"levels.bin\0" not in elf:
        raise ValueError("Expected the campaign executable that loads levels.bin")
    if any(not (GAME / name).stat().st_size for name in FILES):
        raise ValueError("Expected five nonempty release files")
    temp = ZIP.with_suffix(".zip.tmp")
    with ZipFile(temp, "w", compression=ZIP_DEFLATED, compresslevel=9) as archive:
        for name in FILES:
            archive.write(GAME / name, PREFIX + name)
    with ZipFile(temp) as archive:
        for name in FILES:
            if archive.read(PREFIX + name) != (GAME / name).read_bytes():
                raise ValueError(f"Package mismatch for {name}")
    temp.replace(ZIP)
    print(f"Verified {len(FILES)} files including the MIPS EBOOT in {ZIP} ({ZIP.stat().st_size:,} bytes)")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qa", action="store_true", help="also build a separate emulator test")
    parser.add_argument("--distro", default="Ubuntu-24.04", help="WSL distribution with PSPDEV")
    art = parser.add_mutually_exclusive_group()
    art.add_argument("--windows-only", action="store_true", help="use Windows backdrops throughout")
    art.add_argument("--xbla", type=Path, help="use Xbox 360 art, eight languages and extended credits from the World .7z or LIVE file")
    args = parser.parse_args()
    def pack(tool, *options):
        subprocess.run([sys.executable, "-B", HERE.parent / "tools" / f"{tool}.py", GAME, *options],
                       cwd=HERE.parent, check=True)

    def presentation(*options):
        pack("pack_art", *options)
        pack("pack_ui", *options)
    if args.xbla:
        sys.path.insert(0, str(HERE.parent / "tools"))
        from builder_xbox import resolve_xbla
        with TemporaryDirectory(prefix="ff-art-") as scratch:
            presentation("--xbla", resolve_xbla(args.xbla.resolve(strict=True), Path(scratch)))
    else:
        presentation("--windows-only")
    for tool in ("pack_sound", "pack_levels"):
        pack(tool)
    cmd = ["bash", "tools/build.sh"]
    if os.name == "nt":
        cmd = ["wsl.exe", "-d", args.distro, "--exec", *cmd]
    if args.qa:
        cmd.append("--qa")
    subprocess.run(cmd, cwd=HERE.parent, check=True)
    package()


if __name__ == "__main__":
    main()
