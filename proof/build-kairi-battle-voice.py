"""Build the private Kairi look's SCD banks from local KH2 and decoded KH3 assets."""
import argparse
from pathlib import Path
import re
import struct
import subprocess

# Subsong numbers in the English KH3 Battle_Kairi bank, in KH2's recording order.
CLIPS = (
    25, 26, 27, 33, 44, 42, 47, 43, 39, 37, 41, 49, 50, 51, 41, 7, 9,
    44, 43, 45, 46, 47, 37, 39, 10, 12, 22, 14, 37, 15, 17, 21,
)


def encode(wav):
    wave = subprocess.check_output([
        "ffmpeg", "-v", "error", "-i", str(wav), "-ac", "1", "-ar", "22050",
        "-c:a", "adpcm_ms", "-block_size", "128", "-f", "wav", "-",
    ])
    offset = 12
    fmt = None
    while offset + 8 <= len(wave):
        chunk, size = struct.unpack_from("<4sI", wave, offset)
        offset += 8
        if chunk == b"fmt ":
            fmt = wave[offset:offset + size]
        elif chunk == b"data":
            if fmt is None or len(fmt) != 50:
                raise ValueError(f"Missing MS ADPCM format for {wav}")
            data = wave[offset:]
            header = struct.pack("<8I", len(data), 1, 22050, 12, 0, 0, len(fmt), 0)
            return header + fmt + data
        offset += size + (size & 1)
    raise ValueError(f"No MS ADPCM audio in {wav}")


def replace_recordings(stock, recordings):
    count = struct.unpack_from("<H", stock, 0x34)[0]
    table = struct.unpack_from("<I", stock, 0x3C)[0]
    if stock[:8] != b"SEDBSSCF" or count != len(CLIPS) or table + 4 * count > len(stock):
        raise ValueError("Unexpected KH2 player battle bank layout")
    offsets = struct.unpack_from(f"<{count}I", stock, table)
    first_recording = min(offsets)
    if first_recording < table + 4 * count or max(offsets) + 32 > len(stock):
        raise ValueError("Invalid recording table in stock SCD")
    bank = bytearray(stock[:first_recording])
    for index, clip in enumerate(CLIPS):
        struct.pack_into("<I", bank, table + 4 * index, len(bank))
        bank.extend(recordings[clip])
        bank.extend(bytes(-len(bank) % 16))
    struct.pack_into("<I", bank, 0x10, len(bank))
    return bank


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stock", type=Path, help="KH2 loose files root")
    parser.add_argument("clips", type=Path, help="Numbered WAVs decoded from the user's KH3 Battle_Kairi bank")
    parser.add_argument("output", type=Path, help="Private Kairi look folder")
    args = parser.parse_args()
    recordings = {clip: encode(args.clips / f"{clip}.wav") for clip in sorted(set(CLIPS))}
    manifest = Path(__file__).resolve().parents[1] / "fl/runtime/look_voice.inc"
    for key in re.findall(r'"([^"]+)"', manifest.read_text()):
        bank = replace_recordings((args.stock / key).read_bytes(), recordings)
        dst = args.output / key
        dst.parent.mkdir(parents=True, exist_ok=True)
        dst.write_bytes(bank)


if __name__ == "__main__":
    main()
