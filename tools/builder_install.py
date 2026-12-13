"""Publish the PSP base and optional campaign without touching player saves."""

from hashlib import file_digest
import os
from pathlib import Path
import shutil
import stat
import struct
import sys


_GAME = "FeedingFrenzy"
_BOOT = "EBOOT.PBP"
_FILES = ("art.bin", "sound.bin", "type.bin", "levels.bin", _BOOT)  # Publish the launcher last.
DLC_FILE = "DLC/Feeding Frenzy - Director's Cut.ffdlc"
# Both banks use the same verified Deluxe inputs and FS04 layout. The older
# Windows builds used FFmpeg's floating-point MP3 decoder and default resampler.
_SOUND_BANKS = {
    "886a5437dd24a74baefc62ec216b2f2180cea15fa5844ddeaafae9f160c55cf2",
    "5a0811d87dcfb555dfe533574c9038afd61f757a5711a6bc23aee7599cd097e9",
}


def _has_text(sfo: bytes, name: bytes, value: bytes) -> bool:
    """Check a string entry in PARAM.SFO, independent of key order."""
    if len(sfo) < 20 or sfo[:4] != b"\0PSF":
        return False
    keys, values, count = struct.unpack_from("<III", sfo, 8)
    if not 20 + count * 16 <= keys <= values <= len(sfo):
        return False
    for i in range(count):
        key, kind, size, capacity, offset = struct.unpack_from("<HHIII", sfo, 20 + 16 * i)
        if sfo.startswith(name + b"\0", keys + key, values):
            start = values + offset
            return (kind == 0x204 and size <= capacity and start + size <= len(sfo)
                    and sfo[start:start + size] == value + b"\0")
    return False


def validate_eboot(data: bytes) -> None:
    """Recognize the playable Feeding Frenzy homebrew build, including on update."""
    if len(data) < 40 or data[:4] != b"\0PBP":
        raise ValueError("Missing PSP EBOOT.PBP header.")
    offsets = struct.unpack_from("<8I", data, 8)
    if offsets[0] != 40 or offsets[-1] > len(data) or tuple(sorted(offsets)) != offsets:
        raise ValueError("Invalid EBOOT.PBP section offsets.")
    if not _has_text(data[offsets[0]:offsets[1]], b"TITLE", b"Feeding Frenzy"):
        raise ValueError("Expected the Feeding Frenzy release title in PARAM.SFO.")
    elf = data[offsets[6]:offsets[7]]
    if len(elf) < 52 or elf[:6] != b"\x7fELF\x01\x01" or elf[18:20] != b"\x08\x00":
        raise ValueError("Expected a 32-bit little-endian MIPS executable.")
    # Older releases used loose records. New builds use a PSP savedata slot.
    markers = (b"art.bin\0", b"sound.bin\0", b"type.bin\0")
    has_save = b"ff-best.dat\0" in elf or b"PSP/SAVEDATA/FFPS00001DATA00\0" in elf
    if b"smoke.txt" in elf or not has_save or any(name not in elf for name in markers):
        raise ValueError("Expected the playable Feeding Frenzy release executable.")


def _exists(path: Path, *, directory: bool = False) -> bool:
    """Reject reparse points (including junctions) and unexpected file types."""
    try:
        info = path.lstat()
    except FileNotFoundError:
        return False
    attrs = getattr(info, "st_file_attributes", 0)
    if stat.S_ISLNK(info.st_mode) or attrs & stat.FILE_ATTRIBUTE_REPARSE_POINT:
        # macOS places temporary folders under /var/folders or /tmp. Only
        # allow those two system aliases pointing to their standard locations.
        if (sys.platform == "darwin" and directory and path in (Path("/var"), Path("/tmp"))
                and path.resolve(strict=True) == Path("/private") / path.name):
            return True
        raise ValueError(f"Choose a direct path without links or junctions: {path}")
    if directory and not stat.S_ISDIR(info.st_mode):
        raise NotADirectoryError(str(path))
    if not directory and not stat.S_ISREG(info.st_mode):
        raise ValueError(f"Expected a regular file: {path}")
    if not directory and info.st_nlink > 1:
        raise ValueError(f"Cannot replace a hard link: {path}")
    return True


