"""Check the guest's independent YOU row against host-authoritative damage."""
from pathlib import Path
import re
import sys

from PIL import Image

run = Path(sys.argv[1])
host_log = (run / "host/run.log").read_text()
guest_log = (run / "guest/run.log").read_text()
assert "arena depart role=host" in host_log and "arena depart role=guest" in guest_log
assert "steps done" in host_log and "steps done" in guest_log

full = 134
guest_health = {int(hp): max(1, int(hp)*full//120) for hp in re.findall(
    r"arena damage target=1 amount=[1-9][0-9]* remaining=(\d+)", host_log
) if 30 < int(hp) < 120}
assert guest_health, "The guest must take damage above the critical threshold"

captures = {}
for path in sorted((run / "guest/frames").glob("frame-*.ppm")):
    with Image.open(path) as image:
        rows = [[image.getpixel((x, y)) for x in range(560, 714)] for y in range(502, 525)]
        host_fill = max(row.count((136, 236, 157)) for row in rows[:9])
        guest_fill = max(row.count((131, 234, 208)) for row in rows[9:])
        if host_fill == full and guest_fill and any((235, 248, 239) in row for row in rows[9:]):
            captures.setdefault(guest_fill, path)

assert full in captures, sorted(captures)
matched = captures.keys() & guest_health.values()
assert matched, (sorted(captures), guest_health)
width = max(matched)
hp = next(hp for hp, fill in guest_health.items() if fill == width)
with Image.open(captures[width]) as image:
    image.save(run.parent / "pvp-guest-you-hp.png")
print(f"Guest HUD rendered 120/120 for the host and {hp}/120 on YOU after damage.")
