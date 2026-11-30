"""Fit the repaired Kairi body to the Arena's armed companion rig."""
import importlib.util
from pathlib import Path

from PIL import Image


root = Path(__file__).resolve().parents[1]
source = root.parent / "rmc-holo-partner/tools/build_data.py"
spec = importlib.util.spec_from_file_location("companion_model", source)
companion = importlib.util.module_from_spec(spec)
spec.loader.exec_module(companion)
companion.RETAIL = root / "docs/looks/kairi/obj/P_EX100.mdlx"
archive = companion.Archive((root / "docs/rmc/obj/N_PO010_RTN.mdlx").read_bytes())
archive.members[4], archive.members[7] = companion.roxas_model(archive)
(root / "docs/rmc/obj/MP_KAIRI_RTN.mdlx").write_bytes(archive.write())

with Image.open(root.parent / "rmc-kairi/renders/kairi-face.png") as image:
    face = image.convert("RGBA")
face = face.crop(face.getchannel("A").getbbox())
face.thumbnail((64, 64), Image.Resampling.LANCZOS)
tile = Image.new("RGBA", (64, 64))
tile.paste(face, ((64-face.width)//2, 64-face.height))
(root / "docs/rmc/kairi-hud.rgba").write_bytes(tile.tobytes())
