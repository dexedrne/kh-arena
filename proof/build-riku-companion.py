"""Fit the repaired Riku to the armed companion rig and stage his HUD faces."""
import importlib.util
from pathlib import Path

from PIL import Image


root = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("companion_model", root.parent / "rmc-holo-partner/tools/build_data.py")
companion = importlib.util.module_from_spec(spec)
spec.loader.exec_module(companion)
companion.RETAIL = root / "docs/rmc/obj/AR_RIKU.mdlx"
archive = companion.Archive((root / "docs/rmc/obj/N_PO010_RTN.mdlx").read_bytes())
archive.members[4], archive.members[7] = companion.roxas_model(archive)
(root / "docs/rmc/obj/MP_RIKU_RTN.mdlx").write_bytes(archive.write())

tiles = []
for expression in ("healthy", "injured", "exhausted"):
    with Image.open(root.parent / f"rmc-riku-imagegen-hud/art/riku-{expression}.png") as image:
        face = image.convert("RGBA")
    face = face.crop(face.getchannel("A").getbbox())
    face.thumbnail((64, 64), Image.Resampling.LANCZOS)
    tile = Image.new("RGBA", (64, 64))
    tile.paste(face, ((64-face.width)//2, 64-face.height))
    tiles.append(tile.tobytes())
(root / "docs/rmc/riku-hud.rgba").write_bytes(b"".join(tiles))
