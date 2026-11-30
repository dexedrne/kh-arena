"""Check command-menu visibility in rendered 800x600 Arena replays."""

import sys
from pathlib import Path

from PIL import Image


def check(replay, expected):
    samples = 0
    for path in sorted((Path(replay) / "frames").glob("frame-*.ppm")):
        with Image.open(path) as frame:
            if frame.size != (800, 600):
                continue
            pixels = frame.load()
            rim = (17, 16, 12)
            if pixels[630, 83] != rim or pixels[532, 513] != rim:
                continue
            # Include the Attack row's red band while its menu fades in.
            menu_red = sum(
                pixels[x, y] in ((124, 16, 33), (148, 24, 33), (50, 6, 13), (60, 10, 13))
                for x in range(18, 152)
                for y in range(409, 440)
            )
            assert (menu_red >= 120) == expected, f"Unexpected command menu visibility in {path}"
            samples += 1
    assert samples, f"{replay} has no matching gameplay captures"
    print(f"{replay}: {samples} gameplay frames, command menu {'visible' if expected else 'hidden'}")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("Usage: check-spectator-commands.py WATCH_REPLAY IDLE_PRACTICE_REPLAY")
    check(sys.argv[1], False)
    check(sys.argv[2], True)
