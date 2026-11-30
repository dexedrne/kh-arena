"""Verify both health bars in an 800x600 rendered Station Plaza duel."""
from pathlib import Path
import re
import sys

from PIL import Image


FILLS = ((88, 206, 8), (249, 140, 34), (238, 73, 56))
TRAIL = (200, 152, 108)
BARS = {"player": (534, 507), "foe": (632, 88)}


def bar_pixels(image, left, top):
    row = [image.getpixel((x, top)) for x in range(left, left + 150)]
    live = [row.count(fill) for fill in FILLS]
    tier = next((i for i, count in enumerate(live) if count), 2)
    return tier, live[tier], row.count(TRAIL)



run = Path(sys.argv[1])
damage = re.findall(r"^arena damage target=([01]) amount=\d+ remaining=(\d+)",
                    (run / "host/run.log").read_text(), re.MULTILINE)
for role, player_side in (("host", "0"), ("guest", "1")):
    samples = {name: [] for name in BARS}
    log = (run / role / "run.log").read_text()
    presents = sorted(map(int, re.findall(r"^kh: gfx dump present=(\d+) ", log, re.MULTILINE)))
    for present in presents:
        path = run / role / "frames" / f"frame-{present:06}.ppm"
        with Image.open(path) as image:
            assert image.size == (800, 600)
            for name, location in BARS.items():
                samples[name].append((path, *bar_pixels(image, *location)))
    for name, captures in samples.items():
        side = player_side if name == "player" else str(1 - int(player_side))
        full = max(live for _, _, live, _ in captures)
        assert full == 150, (role, name, full)
        health = {int(hp) for fighter, hp in damage if fighter == side}
        widths = {}
        for tier in range(3):
            widths[tier] = {max(1, hp * full // 120)
                            for hp in health if (2 - tier) * 120 < 3 * hp <= (3 - tier) * 120}
        previous = set().union(*widths.values(), {full})
        for i, (path, tier, live, damage_trail) in enumerate(captures):
            if damage_trail and live in widths[tier] and live + damage_trail in previous:
                settled = next((other for other, next_tier, value, trail in captures[i+1:]
                                if next_tier == tier and value == live and trail == 0), None)
                if settled:
                    print(f"{role} {name}: {live}/{full} live, {damage_trail} trail, cleared by {settled.name}")
                    if role == "guest" and name == "player":
                        with Image.open(path) as image:
                            image.save(run / "recent-damage.png")
                        with Image.open(settled) as image:
                            image.save(run / "damage-settled.png")
                    break
        else:
            raise AssertionError((role, name, widths, [sample for sample in captures if sample[3] > 2][:12]))
