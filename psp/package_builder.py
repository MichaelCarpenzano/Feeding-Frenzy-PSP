"""Package the 0.6.6 builder without game assets or campaign data."""
import argparse
from hashlib import sha256
from importlib import metadata
import json
from pathlib import Path
import re
import subprocess
import sys
from zipfile import ZIP_DEFLATED, ZipFile

HERE = Path(__file__).resolve().parent
WORK = HERE / ".builder"
ENGINE = WORK / "engine"
NAME = "FeedingFrenzyPSP-Builder"
ENGINE_FILES = ("PARAM.SFO", "frenzy.prx", "layout.json")
sys.path.insert(0, str(HERE.parent / "tools"))
from builder_core import make_eboot
from builder_install import check_release
from pack_sound import CLIPS


def art_pages(header: bytes) -> int:
    matches = re.findall(rb"^#define[ \t]+ART_PAGES[ \t]+(\d+)[ \t]*\r?$", header, re.MULTILINE)
    if len(matches) != 1 or int(matches[0]) < 1:
        raise ValueError("Expected one positive ART_PAGES definition in generated/art.h")
    return int(matches[0])


def prepare():
    # Whitelist the compiled code and metadata. Never ship the development
    # EBOOT.PBP, which contains the local game's icon and reef background.
    release = HERE / "build"
    prx = (release / "frenzy.prx").read_bytes()
    if b"levels.bin\0" not in prx:
        raise ValueError("Rebuild the campaign executable with psp/build.py before packaging.")
    sfo = (release / "PARAM.SFO").read_bytes()
    icon = (HERE / "generated" / "ICON0.PNG").read_bytes()
    pic1 = (HERE / "generated" / "PIC1.PNG").read_bytes()
    save_icon = (HERE / "generated" / "SAVEICON.PNG").read_bytes()
    boot = make_eboot(sfo, icon, prx, pic1, save_icon)
    if boot != (release / "EBOOT.PBP").read_bytes():
        raise ValueError("Run psp/build.py to refresh the matching release files.")
    check_release(boot)
    inputs = json.loads((HERE / "inputs.json").read_text(encoding="utf-8"))
    if inputs.keys() != {"FFArchive.saf", *("resources/" + name for name in CLIPS)}:
        raise ValueError("The game input manifest does not match the converter.")
    art = (HERE / "generated/art.h").read_bytes()
    game = HERE / "dist" / "FeedingFrenzy"
    base = {name: sha256((game / name).read_bytes()).hexdigest()
            for name in ("levels.bin", "sound.bin")}
    layout = dict(art=sha256(art).hexdigest(), art_pages=art_pages(art), inputs=inputs, base=base)
    ENGINE.mkdir(parents=True, exist_ok=True)
    (ENGINE / "PARAM.SFO").write_bytes(sfo)
    (ENGINE / "frenzy.prx").write_bytes(prx)
    (ENGINE / "layout.json").write_text(json.dumps(layout), encoding="utf-8")


def manual_kit():
    """Bundle only the independent converter, project artwork and code-only PSP engine."""
    modules = (
        "aquarium", "builder_audio", "builder_core", "builder_install", "builder_xbox",
        "catalog_saf", "convert", "directors_cut", "dlc_pack", "fish_anim", "localize",
        "pack_art", "pack_levels", "pack_sound", "pack_ui", "reef",
    )
    files = [HERE.parent / "tools" / (name + ".py") for name in modules]
    files += [ENGINE / name for name in ENGINE_FILES]
    files += [HERE / "artwork/handheld.png", HERE.parent / "tools/requirements.txt",
              HERE.parent / "README.md"]
    kit = HERE / "dist" / "FeedingFrenzyPSP-Manual.zip"
    kit.parent.mkdir(exist_ok=True)
    prefix = "FeedingFrenzyPSP-Manual/"
    with ZipFile(kit, "w", compression=ZIP_DEFLATED, compresslevel=9) as archive:
        for path in files:
            archive.write(path, prefix + path.relative_to(HERE.parent).as_posix())
    with ZipFile(kit) as archive:
        for path in files:
            assert archive.read(prefix + path.relative_to(HERE.parent).as_posix()) == path.read_bytes()
    print(f"Verified {len(files)} files in {kit}")


