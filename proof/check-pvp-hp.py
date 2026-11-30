"""Verify a single rendered Versus round on both seats at 800x600."""
from pathlib import Path
import re
import sys
from PIL import Image

run = Path(sys.argv[1])
host_log = (run / "host/run.log").read_text()
guest_log = (run / "guest/run.log").read_text()
assert "arena depart role=host" in host_log and "arena depart role=guest" in guest_log
assert "steps done" in host_log and "steps done" in guest_log

TRACK = 150
RIM = (17, 16, 12)
FILLS = ((88, 206, 8), (249, 140, 34), (238, 73, 56))
TRAIL = (200, 152, 108)
EMPTY = (30, 33, 24)
PLAYER = (534, 507)
FOE = (632, 88)
PLAYER_BOUNDS = ((532, 502), (685, 513))
FOE_BOUNDS = ((630, 83), (783, 94))

rounds = re.findall(r"^arena guest round ready hp=(\d+),(\d+)$", guest_log, re.MULTILINE)
assert len(rounds) == 1, "Expected one round and its opening HP snapshot"
maximum = tuple(map(int, rounds[0]))
assert min(maximum) > 0, maximum


def health_widths(health):
    assert all(0 <= hp <= limit for hp, limit in zip(health, maximum)), health
    return tuple(bar_fill(hp, limit) for hp, limit in zip(health, maximum))


def bar_fill(hp, limit):
    tier = 0 if 3 * hp > 2 * limit else 1 if 3 * hp > limit else 2
    return (tier, max(1, hp * TRACK // limit) if hp else 0)


def widths_at(image, location):
    left, y = location
    row = [image.getpixel((x, y)) for x in range(left, left + TRACK)]
    tiers = [tier for tier, color in enumerate(FILLS) if color in row]
    assert len(tiers) <= 1, (location, tiers)
    tier = tiers[0] if tiers else 2
    fill = FILLS[tier]
    live, trail = row.count(fill), row.count(TRAIL)
    assert row == [fill] * live + [TRAIL] * trail + [EMPTY] * (TRACK - live - trail), location
    return tier, live


health = list(maximum)
states = [health_widths(health)]
host_present = {}
for line in host_log.splitlines():
    damage = re.match(r"arena damage target=([01]) amount=\d+ remaining=(\d+)$", line)
    if damage:
        health[int(damage[1])] = int(damage[2])
        states.append(health_widths(health))
    capture = re.match(r"kh: gfx dump present=(\d+) ", line)
    if capture:
        host_present[int(capture[1])] = states[-1]

for role, log in (("host", host_log), ("guest", guest_log)):
    sampled = 0
    cursor = 0
    seen = set()
    mp_visible = False
    # The frame log is written after the full image has been closed.
    presents = sorted(map(int, re.findall(r"^kh: gfx dump present=(\d+) ", log, re.MULTILINE)))
    for present in presents:
        path = run / role / "frames" / f"frame-{present:06}.ppm"
        with Image.open(path) as image:
            assert image.size == (800, 600), path
            has_player = all(image.getpixel(point) == RIM for point in PLAYER_BOUNDS)
            has_foe = all(image.getpixel(point) == RIM for point in FOE_BOUNDS)
            if not has_player and not has_foe:
                continue
            assert has_player and has_foe, (path, "Expected both Arena HP bars")
            player, foe = widths_at(image, PLAYER), widths_at(image, FOE)
            _, green, blue = image.getpixel((555, 491))
            mp_visible |= blue > green + 60
            sample = (player, foe) if role == "host" else (foe, player)
            if role == "host":
                assert sample == host_present.get(present), (path, sample, host_present.get(present))
            else:
                try:
                    cursor = states.index(sample, cursor)
                except ValueError:
                    raise AssertionError((path, sample, states[cursor:])) from None
            seen.add(sample)
            sampled += 1
    full = (0, TRACK)
    assert (full, full) in seen and mp_visible, (role, seen, mp_visible)
    assert all(any(pair[side] != full for pair in seen) for side in range(2)), (role, seen)
    assert any(pair[::-1] not in states for pair in seen), (role, seen)
    print(f"{role}: {sampled} frames showed local HP under MP and opponent HP at the top")