def _recognized(folder: Path) -> bool:
    boot = folder / _BOOT
    if not _exists(boot):
        return False
    try:
        validate_eboot(boot.read_bytes())
    except ValueError:
        return False
    return True


def check_release(boot: bytes) -> int:
    """Return the newest FFDC format supported by this launcher."""
    validate_eboot(boot)
    start, end, *_, code, limit = struct.unpack_from("<8I", boot, 8)
    if not _has_text(boot[start:end], b"APP_VER", b"00.66") or b".ffdlc" not in boot[code:limit]:
        raise ValueError("Install the current base game before adding Director's Cut.")
    return 2


def target_for(output: Path) -> Path:
    """Preview the destination without creating it. The selected folder must exist."""
    root = Path(output).absolute()
    for folder in (*reversed(root.parents), root):
        if not _exists(folder, directory=True):
            raise FileNotFoundError(f"Select an existing destination folder: {root}")
    leaf = root.name.casefold()
    if leaf == _GAME.casefold() and (root.parent.name.casefold() == "game" or _recognized(root)):
        return root
    # A card labelled PSP mounts at /Volumes/PSP or /media/<user>/PSP.
    # Its name is not the PSP directory inside that card.
    start = {"psp": 1, "game": 2}.get(leaf, 0)
    if start and root.is_mount():
        start = 0
    for name in ("PSP", "GAME", _GAME)[start:]:
        child = root / name
        if not _exists(child, directory=True) and root.is_dir():
            # A desktop copy of a FAT card can live on a case-sensitive volume.
            # Reuse the existing folder instead of creating a second game tree.
            matches = [p for p in root.iterdir() if p.name.casefold() == name.casefold()]
            if len(matches) > 1:
                raise ValueError(f"Multiple folders match {name} in {root}. Choose one directly.")
            if matches:
                child = matches[0]
                _exists(child, directory=True)
        root = child
    return root


def _mounted_cards():
    """Probe only removable drive letters or immediate desktop mount points."""
    if sys.platform == "win32":
        import ctypes
        try:
            drives = os.listdrives()
        except OSError:
            return
        for drive in drives:
            try:
                if ctypes.windll.kernel32.GetDriveTypeW(drive) == 2:  # DRIVE_REMOVABLE
                    yield Path(drive)
            except OSError:
                continue
        return
    if sys.platform == "darwin":
        parents = [Path("/Volumes")]
    elif sys.platform.startswith("linux"):
        import getpass
        parents = [Path("/media")]
        try:
            user = getpass.getuser()
        except (OSError, KeyError):
            user = ""
        if user and user != ".." and Path(user).name == user:
            parents.extend((Path("/run/media") / user, Path("/media") / user))
    else:
        return
    for parent in parents:
        try:
            for path in parent.iterdir():
                try:
                    if path.is_mount():
                        yield path
                except OSError:
                    continue
        except OSError:
            continue


def suggested_output() -> str:
    """Suggest a single mounted PSP card. Never create folders during discovery."""
    matches = set()
    for root in _mounted_cards():
        try:
            game = target_for(root).parent
            if game.parent.parent != root or not _exists(game, directory=True):
                continue
            if _exists(game.parent / "SAVEDATA", directory=True):
                matches.add(root)
        except (OSError, ValueError):
            continue  # Missing media, restricted directories and unsafe links.
    return str(next(iter(matches))) if len(matches) == 1 else ""


def protect_sources(output: Path, *, base: bool, xbla: Path | None, expansion: Path | None) -> None:
    """Do not overwrite an original archive, even after a rename or path alias."""
    if not (xbla or expansion):
        return
    target = target_for(output)
    names = list(_FILES) if base else []
    if expansion is not None:
        _exists(target / "DLC", directory=True)
        names.append(DLC_FILE)
    for source in (xbla, expansion):
        if source is None or not source.is_file():
            continue
        for name in names:
            dest = target / name
            if _exists(dest) and source.samefile(dest):
                raise ValueError(f"Move the source archive outside the installation before continuing: {source}")


def _digest(path: Path) -> str:
    with path.open("rb") as stream:
        return file_digest(stream, "sha256").hexdigest()