def notices():
    base = Path(sys.base_prefix)
    texts = ["Feeding Frenzy PSP Builder 0.6.6  |  Optional Director's Cut importer",
             "Uses FFmpeg libraries provided by the PyAV wheel.\n"
             "https://ffmpeg.org/   https://github.com/PyAV-Org/PyAV",
             "https://docs.python.org/3/license.html   https://www.tcl.tk/software/tcltk/license.html"]
    for license_file in (base / "LICENSE.txt", base / "lib" / f"python{sys.version_info.major}.{sys.version_info.minor}" / "LICENSE.txt"):
        if license_file.is_file():
            texts.append(license_file.read_text(encoding="utf-8", errors="replace"))
            break
    for file in sorted((base / "tcl").glob("*/license.terms")):
        texts.append(file.read_text(encoding="utf-8", errors="replace"))
    for name in ("av", "Pillow", "numpy", "pyinstaller"):
        package = metadata.distribution(name)
        texts.append(f"{name} {package.version}")
        for item in package.files or []:
            if ".dist-info" in str(item) and "license" in item.name.lower():
                texts.append(package.locate_file(item).read_text(encoding="utf-8", errors="replace"))
    (WORK / "Notices.txt").write_text("\n\n".join(texts), encoding="utf-8")


def check_bundle():
    from PyInstaller.archive.readers import CArchiveReader
    if sys.platform == "darwin":
        contents = HERE / "dist" / (NAME + ".app") / "Contents"
        resources = contents / "Resources"
        files = {path.relative_to(resources).as_posix().lower(): path
                 for path in resources.rglob("*") if path.is_file()}
        extract = Path.read_bytes
    else:
        packed = CArchiveReader(str(HERE / "dist" / (NAME + (".exe" if sys.platform == "win32" else ""))))
        files = {name.replace("\\", "/").lower(): name for name in packed.toc}
        extract = packed.extract
    allow = {"engine/frenzy.prx", "engine/param.sfo", "engine/layout.json"}
    if {name for name in files if name.startswith("engine/")} != allow:
        raise ValueError("Unexpected engine payload")
    art = "artwork/handheld.png"
    media = (".png", ".gif", ".eps", ".svg", ".jpg", ".jpeg", ".bmp", ".webp", ".ico",
             ".mp3", ".ogg", ".wav", ".flac", ".mp4", ".xex", ".xwb", ".xnb", ".ttf", ".otf")
    if {name for name in files if name.endswith(media)} != {art}:
        raise ValueError("Expected only the project-drawn controller guide in the installer")
    if extract(files[art]) != (HERE / art).read_bytes():
        raise ValueError("Unexpected controller guide")
    for name in files:
        # Keep generated game files, including levels.bin, outside the builder.
        if name.endswith((".saf", ".pbp", ".wav", ".7z", ".xpr", ".bin", ".ffdlc",
                          "icon0.png", "saveicon.png", "pic1.png", "ffmpeg.exe")) or (name.endswith(".zip") and name != "base_library.zip"):
            raise ValueError("Unexpected packaged file " + name)
    for file in ENGINE_FILES:
        if extract(files["engine/" + file.lower()]) != (ENGINE / file).read_bytes():
            raise ValueError("Mismatched packaged engine data")
    print("Verified that the only engine payloads are the PRX, SFO and layout metadata.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--prepare", action="store_true", help="stage just the runtime data for development")
    mode.add_argument("--manual", action="store_true", help="create just the manual conversion kit")
    parser.add_argument("--from-engine", action="store_true", help="freeze a previously prepared runtime")
    args = parser.parse_args()
    if not args.from_engine:
        prepare()
    if args.prepare:
        return
    if args.manual:
        manual_kit()
        return
    from builder_brand import icon_image
    notices()
    if sys.platform == "darwin":
        icon_image().save(WORK / "builder.icns")
    elif sys.platform == "win32":
        icon_image().save(WORK / "builder.ico", sizes=[(16, 16), (32, 32), (48, 48), (128, 128)])
    command = [sys.executable, "-m", "PyInstaller", "--noconfirm", "--distpath", str(HERE / "dist"),
               "--workpath", str(WORK / "freeze"), str(HERE / "builder.spec")]
    subprocess.run(command, check=True, cwd=HERE)
    check_bundle()


if __name__ == "__main__":
    main()
