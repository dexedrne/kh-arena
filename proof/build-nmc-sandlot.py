"""Keep the Sandlot's NMC controller and spawn the Arena fighter separately."""
from pathlib import Path
import struct
import sys

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root.parent / "rmc-arena-roster/tools"))
from build import archive, members

base = root / "docs/rmc/ard/us/tt04.ard"
rows = members(base.read_bytes())
battle = next(i for i, (kind, tag, _) in enumerate(rows) if (kind, tag) == (13, b"btl\0"))
kind, tag, programs = rows[battle]
start = 0
while start < len(programs):
    number, size = struct.unpack_from("<HH", programs, start)
    if number == 2:
        break
    assert size >= 4
    start += size
assert start < len(programs) and size == 4
spawn = struct.pack("<HHHH4s", 2, 12, 0, 1, b"oppo")
rows[battle] = kind, tag, programs[:start] + spawn + programs[start+size:]

opponent = bytearray(next(data for kind, tag, data in rows if (kind, tag) == (12, b"dona")))
assert len(opponent) == 164 and struct.unpack_from("<I", opponent, 52)[0] == 0x5C
struct.pack_into("<Ifff", opponent, 52, 0x5D, -500, -7, -1050)
struct.pack_into("<H", opponent, 82, 0x7F)
rows.append((12, b"oppo", bytes(opponent)))
(root / "docs/rmc/arena-nmc-tt04.ard").write_bytes(archive(rows))
