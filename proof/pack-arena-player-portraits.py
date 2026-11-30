"""Pack the eight Arena portrait sheets into the HUD and character-select atlases."""
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

root = Path(__file__).resolve().parents[1]
sources = root / "art/arena-illustrated"
assets = root / "docs/rmc"
fighters = (
    ("Roxas", "roxas"), ("Xion", "xion"), ("Axel", "axel"), ("Kairi", "kairi"),
    ("Riku", "riku"), ("KH2 Riku", "kh2-riku"), ("Hooded Riku", "hooded-riku"),
    ("Dark Riku", "dark-riku"),
)
legacy_boxes = ((0, 0, 299, 320), (299, 0, 561, 320), (561, 0, 840, 320))


def cutout(image):
    # Keep the central cutout, dropping detached specks from generated transparency.
    alpha = image.getchannel("A")
    silhouette = alpha.point(lambda value: 255 if value >= 128 else 0)
    center = (image.width // 2, image.height // 2)
    assert silhouette.getpixel(center) == 255
    ImageDraw.floodfill(silhouette, center, 128)
    foreground = silhouette.point(lambda value: 255 if value == 128 else 0)
    bounds = foreground.getbbox()
    assert bounds and 0 < bounds[0] < bounds[2] < image.width
    edge = foreground.filter(ImageFilter.MaxFilter(5))
    image.putalpha(ImageChops.multiply(alpha, edge))
    return image.crop(bounds)


def on_tile(art, side, scale):
    size = (round(art.width * scale), round(art.height * scale))
    art = art.resize(size, Image.Resampling.LANCZOS)
    tile = Image.new("RGBA", (side, side))
    tile.paste(art, ((side - art.width) // 2, side - 1 - art.height))
    return tile


def portrait_tiles(slug):
    filename = "axel-approved.png" if slug == "axel" else f"{slug}.png"
    with Image.open(sources / filename) as picture:
        image = picture.convert("RGBA")
    boxes = legacy_boxes if slug in ("roxas", "axel") else tuple(
        (image.width * i // 3, 0, image.width * (i + 1) // 3, image.height) for i in range(3)
    )
    images = [image.crop(box) for box in boxes]
    if slug == "roxas":
        # Preserve the established HUD crops and expression sizing for the reference fighter.
        images = [part.crop(part.getchannel("A").point(lambda a: 255 if a >= 128 else 0).getbbox())
                  for part in images]
        hud = []
        for part in images:
            # Older Pillow versions drop reducing_gap when resizing RGBA directly.
            part = part.convert("RGBa")
            part.thumbnail((62, 62), Image.Resampling.LANCZOS, reducing_gap=2)
            part = part.convert("RGBA")
            tile = Image.new("RGBA", (64, 64))
            tile.paste(part, ((64 - part.width) // 2, 63 - part.height))
            hud.append(tile)
        neutral = image.crop(legacy_boxes[0])
        neutral = cutout(neutral.crop((0, 0, neutral.width, 318)))
        return hud, on_tile(neutral, 144, 142 / max(neutral.size))
    if slug == "axel":
        # Match the HUD crops already used by the original duel face pack.
        hud = []
        for part in images:
            part = part.crop(part.getchannel("A").getbbox())
            part.thumbnail((62, 62), Image.Resampling.LANCZOS)
            tile = Image.new("RGBA", (64, 64))
            tile.paste(part, ((64 - part.width) // 2, 63 - part.height))
            hud.append(tile)
        neutral = cutout(images[0])
        return hud, on_tile(neutral, 144, 142 / max(neutral.size))
    images = [cutout(part) for part in images]
    size = max(max(part.size) for part in images)
    return [on_tile(part, 64, 62 / size) for part in images], on_tile(images[0], 144, 142 / size)


def write_atlas(name, tiles):
    target = assets / name
    temporary = target.with_suffix(".tmp")
    temporary.write_bytes(b"".join(tile.tobytes() for tile in tiles))
    temporary.replace(target)


preview = Image.new("RGB", (492, 860), "#141c26")
draw = ImageDraw.Draw(preview)
for i, label in enumerate(("Healthy", "Taking damage", "Low HP")):
    draw.text((133 + 113 * i, 14), label, fill="#e6e9ee")
hud, picker = [], []
for row, (name, slug) in enumerate(fighters):
    states, neutral = portrait_tiles(slug)
    assert len({state.tobytes() for state in states}) == 3, slug
    y = 38 + 102 * row
    draw.text((12, y + 36), name, fill="#e6e9ee")
    for i, state in enumerate(states):
        scaled = state.resize((82, 82), Image.Resampling.LANCZOS)
        preview.paste(scaled, (133 + 113 * i, y), scaled)
    hud.extend(states)
    picker.append(neutral)

assets.mkdir(parents=True, exist_ok=True)
write_atlas("arena-player-faces.rgba", hud)
write_atlas("arena-picker-faces.rgba", picker)
output = root / "proof/arena-illustrated-portraits.png"
preview.save(output)
print(f"Packed {len(hud)} HUD expressions and {len(picker)} menu portraits.")
