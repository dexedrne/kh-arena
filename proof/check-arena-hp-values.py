"""Read numeric HP from the top foe and bottom player bars in 800x600 replays."""
from pathlib import Path
from PIL import Image

proof = Path(__file__).resolve().parent
ink = (235, 248, 239)
glyphs = {
    "#.# #.# ### #.# #.#": "H", "##. #.# ##. #.. #..": "P",
    "### #.. ##. #.. #..": "F",
    "### #.. ##. #.. ###": "E", "#.# #.# .#. .#. .#.": "Y",
    "#.# #.# #.# #.# ###": "U", ".#. ##. .#. .#. ###": "1",
    "### ..# ### #.. ###": "2", "#.# #.# ### ..# ..#": "4", "### #.# #.# #.# ###": "0",
    "..# ..# .#. #.. #..": "/", "... ... ... ... ...": " ",
}
glyphs = {shape.replace(" ", ""): char for shape, char in glyphs.items()}

def label(image, left, top, right, bottom):
    points = {(x, y) for x in range(left, right) for y in range(top, bottom)
              if image.getpixel((x, y)) == ink}
    if not points:
        return ""
    left, right = min(x for x, _ in points), max(x for x, _ in points)
    top = min(y for _, y in points)
    height = max(y for _, y in points)-top+1
    text = "".join(glyphs.get("".join(
        "#" if (x + col, top + (row*height+4)//5) in points else "."
        for row in range(5) for col in range(3)
    ), "?") for x in range(left, right+1, 4))
    role, spacer, value = text.partition(" ")
    return role.replace("0", "O") + spacer + value

def verify(run, expected, screenshot):
    seen = set()
    for path in sorted((proof / run / "frames").glob("frame-*.ppm")):
        with Image.open(path) as image:
            blue = image.getpixel((583, 491))
            if blue[2] <= blue[1] + 60:
                continue
            pair = (label(image, 731, 80, 784, 97), label(image, 662, 501, 714, 514))
            if pair == expected:
                image.save(proof / screenshot)
                print(f"{run}: {pair[0]} and {pair[1]}")
                return
            if any(pair):
                seen.add(pair)
    raise AssertionError((expected, sorted(seen)))

solo = proof / "arena-top-foe/run.log"
assert "arena damage target=1 amount=18 remaining=22" in solo.read_text()
verify("arena-top-foe", ("FOE 22/40", "HP 40/40"), "arena-foe-top-practice.png")

pvp = proof / "arena-top-pvp/host/run.log"
assert "arena damage target=1 amount=18 remaining=102" in pvp.read_text()
verify("arena-top-pvp/guest", ("FOE 120/120", "YOU 102/120"), "arena-foe-top-guest.png")
