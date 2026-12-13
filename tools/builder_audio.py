"""Build FS04 using PyAV's bundled FFmpeg libraries on each host platform."""

from io import BytesIO
from itertools import chain
from pathlib import Path
import struct

import av

from pack_sound import CLIPS, MAX_BANK, chunks, make_bank


RATE = 22050
BLOCK_BYTES = 256
BLOCK_SAMPLES = 505


def _decoded(container):
    # The default floating-point MP3 decoder changes rounding with CPU SIMD
    # support. Use FFmpeg's fixed-point decoder for the MP3-in-WAV tracks.
    if container.streams.audio[0].codec_context.name == "mp3float":
        decoder = av.CodecContext.create("mp3", "r")
        decoder.flags |= av.codec.context.Flags.bitexact
        for packet in container.demux(audio=0):
            yield from decoder.decode(packet)
    else:
        yield from container.decode(audio=0)


def _trimmed(container, remaining):
    """Remove the final ADPCM block's padding before resampling."""
    for frame in _decoded(container):
        if len(frame.layout.channels) != 1:
            raise ValueError("Expected a mono source")
        if remaining is not None:
            if remaining < frame.samples:
                end = av.AudioFrame(format=frame.format.name, layout=frame.layout.name,
                                    samples=remaining)
                end.sample_rate = frame.sample_rate
                end.planes[0].update(memoryview(frame.planes[0])[:remaining * frame.format.bytes])
                frame = end
            remaining -= frame.samples
        frame.pts = None
        yield frame
        if remaining == 0:
            return
    if remaining:
        raise ValueError("Decoded fewer samples than declared by the WAV fact chunk")


def _encode(path: Path, bank: bytearray) -> int:
    raw = path.read_bytes()
    fact = dict(chunks(raw)).get(b"fact")
    count = struct.unpack_from("<I", fact)[0] if fact is not None else None
    if count == 0:
        raise ValueError("Empty WAV fact chunk")
    encoder = av.CodecContext.create("adpcm_ima_wav", "w")
    encoder.sample_rate = RATE
    encoder.layout = "mono"
    encoder.format = "s16p"
    encoder.options = {"block_size": str(BLOCK_BYTES)}
    encoder.open()
    if encoder.frame_size != BLOCK_SAMPLES:
        raise ValueError("Unexpected IMA encoder block size")
    # The default integer resampler also rounds differently across CPUs.
    resampler = av.AudioResampler(format="s16p", layout="mono", rate=RATE,
                                  options={"internal_sample_fmt": "dblp"})
    start = len(bank)
    samples = 0
    with av.open(BytesIO(raw), format="wav") as container:
        # Flush the resampler first, then flush the encoder's last partial block.
        for source in chain(_trimmed(container, count), [None]):
            for frame in resampler.resample(source):
                samples += frame.samples
                if samples > ((MAX_BANK - start) // BLOCK_BYTES) * BLOCK_SAMPLES:
                    raise ValueError("Sound bank exceeds the PSP buffer")
                for packet in encoder.encode(frame):
                    bank.extend(packet)
        for packet in encoder.encode(None):
            bank.extend(packet)
    blocks = (samples + BLOCK_SAMPLES - 1) // BLOCK_SAMPLES
    if not samples or len(bank) - start != blocks * BLOCK_BYTES:
        raise ValueError("Unexpected IMA payload length")
    return samples


def compile_sound(resources: Path) -> bytes:
    """Return the FS04 bank from an installed game's resources directory."""
    bank = bytearray()
    lengths = []
    for relative in CLIPS:
        try:
            lengths.append(_encode(resources / relative, bank))
        except (OSError, ValueError, struct.error, av.error.FFmpegError) as error:
            raise ValueError(f"Could not convert {relative} ({error})") from error
    return make_bank(lengths, bank)
