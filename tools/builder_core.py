"""Offline conversion from a verified Windows installation to a PSP game folder."""
import hashlib
import json
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory

from builder_install import (DLC_FILE, install, manage_pack, protect_sources, target_for,
                             validate_eboot, verify_base)
from builder_xbox import resolve_xbla

if getattr(sys, "frozen", False):
    ENGINE = Path(sys._MEIPASS) / "engine"
else:
    ENGINE = Path(__file__).resolve().parents[1] / "psp" / ".builder" / "engine"


def game_root(selected: Path) -> Path:
    """Accept either the folder containing the archive or its installation parent."""
    for folder in (selected, selected / "Game Files"):
        if (folder / "FFArchive.saf").is_file():
            return folder
    raise ValueError("Choose the Windows Deluxe folder containing FFArchive.saf and resources.")


def check_source(root: Path, inputs: dict) -> None:
    missing = []
    changed = []
    for name, (size, digest) in inputs.items():
        item = root / name
        if not item.is_file():
            missing.append(name)
        elif item.stat().st_size != size or hashlib.sha256(item.read_bytes()).hexdigest() != digest:
            changed.append(name)
    if missing:
        raise ValueError("Missing game files\n" + "\n".join(missing) +
                         "\n\nChoose a complete Windows Deluxe 5.7.18.1 installation.")
    if changed:
        raise ValueError("These files differ from the supported Deluxe 5.7.18.1 data\n" +
                         "\n".join(changed) + "\n\nChoose an unmodified copy of the supported game.")


def make_eboot(sfo: bytes, icon: bytes, prx: bytes, pic1: bytes = b"", save_icon: bytes = b"") -> bytes:
    """Match pack-pbp, using the final data section for the savedata icon."""
    sections = (sfo, icon, b"", b"", pic1, b"", prx, save_icon)
    offsets = []
    position = 40
    for section in sections:
        offsets.append(position)
        position += len(section)
    pbp = struct.pack("<4sI8I", b"\0PBP", 0x10000, *offsets) + b"".join(sections)
    validate_eboot(pbp)
    return pbp


def _launcher(archive) -> bytes:
    from pack_ui import compile_icon, compile_save_icon, compile_xmb_background
    icon = compile_icon(archive)
    return make_eboot((ENGINE / "PARAM.SFO").read_bytes(), icon,
                      (ENGINE / "frenzy.prx").read_bytes(), compile_xmb_background(archive),
                      compile_save_icon(icon))


def _base_files(source: Path, target: Path, xbla: Path | None, layout: dict, progress) -> dict:
    """Compile the five files without creating or updating the target game folder."""
    progress(5, "Checking the Windows game files")
    root = game_root(source).resolve()
    target = target.resolve()
    if target == root or root / "resources" in target.parents or target == root / "resources":
        raise ValueError("Choose a separate output folder outside the original game data.")
    check_source(root, layout["inputs"])
    progress(16, "Loading the Windows archive")
    from pack_art import SIZE, compile_art, read_archive
    from pack_levels import compile_levels
    from pack_ui import compile_strings

    archive = read_archive(root / "FFArchive.saf")
    progress(20, "Converting all 40 campaign stages")
    levels = compile_levels(archive)
    with TemporaryDirectory(prefix="ff-psp-") as tmp:
        package = None
        if xbla is not None:
            progress(24, "Verifying the Xbox 360 package")
            package = resolve_xbla(xbla, Path(tmp))
        source_name = "Xbox 360" if package else "Windows"
        progress(40, f"Packing six {source_name} backdrops and sprites")
        art, art_layout = compile_art(archive, package)
        progress(56, "Compiling reef layouts, menus and language data")
        copy = compile_strings(archive, package)
    expected_bytes = layout.get("art_pages", 0) * SIZE * SIZE * 2  # GU_PSM_4444
    if hashlib.sha256(art_layout).hexdigest() != layout["art"] or len(art) != expected_bytes:
        raise ValueError("The sprite layout does not match this engine. Use a matching builder.")
    progress(66, "Converting five tracks, 34 effects and seven ambient sounds")
    from builder_audio import compile_sound

    audio = compile_sound(root / "resources")
    progress(84, "Building the PSP launcher, XMB icon and reef background")
    pbp = _launcher(archive)
    return {"EBOOT.PBP": pbp, "art.bin": art, "type.bin": copy, "sound.bin": audio,
            "levels.bin": levels}


def convert(source: Path | None, output: Path, *, xbla: Path | None = None,
            directors_cut: Path | None = None, remove_directors_cut: bool = False,
            overwrite: bool = False, progress=lambda percent, text: None) -> Path:
    """Compile requested inputs first, then publish everything together."""
    if remove_directors_cut and any((directors_cut, source, xbla)):
        raise ValueError("Remove Director's Cut separately, without any source files.")
    if source is None and (xbla or not (directors_cut or remove_directors_cut)):
        raise ValueError("Choose the Windows game to build or an expansion ZIP to add.")
    protect_sources(output, base=source is not None, xbla=xbla, expansion=directors_cut)
    layout = json.loads((ENGINE / "layout.json").read_text(encoding="utf-8"))
    if remove_directors_cut:
        progress(10, "Checking the installed game and removing only Director's Cut")
        folder = manage_pack(output, layout, None)
        progress(100, "Removed Director's Cut and kept all saves")
        return folder

    if source is None:
        progress(2, "Checking the installed base game")
        verify_base(output, layout)
    else:
        report = progress if directors_cut is None else lambda p, text: progress(p // 2, text)
        files = _base_files(source, target_for(output), xbla, layout, report)
    if directors_cut is None:
        progress(92, "Writing and verifying five game files")
        folder = install(output, files, overwrite=overwrite)
        progress(100, "Installed and verified 40/40 stages")
        return folder

    from dlc_pack import build_pack
    with TemporaryDirectory(prefix="ff-directors-cut-") as tmp:
        pack = Path(tmp) / Path(DLC_FILE).name
        start = 45 if source is not None else 5
        progress(start, "Checking the Director's Cut ZIP")
        build_pack(directors_cut, pack, progress=lambda p, text: progress(
            start + int(p * (90 - start) / 100), text))
        if source is None:
            progress(92, "Installing and verifying Director's Cut")
            folder = manage_pack(output, layout, pack, overwrite=overwrite)
        else:
            progress(92, "Writing and verifying five game files and Director's Cut")
            folder = install(output, files, overwrite=overwrite, pack=pack)
    base = "40/40 stages and " if source is not None else ""
    progress(100, f"Installed and verified {base}Director's Cut")
    return folder
