"""Create Dark Riku's Arena materials and portraits from the fitted player assets."""
from pathlib import Path
import sys
from tempfile import TemporaryDirectory

import numpy as np
from PIL import Image
from rig_preview import textured_parts

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root.parent / "rmc-arena-model-review/tools"))
import fit

assets = root / "docs/rmc"
obj = assets / "obj"
source = obj / "AR_RIKU.mdlx"
remastered = assets / "remastered/obj"
textures = fit.images(remastered / source.name)
atlas = np.array(textures[0])
assert atlas.shape == (2048, 2048, 4)
for index in range(4):
    # The first row contains the four outfit materials. Protect exposed skin in the shirt tile.
    tile = atlas[:512, index*512:(index+1)*512, :3]
    rgb = tile.astype(float)
    light = rgb @ [0.2126, 0.7152, 0.0722]
    skin = (rgb[:, :, 0]>rgb[:, :, 1]+18) & (rgb[:, :, 1]>rgb[:, :, 2]+9) if index==1 else False
    gold = (rgb[:, :, 0]>rgb[:, :, 2]+33) & (rgb[:, :, 1]>rgb[:, :, 2]+26)
    dark = [8, 8, 15] + light[:, :, None]*[.39, .35, .57]
    if index==1:
        dark = [14, 9, 25] + light[:, :, None]*[.29, .20, .45]
    trim = [43, 20, 97] + light[:, :, None]*[.46, .36, .61]
    edited = np.where(gold[:, :, None], trim, dark)
    tile[:] = np.clip(np.where(np.broadcast_to(skin, light.shape)[:, :, None], rgb, edited),0,255).astype("u1")
textures[0] = Image.fromarray(atlas)

for model_name, variant in (("AR_RIKU.mdlx", "AR_RIKU_DARK.mdlx"),
                            ("MP_RIKU_RTN.mdlx", "MP_RIKU_DARK_RTN.mdlx")):
    archive = fit.rig.Archive((obj / model_name).read_bytes())
    body = archive.members[4]
    archive.members[7] = fit.rig.texpack(archive.members[7], textures)
    packed = archive.write()
    assert fit.rig.Archive(packed).members[4] == body
    (obj / variant).write_bytes(packed)
hd = remastered / "AR_RIKU_DARK.mdlx"
hd.mkdir(parents=True, exist_ok=True)
for index,image in enumerate(textures):
    image.save(hd / f"-{index}.dds")

model = fit.rig.Model(fit.rig.Archive(source.read_bytes()).members[4])
motions = (root / "fl/data-full/obj/P_EX100.mset").read_bytes()
with TemporaryDirectory() as directory:
    poses, _ = fit.bake(Path(directory), "dark-riku", source, fit.slot(motions, 600))
parts = textured_parts(model, poses[6], textures)
preview = fit.render(parts, yaw=-.32, wh=(288,168), alpha=True)
card = Image.new("RGBA", preview.size, "#242239")
card.alpha_composite(preview)
(assets / "riku-dark.rgb").write_bytes(card.convert("RGB").tobytes())

parts = textured_parts(model, model.rest, textures)
face = fit.render(parts, yaw=-.24, bounds=(np.array([-20., 130., 0.]),
                                           np.array([20., 181., 0.])), wh=(128,128), alpha=True)
face = face.resize((64,64), Image.Resampling.LANCZOS)
assert face.getbbox() and face.getbbox()[3]-face.getbbox()[1]>=40
(assets / "riku-dark-hud.rgba").write_bytes(face.tobytes())
print("Dark Riku player and guest bodies, picker image and HUD face staged")
