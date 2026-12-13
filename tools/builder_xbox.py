"""Verify Xbox 360 resources from a LIVE file or a streamed 7-Zip member."""

import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import threading


LIVE_SIZE = 32_235_520
LIVE_SHA256 = "3383cb278aab3650f93d760b6e4cc042bcac57fb4cdc141f95026d684e61daaf"
LIVE_NAME = "F2727A719711C4E6BE4B402D70C1FA917A42E7C658"
MEMBER = (
    "Feeding Frenzy (World) (En,Ja,Fr,De,Es,It,Zh,Ko) (XBLA)/"
    f"584107F1/000D0000/{LIVE_NAME}"
)
WRONG_GAME = (
    "This Xbox file does not match Feeding Frenzy (World) XBLA 584107F1. "
    "Choose the original .7z or its unmodified LIVE file, or clear the archive field to use Windows artwork."
)


def external_environment():
    """Keep system programs from loading the installer's bundled Linux libraries."""
    if not (sys.platform.startswith("linux") and getattr(sys, "frozen", False)):
        return None
    env = os.environ.copy()
    if "LD_LIBRARY_PATH_ORIG" in env:
        env["LD_LIBRARY_PATH"] = env["LD_LIBRARY_PATH_ORIG"]
    else:
        env.pop("LD_LIBRARY_PATH", None)
    return env


def _archive_command(source: Path) -> list[str]:
    archive = str(source.absolute())
    if sys.platform == "win32":
        root = os.environ.get("SystemRoot")
        tar = Path(root) / "System32" / "tar.exe" if root else None
        if tar and tar.is_file():
            return [str(tar), "-xOf", archive, "--", MEMBER]
        hint = "Windows tar.exe is unavailable."
    else:
        for name in ("7zz", "7z", "bsdtar", "tar"):
            program = shutil.which(name)
            if program:
                if name.startswith("7"):
                    return [program, "x", "-so", "-bd", "-y", "-t7z", "--", archive, MEMBER]
                return [program, "-xOf", archive, "--", MEMBER]
        hint = "Install 7-Zip or bsdtar to read .7z files."
    raise ValueError(f"{hint} You can also select the extracted LIVE file {LIVE_NAME}.")


def _read_archive(source: Path) -> bytes:
    command = _archive_command(source)
    error = (f"Could not read the World .7z archive. Select the extracted LIVE file {LIVE_NAME} "
             "or leave Xbox artwork blank.")
    if sys.platform != "win32":
        error += " For .7z support, install 7-Zip or bsdtar."

    # Only stream the requested member. Never let archive paths create files.
    try:
        process = subprocess.Popen(command, env=external_environment(),
                                   stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                   stderr=subprocess.DEVNULL,
                                   creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    except OSError as exc:
        raise ValueError(error) from exc
    with process:
        # A timeout on wait() alone would leave the pipe read unbounded in time.
        timeout = threading.Timer(60, process.kill)
        timeout.start()
        try:
            data = process.stdout.read(LIVE_SIZE + 1)
            if len(data) > LIVE_SIZE:
                raise ValueError(WRONG_GAME)
            if process.wait() or not data:
                raise ValueError(error)
        finally:
            timeout.cancel()
            if process.poll() is None:
                process.kill()
    return data


def resolve_xbla(source: Path, scratch: Path) -> Path:
    """Return a checked LIVE file. The caller owns scratch and its lifetime."""
    source = Path(source)
    if not source.is_file():
        raise ValueError("Select the Xbox .7z archive or LIVE file, or leave Xbox artwork blank.")
    with source.open("rb") as f:
        signature = f.read(6)
        if signature.startswith(b"LIVE"):
            if source.stat().st_size != LIVE_SIZE:
                raise ValueError(WRONG_GAME)
            f.seek(0)
            digest = hashlib.sha256()
            for block in iter(lambda: f.read(1024 * 1024), b""):
                digest.update(block)
            if digest.hexdigest() != LIVE_SHA256:
                raise ValueError(WRONG_GAME)
            return source

    if signature != b"7z\xbc\xaf\x27\x1c":
        raise ValueError("Expected the Feeding Frenzy Xbox .7z archive or an extracted LIVE file.")
    data = _read_archive(source)
    if len(data) != LIVE_SIZE or hashlib.sha256(data).hexdigest() != LIVE_SHA256:
        raise ValueError(WRONG_GAME)

    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=scratch, prefix="xbox-", suffix=".live", delete=False) as output:
        output.write(data)
        return Path(output.name)