def matches_sound(digest: str, layout: dict) -> bool:
    """Keep standalone DLC compatible with verified 0.6.x sound banks."""
    expected = layout["base"]["sound.bin"]
    return digest == expected or (expected in _SOUND_BANKS and digest in _SOUND_BANKS)


def verify_base(output: Path, layout: dict) -> int:
    """Verify either installed edition and return the supported FFDC format."""
    target = target_for(output)
    if any(not _exists(target / name) for name in _FILES):
        raise ValueError(f"Choose a complete Feeding Frenzy PSP installation in {target}.")
    pack_limit = check_release((target / _BOOT).read_bytes())
    if _digest(target / "levels.bin") != layout["base"]["levels.bin"]:
        raise ValueError("The installed levels.bin differs from the supported game. Reinstall the base game.")
    if not matches_sound(_digest(target / "sound.bin"), layout):
        raise ValueError("The installed sound.bin differs from the supported game. Reinstall the base game.")
    # Both editions use the same artwork layout. The text bank starts with the
    # fixed-width Deluxe facts, ranks, credits, endings and aquarium names.
    if (target / "art.bin").stat().st_size != layout["art_pages"] * 512 * 512 * 2:
        raise ValueError("The installed art.bin has the wrong size. Reinstall the base game.")
    with (target / "type.bin").open("rb") as stream:
        fixed_text = 51*256 + 21*32 + 2*256 + 2*512 + 6*32
        if stream.read(4) != b"FFT3" or stream.seek(0, 2) < 4 + fixed_text:
            raise ValueError("The installed type.bin is incomplete. Reinstall the base game.")
    return pack_limit


def _verify(path: Path, data: bytes | Path) -> None:
    if not _exists(path):
        raise OSError(f"Verification failed for {path}")
    matches = path.read_bytes() == data if isinstance(data, bytes) else _digest(path) == _digest(data)
    if not matches:
        raise OSError(f"Verification failed for {path}")


def _publish_new(staged: Path, destination: Path) -> None:
    """Refuse files that appeared after staging, even on volumes without hard links."""
    if os.name == "nt":
        staged.rename(destination)
        return
    # On POSIX rename overwrites its destination. Reserve the name first, even
    # on FAT Memory Sticks, then replace just the empty file we created.
    with destination.open("xb") as reservation:
        try:
            staged.rename(destination)
        except BaseException:
            if os.path.samestat(os.fstat(reservation.fileno()), destination.lstat()):
                destination.unlink()
            raise


def install(output: Path, files: dict[str, bytes], *, overwrite: bool = False,
            pack: Path | None = None) -> Path:
    """Publish a complete base and, if requested, its campaign in one transaction."""
    if set(files) != set(_FILES) or any(not isinstance(d, bytes) or not d for d in files.values()):
        raise ValueError("Expected five nonempty files: " + ", ".join(_FILES))
    if pack is None:
        validate_eboot(files[_BOOT])
    return _publish(output, files, pack, overwrite, None)


def manage_pack(output: Path, layout: dict, pack: Path | None, *, overwrite: bool = False) -> Path:
    """Install or replace one pack, or remove only the named pack when pack is None."""
    return _publish(output, {}, pack, overwrite, layout)


