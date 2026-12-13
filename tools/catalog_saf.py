"""Read the local Deluxe game archive in memory."""
from pathlib import Path
import struct
from typing import NamedTuple
import xml.etree.ElementTree as ET


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_SAF = ROOT / "Game Files" / "FFArchive.saf"
HEADER = struct.Struct("<4sHHI")
DIRECTORY = struct.Struct("<I16sI")
RECORD = struct.Struct("<II16sH")


class Member(NamedTuple):
    offset: int
    size: int
    field16: bytes
    data: bytes


def read_archive(path=DEFAULT_SAF):
    """Return a dict indexed by the archive's original lower-case paths."""
    raw = Path(path).read_bytes()
    if len(raw) < HEADER.size:
        raise ValueError("Truncated FFAS header")
    magic, version_a, version_b, index = HEADER.unpack_from(raw)
    if (magic, version_a, version_b) != (b"FFAS", 1, 0) or not HEADER.size <= index <= len(raw) - DIRECTORY.size:
        raise ValueError("Expected an FFAS v1 header and an in-bounds directory")
    dir_version, _, count = DIRECTORY.unpack_from(raw, index)
    if dir_version != 1:
        raise ValueError("Expected FFAS directory marker 1")
    cursor = index + DIRECTORY.size
    previous_end = HEADER.size
    members = {}
    for i in range(count):
        if cursor + RECORD.size > len(raw):
            raise ValueError(f"Truncated directory record {i}")
        offset, size, field16, path_size = RECORD.unpack_from(raw, cursor)
        cursor += RECORD.size
        name_bytes = raw[cursor:cursor + path_size]
        cursor += path_size
        if len(name_bytes) != path_size or path_size < 2 or not name_bytes.endswith(b"\0") or b"\0" in name_bytes[:-1]:
            raise ValueError(f"Bad path at record {i}")
        name = name_bytes[:-1].decode("ascii")
        if name in members or offset != previous_end or offset + size > index:
            raise ValueError(f"Duplicate name, gap or invalid extent at record {i}")
        previous_end = offset + size
        members[name] = Member(offset, size, field16, raw[offset:previous_end])
    if previous_end != index or cursor != len(raw):
        raise ValueError("Unaccounted bytes in the payload or directory")
    return members


def xml_root(data):
    # The supplied text is ASCII except for a few high bytes in funfacts.xml.
    return ET.fromstring(data.decode("cp1252"))


def normalized(path):
    return path.replace("\\", "/").lower()
