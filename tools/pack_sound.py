"""Build the PSP's sound.bin from loose Windows WAVs using PyAV."""

import argparse
from pathlib import Path
import struct


RESOURCES = Path(__file__).resolve().parents[1] / "Game Files" / "resources"
MAX_BANK = 4608 * 1024
# FS04 follows src/sound.h. Three extra clips vary the bite cue.
BASE_CLIPS = (
    "music/menuMusic.wav",
    "music/track1.wav",
    "music/track2.wav",
    "music/track3.wav",
    "music/track4.wav",
    "sounds/bite1.wav",
    "sounds/playerDash.wav",
    "sounds/playerGrow.wav",
    "sounds/playerDie.wav",
    "sounds/stageClear.wav",
    "sounds/oysterBite.wav",
    "sounds/oysterPearl.wav",
    "sounds/freeLife.wav",
    "sounds/starPickup.wav",
    "sounds/playerPoison.wav",
    "sounds/mineExplode.wav",
    "sounds/jdSuckSound.wav",
    "sounds/Mermaid.wav",
    "sounds/mouseOver.wav",
    "sounds/mouseDown.wav",
    "sounds/stageIntro.wav",
    "sounds/eatGulp.wav",
    "sounds/playerStunned.wav",
    "sounds/schoolBonus.wav",
    "sounds/pufferBounce.wav",
    "sounds/BarracudaWarn.wav",
    "sounds/GameOver.wav",
    "sounds/playerSpawn.wav",
    "sounds/speedStart.wav",
    "sounds/speedEnd.wav",
    "sounds/furyStart.wav",
    "sounds/furyEnd.wav",
    "sounds/stunBubble.wav",
    "sounds/feedingFrenzy.wav",
    "sounds/doubleFrenzy.wav",
    "sounds/feedingFrenzyChime.wav",
    "sounds/bite2.wav",
    "sounds/bite3.wav",
    "sounds/bite4.wav",
)

# config/sound/ambience1.xml: MainLoop, WaterAmb, Waves and Bubbles.
AMBIENCE = (
    "sounds/waterloop1.wav",
    "sounds/WaterAmb1.wav",
    "sounds/wateramb2.wav",
    "sounds/wave1.wav",
    "sounds/wave2.wav",
    "sounds/bubbles1.wav",
    "sounds/bubbles2.wav",
)
CLIPS = BASE_CLIPS + AMBIENCE


def make_bank(lengths, body):
    if len(body) > MAX_BANK:
        raise ValueError("Sound bank exceeds the PSP buffer")
    # Keep the original header and payload together so the new player can
    # also load FS04 banks that predate the optional ambience section.
    base = lengths[:len(BASE_CLIPS)]
    offset = sum((frames + 504) // 505 * 256 for frames in base)
    return (struct.pack(f"<4s{len(base)}I", b"FS04", *base) + body[:offset] +
            struct.pack(f"<4s{len(AMBIENCE)}I", b"AMBI", *lengths[len(base):]) + body[offset:])


def chunks(wav):
    """Read RIFF chunks with word-aligned offsets."""
    if wav[:4] != b"RIFF" or wav[8:12] != b"WAVE":
        raise ValueError("Expected RIFF/WAVE")
    pos = 12
    while pos + 8 <= len(wav):
        key, size = struct.unpack_from("<4sI", wav, pos)
        pos += 8
        yield key, wav[pos:pos + size]
        pos += size + (size & 1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    from builder_audio import compile_sound

    bank = compile_sound(RESOURCES)
    args.destination.mkdir(parents=True, exist_ok=True)
    target = args.destination / "sound.bin"
    target.write_bytes(bank)
    print(f"{target} ({len(bank):,} bytes, {len(CLIPS)} mono IMA clips)")


if __name__ == "__main__":
    main()
