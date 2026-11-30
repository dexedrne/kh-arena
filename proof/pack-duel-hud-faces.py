"""Pack the three expressions from each approved 1024×510 player HUD sheet."""
from pathlib import Path
import sys

from PIL import Image

references = Path(sys.argv[1])
output = Path(sys.argv[2])
tiles = []
for fighter in ('xion', 'axel'):
    with Image.open(references / f'{fighter}-player-hud.png') as sheet:
        sheet = sheet.convert('RGBA')
        for left, right in ((0, 299), (299, 561), (561, 840)):
            art = sheet.crop((left, 0, right, 320))
            art = art.crop(art.getchannel('A').getbbox())
            art.thumbnail((62, 62), Image.Resampling.LANCZOS)
            tile = Image.new('RGBA', (64, 64))
            tile.paste(art, ((64 - art.width) // 2, 63 - art.height))
            tiles.append(tile.tobytes())
output.write_bytes(b''.join(tiles))