def _publish(output: Path, files: dict[str, bytes], pack: Path | None,
             overwrite: bool, layout: dict | None) -> Path:
    """Stage on the destination volume. Roll back the entire set on failure."""
    target = target_for(output)
    standalone = layout is not None
    bundled_limit = check_release(files[_BOOT]) if files and pack is not None else None
    with_dlc = standalone or pack is not None
    removing = standalone and pack is None
    dlc = target / DLC_FILE
    names = [] if standalone else list(_FILES)
    if with_dlc:
        names.insert(0, DLC_FILE)

    def current():
        if target_for(output) != target:
            raise FileExistsError(f"Destination changed while installing: {target}")
        pack_limit = verify_base(output, layout) if standalone else bundled_limit
        if with_dlc:
            _exists(dlc.parent, directory=True)
        found = [name for name in names if _exists(target / name)]
        if removing and not found:
            raise FileNotFoundError(f"No Director's Cut pack in {dlc.parent}.")
        if found and not overwrite and not removing:
            raise FileExistsError(f"Game files already exist in {target}. Use --update to replace them.")
        if not standalone and any(name != DLC_FILE for name in found) and not _recognized(target):
            raise FileExistsError(f"Cannot identify an existing Feeding Frenzy release in {target}. "
                                  "Choose a different destination.")
        identities = {}
        for name in found:
            path = target / name
            info = path.lstat()
            # Read-only files can still be renamed on a writable directory.
            if (getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_READONLY
                    or not info.st_mode & (stat.S_IWUSR | stat.S_IWGRP | stat.S_IWOTH)):
                raise PermissionError(f"The installed file is read-only: {path}")
            identities[name] = (info.st_ino, info.st_size, info.st_mtime_ns)
        return found, identities, pack_limit

    existing, previous, pack_limit = current()
    if pack is not None:
        from dlc_pack import validate_pack
        if not _exists(pack):
            raise ValueError("Missing compiled Director's Cut pack.")
        version = validate_pack(pack)
        if version != pack_limit:
            raise ValueError("Rebuild Director's Cut with this installer.")
    payload = dict(files)
    if pack is not None:
        payload[DLC_FILE] = pack

    target.mkdir(parents=True, exist_ok=True)
    work = target / ".ff-install"
    # Exclusive creation prevents two installers from sharing a rollback directory.
    try:
        work.mkdir()
    except FileExistsError as exc:
        raise OSError(f"Installation in progress or unfinished. Check {work} before retrying.") from exc

    backups = {}
    published = []
    keep_backups = False
    made_dlc = False
    try:
        # A Memory Stick is slow to write. Compare existing files once and
        # leave identical files in place. Always publish the launcher last
        # if any of the game data it references needs replacing.
        unchanged = set()
        for name in existing:
            if name not in payload:
                continue
            data = payload[name]
            path = target / name
            if isinstance(data, bytes):
                same = previous[name][1] == len(data) and path.read_bytes() == data
            else:
                same = previous[name][1] == data.stat().st_size and _digest(path) == _digest(data)
            if same:
                unchanged.add(name)
        if files and not set(files).issubset(unchanged):
            unchanged.discard(_BOOT)
        for name in unchanged:
            del payload[name]
        for name, data in payload.items():
            staged = work / Path(name).name
            with staged.open("xb") as stream:
                if isinstance(data, bytes):
                    stream.write(data)
                else:
                    with data.open("rb") as source:
                        shutil.copyfileobj(source, stream, 1024 * 1024)
                stream.flush()
                os.fsync(stream.fileno())
            _verify(staged, data)
            if name == DLC_FILE and validate_pack(staged) != version:
                raise ValueError("The Director's Cut format changed during installation.")

        # Recheck the destination after staging, before moving any existing files.
        if current() != (existing, previous, pack_limit):
            raise FileExistsError(f"Destination changed while installing: {target}")
        if pack is not None and not _exists(dlc.parent, directory=True):
            dlc.parent.mkdir()
            made_dlc = True

        # Move the old launcher out first so an incomplete update cannot be launched.
        for name in reversed(existing):
            if name in unchanged:
                continue
            backup = work / (Path(name).name + ".old")
            (target / name).rename(backup)
            backups[name] = backup
        for name in names:
            if name not in payload:
                continue
            _publish_new(work / Path(name).name, target / name)
            published.append(name)
        for name, data in payload.items():
            _verify(target / name, data)
        if removing:
            if _exists(dlc):
                raise OSError(f"Could not remove {dlc}")
            # A failed deletion must still be able to restore the previous pack.
            backups[DLC_FILE].unlink()
    except BaseException:
        failures = []
        for name in names:
            try:
                if name in backups and name not in published:
                    _publish_new(backups[name], target / name)
                elif name in backups:
                    backups[name].replace(target / name)
                elif name in published:
                    (target / name).unlink(missing_ok=True)
            except OSError as error:
                failures.append(error)
        if made_dlc and not failures:
            try:
                dlc.parent.rmdir()
            except OSError:
                pass  # Never delete files another program added to this folder.
        if failures:
            keep_backups = True
            raise OSError(f"Rollback incomplete. Keep the recovery files in {work}.") from failures[0]
        raise
    finally:
        if not keep_backups:
            for name in names:
                (work / Path(name).name).unlink(missing_ok=True)
                (work / (Path(name).name + ".old")).unlink(missing_ok=True)
            work.rmdir()
    return target
