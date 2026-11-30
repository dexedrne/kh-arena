"""Give the Arena's existing Hooded Riku kit a run loop on its native boss rig."""
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory

import numpy as np
from rig_preview import textured_parts

root = Path(__file__).resolve().parents[1]
work = root.parent
sys.path[:0] = [str(work / "rmc-arena-roster/tools"), str(work / "rmc-arena-model-review/tools")]
from build import archive
from inventory import members
import fit
from prepare_axel import raw, triggers

assets = root / "docs/rmc"
data = root / "fl/data-full"
source_path = data / "obj/P_EH000.mdlx"
target_path = data / "obj/N_EX940_BTL.mdlx"
source, target = [fit.rig.Model(fit.rig.Archive(path.read_bytes()).members[4])
                  for path in (source_path, target_path)]
assert source.count == 209 and target.count == 227
run_clip = fit.slot(source_path.with_suffix(".mset").read_bytes(), 10)
idle_clip = fit.slot(target_path.with_suffix(".mset").read_bytes(), 0)
with TemporaryDirectory() as temp:
    donor, _ = fit.bake(Path(temp), "kh2-run", source_path, run_clip)
    idle, _ = fit.bake(Path(temp), "hooded-idle", target_path, idle_clip)

# Map the hips, both leg chains, neck and both arms. The remaining joints
# follow their parents and retain Hooded Riku's original bind offsets.
joints = {
    2: 2, 5: 9, 6: 10, 9: 13, 12: 16, 14: 20, 15: 21, 18: 24, 21: 27,
    96: 31, 97: 32, 98: 34, 99: 36, 153: 35, 156: 36,
    101: 42, 104: 45, 105: 46, 123: 49, 174: 152, 177: 155, 178: 156, 196: 159,
}
run = np.empty((len(donor), target.count, 4, 4))
pose = idle[12]
for bone, parent in enumerate(target.parents):
    bind = target.rest[bone]
    run[:, bone] = bind if parent < 0 else run[:, parent] @ np.linalg.solve(target.rest[parent], bind)
    if bone in joints:
        donor_bone = joints[bone]
        run[:, bone, :3, :3] = donor[:, donor_bone, :3, :3] @ np.linalg.solve(
            source.rest[donor_bone, :3, :3], bind[:3, :3])
    if 197 <= bone <= 222:
        run[:, bone] = run[:, parent] @ np.linalg.solve(pose[parent], pose[bone])
# The Keyblade is a separate branch. Preserve the authored grip relative to the closed hand.
grip = np.linalg.solve(pose[199], pose[225])
run[:, 225] = run[:, 199] @ grip
run[:, 226] = run[:, 225] @ np.linalg.solve(pose[225], pose[226])

# Let the skirt panels follow the stride so the feet clear the hem.
legs = run[:, [9, 18], 2, 3] - run[:, [5, 14], 2, 3]
legs -= target.rest[[9, 18], 2, 3] - target.rest[[5, 14], 2, 3]
panels = [(29, 32, np.minimum(legs.min(axis=1), 0)),
          (85, 94, np.maximum(legs.max(axis=1), 0)*.7)]
for side, offset in enumerate((0, 24)):
    step = legs[:, side]
    panels.extend(((37+offset, 40+offset, np.maximum(step, 0)),
                   (45+offset, 48+offset, step*.55),
                   (53+offset, 56+offset, np.minimum(step, 0))))
for first, last, swing in panels:
    angle = -np.arctan2(swing, 58)
    turn = np.repeat(np.eye(3)[None], len(run), axis=0)
    turn[:, 1, 1] = turn[:, 2, 2] = np.cos(angle)
    turn[:, 1, 2], turn[:, 2, 1] = -np.sin(angle), np.sin(angle)
    panel = run[:, first:last+1]
    pivot = panel[:, :1, :3, 3].copy()
    panel[:, :, :3, :3] = turn[:, None] @ panel[:, :, :3, :3]
    panel[:, :, :3, 3] = pivot + np.einsum("fij,fbj->fbi", turn, panel[:, :, :3, 3]-pivot)
# Arena steering controls horizontal travel. Keep only the donor's vertical bob.
height = donor[:, 0, 1, 3]
run[:, :, 1, 3] += (height - height.mean())[:, None] * .75
assert np.all(np.ptp(run[:, [9, 18], 2, 3], axis=0) > 45), "Run must animate both legs"
run[-1] = run[0]
assert np.allclose(np.linalg.solve(run[:, 199], run[:, 225]), grip, atol=.001)

run_slot = 1034
base = (assets / "obj/AR_N_EX940_BTL.mset").read_bytes()
slots = members(base)
assert slots[run_slot] == slots[run_slot - 1], "The old run is the idle clip"
motion = bytearray(raw(run))
# Raw attacks hold at their last frame. A run must loop back to its start.
struct.pack_into("<f", motion, 236, 0.)
slots[run_slot] = (17, b"HRun", bytes(archive([
    (9, b"HRun", bytes(motion)), (16, b"HRun", bytes(triggers([], []))),
])))
new_archive = archive(slots)
new_archive[12:16] = base[12:16]
staged = members(new_archive)
assert staged[:run_slot] == members(base)[:run_slot]
(assets / "obj/AR_N_EX940_BTL_PLY.mset").write_bytes(new_archive)

textures = fit.images(data / "remastered/obj/N_EX940_BTL.mdlx")
parts = textured_parts(target, pose, textures)[:2]
yaw = -.22
face = pose[156, :3, 3]
center = np.cos(yaw)*face[0] - np.sin(yaw)*face[2]
head = fit.render(parts, yaw=yaw, bounds=(np.array([center-24, face[1]-26, 0]),
                                           np.array([center+24, face[1]+32, 0])), wh=(128, 128), alpha=True)
head = head.resize((64, 64), fit.Image.Resampling.LANCZOS)
assert head.getbbox() and head.getbbox()[3]-head.getbbox()[1]>=35
(assets / "riku-hooded-hud.rgba").write_bytes(head.tobytes())

sheet = fit.Image.new("RGB", (480, 280), "#202830")
for column, pose in enumerate((idle[12], run[4], run[14])):
    shot = fit.render(textured_parts(target, pose, textures), yaw=.62, wh=(160, 240))
    sheet.paste(shot, (160*column, 0))
sheet.paste(head, (208, 214), head)
sheet.save(root / "proof/hooded-riku-poses.png")
print(f"Hooded Riku run baked across {len(run)} frames on all {target.count} joints")
