"""Verify Arena portraits, gauges and optional results placement in captured replays."""
from pathlib import Path
import sys

from PIL import Image

root = Path(__file__).resolve().parents[1]
run = Path(sys.argv[1])
atlas = (root / 'docs/rmc/arena-player-faces.rgba').read_bytes()
roster = ('roxas', 'xion', 'axel', 'kairi', 'riku', 'kh2-riku', 'hooded-riku', 'dark-riku')
picks = dict(arg[2:].split('=', 1) for arg in sys.argv[2:] if arg.startswith('--') and '=' in arg)
expressions = ('neutral', 'hurt', 'critical')
rim = (17, 16, 12)
full_foe_rows = ((86, (88, 206, 8)), (93, (249, 140, 34)), (100, (238, 73, 56)))


def matches(frame, fighter, x, y, width, height, expression=0):
    tile = roster.index(fighter) * 3 + expression
    source = atlas[tile * 16384:(tile + 1) * 16384]
    for row in range(height):
        for col in range(width):
            offset = 4 * ((row * 64 // height) * 64 + col * 64 // width)
            if source[offset + 3] >= 128 and frame.getpixel((x + col, y + row)) != tuple(source[offset:offset + 3]):
                return False
    return True


def matches_player(frame, fighter, expression=0):
    if frame.size == (1600, 600):
        return matches(frame, fighter, 1184, 446, 121, 121, expression)
    return matches(frame, fighter, 688, 410, 91, 91, expression)


def has_arena_hud(frame):
    return frame.size == (800, 600) and all(frame.getpixel(p) == rim for p in ((630, 83), (532, 513)))


if len(sys.argv) > 2 and not picks:
    fighter = sys.argv[2]
    ultrawide = '--ultrawide' in sys.argv
    seen = set()
    sampled = 0
    check_results = '--results' in sys.argv
    results_seen = False
    for path in sorted((run / 'frames').glob('frame-*.ppm')):
        with Image.open(path) as frame:
            if ultrawide:
                if frame.size != (1600, 600) or frame.getpixel((975, 584)) != rim:
                    continue
                assert all(frame.getpixel(p) == rim for p in ((1105, 10), (1311, 25))), \
                    f'{path.name} drew the foe bar outside the gameplay frame'
            elif not has_arena_hud(frame):
                continue
            expression = next((name for index, name in enumerate(expressions)
                               if matches_player(frame, fighter, index)), None)
            assert expression is not None, f'{path.name} did not draw {fighter} in the player HUD slot'
            sampled += 1
            if check_results:
                plate = frame.crop((200, 0, 600, 600))
                rows = [y for y in range(600) if sum(plate.getpixel((x, y)) == (16, 20, 33)
                                                   for x in range(400)) >= 200]
                if len(rows) > 80:
                    assert min(rows) > 103 and max(rows) < 410, (path.name, min(rows), max(rows))
                    if not results_seen:
                        frame.save(run / 'results-hud.png')
                        results_seen = True
            if expression not in seen:
                frame.save(run / f'{fighter}-{expression}.png')
                seen.add(expression)
    required = {'neutral'} if ultrawide else set(expressions)
    assert required <= seen, (fighter, required - seen)
    assert not check_results or results_seen, 'No Arena results panel appeared in the replay'
    print(f'{fighter} HUD matches in all {sampled} Arena samples. Verified {", ".join(sorted(seen))}.')
    sys.exit(0)

expected = {'host': 'xion', 'guest': 'axel'} if picks else {}
expected.update({seat: fighter for fighter, seat in picks.items()})
fighters = tuple(expected.values()) if expected else ('axel', 'xion')
locals_seen = set()
for role in ('host', 'guest'):
    local = expected.get(role)
    sample = None
    seen = set()
    sampled = 0
    for path in sorted((run / role / 'frames').glob('frame-*.ppm')):
        with Image.open(path) as frame:
            if not has_arena_hud(frame):
                continue
            possible = (local,) if local else fighters
            match = next(((fighter, index) for fighter in possible for index in range(len(expressions))
                          if matches_player(frame, fighter, index)), None)
            assert match, f'{role} {path.name} drew the wrong portrait for {local or possible}'
            local, expression = match
            foe = next(fighter for fighter in fighters if fighter != local)
            assert not any(matches(frame, foe, 595, 83, 30, 30, index) for index in range(len(expressions))), \
                f'{role} showed a foe portrait'
            seen.add(expressions[expression])
            sampled += 1
            if expression == 0 and all(frame.crop((632, y, 782, y + 1)).getcolors() == [(150, color)]
                                       for y, color in full_foe_rows):
                sample = path
    assert sample, f'{role} did not render the neutral cutout with the full foe HP bar'
    assert local not in locals_seen, 'Both sides showed the same player portrait'
    locals_seen.add(local)
    with Image.open(sample) as frame:
        frame.save(run / role / f'{local}-hud.png')
    print(f'{role}: {sampled} frames showed {local} by MP and a plain foe HP bar. Seen {", ".join(sorted(seen))}.')
