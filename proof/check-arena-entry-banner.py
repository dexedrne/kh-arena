"""Check 800x600 Arena replay captures for the blank native area banner."""
from pathlib import Path
import sys

from PIL import Image


def has_blank_banner(pixels):
    # The opaque part of the banner spans the same rectangle as the camera moves.
    for y in (285, 295, 305):
        pale = 0
        for x in range(255, 545, 8):
            rgb = pixels[x, y]
            pale += min(rgb) > 175 and max(rgb) - min(rgb) <= 5
        if pale < 30:
            return False
    return True


if len(sys.argv) < 2:
    raise SystemExit('usage: check-arena-entry-banner.py REPLAY_DIR [REPLAY_DIR ...]')

for arg in sys.argv[1:]:
    run = Path(arg)
    sampled = 0
    bad_frames = []
    for path in sorted((run / 'frames').glob('frame-*.ppm')):
        with Image.open(path) as frame:
            if frame.size != (800, 600):
                continue
            pixels = frame.load()
            # Only sample gameplay frames with both replacement HP bars visible.
            if pixels[630, 83] != (17, 16, 12) or pixels[532, 513] != (17, 16, 12):
                continue
            sampled += 1
            if has_blank_banner(pixels):
                bad_frames.append(path.name)
    assert sampled, f'{run} has no 800x600 Arena HUD frames'
    assert not bad_frames, f'{run} showed the blank area banner in {", ".join(bad_frames)}'
    print(f'{run}: {sampled} Arena HUD frames without the blank area banner')
