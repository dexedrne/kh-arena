"""Compare the two rendered HP rows with authoritative Arena damage."""
from pathlib import Path
import re
from PIL import Image

proof = Path(__file__).resolve().parent
full = 134
green = (136, 236, 157)
amber = (255, 167, 81)
red = (255, 137, 148)
teal = (131, 234, 208)

def verify(run, upper_color, lower_color, expected, filename):
    frames = run / "frames"
    for path in sorted(frames.glob("frame-*.ppm")):
        with Image.open(path) as image:
            rows = [[image.getpixel((x, y)) for x in range(560, 714)] for y in range(502, 525)]
            upper = max(row.count(upper_color) for row in rows[:9])
            lower = max(row.count(lower_color) for row in rows[9:])
            if (upper, lower) in expected:
                mp = image.getpixel((583, 491))
                if mp[2] <= mp[1] + 60:
                    continue
                for section in (rows[:9], rows[9:]):
                    assert any((235, 248, 239) in row for row in section), "Missing row label"
                image.save(proof / filename)
                return (upper, lower)
    raise AssertionError((run, expected))

solo = proof / "arena-health-riku"
assert "remaining=1" in (solo / "run.log").read_text()
assert verify(solo, green, red, {(full, full)}, "arena-player-and-foe.png") == (full, full)
assert verify(solo, amber, red, {(full//20, full)}, "arena-player-critical-and-foe.png") == (full//20, full)

pvp = proof / "arena-health-pvp"
host = (pvp / "host/run.log").read_text()
guest = (pvp / "guest/run.log").read_text()
assert "steps done" in host and "steps done" in guest
damage = {int(hp) for hp in re.findall(r"arena damage target=1 amount=[1-9]\d* remaining=(\d+)", host)}
expected = {(full, hp*full//120) for hp in damage if 30 < hp < 120}
verify(pvp / "guest", red, teal, expected, "arena-guest-and-foe.png")
print("Practice showed separate full and critical player HP. The PvP guest's YOU bar matched the host's damage log while FOE stayed full.")
foe = proof / "arena-health-foe"
assert "arena damage target=1 amount=18 remaining=22" in (foe / "run.log").read_text()
verify(foe, green, red, {(full, 22*full//40)}, "arena-foe-damaged.png")
print("Practice FOE showed 22/40 after an 18-point hit while player HP stayed full.")
