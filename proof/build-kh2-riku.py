"""Stage the installed KH2 Riku mesh in the Arena player archive."""
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from rig_preview import textured_parts

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root.parent / "rmc-arena-model-review/tools"))
import fit

data = root / "fl/data-full"
body = data / "obj/P_EH000.mdlx"
installed = fit.rig.Archive(body.read_bytes())
player = fit.rig.Archive((root / "docs/rmc/obj/AR_RIKU.mdlx").read_bytes())
player.members[4], player.members[7] = installed.members[4], installed.members[7]
(root / "docs/rmc/obj/AR_RIKU_KH2.mdlx").write_bytes(player.write())

model = fit.rig.Model(installed.members[4])
assert model.count == 209
textures = fit.images(data / "remastered/obj/P_EH000.mdlx")
# HD sheets 3 and 4 are the animated eyes and mouth, outside the four body materials.
textures = [textures[index] for index in (0, 1, 2, 5)]
idle = fit.slot(body.with_suffix(".mset").read_bytes(), 0)
with TemporaryDirectory() as tmp:
    frames, _ = fit.bake(Path(tmp), "kh2-riku-idle", body, idle)
pose = frames[10]
parts = textured_parts(model, pose, textures)
yaw = -.22
(root / "docs/rmc/riku-kh2.rgb").write_bytes(fit.render(parts, yaw=yaw, wh=(288, 168)).tobytes())
hair = parts[3][0]
screen_x = fit.np.cos(yaw)*hair[:, 0] - fit.np.sin(yaw)*hair[:, 2]
center = (screen_x.min()+screen_x.max())/2
top = hair[:, 1].max()
head = fit.render(parts, yaw=yaw, bounds=(fit.np.array([center-19, top-40, 0]),
                                           fit.np.array([center+19, top+1, 0])), wh=(128, 128), alpha=True)
head = head.resize((64, 64), fit.Image.Resampling.LANCZOS)
assert head.getbbox() and head.getbbox()[3]-head.getbbox()[1]>=40
(root / "docs/rmc/riku-kh2-hud.rgba").write_bytes(head.tobytes())
