"""Fit KH2 Riku's mesh to the armed Arena guest rig."""
from pathlib import Path
import struct
import sys

import numpy as np

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root.parent / "nmc-recomp/tools/runtime/xion"))
from mdlx import Archive, Model

variant = Archive((root / "fl/data-full/obj/P_EH000.mdlx").read_bytes())
pack = root / "docs/rmc/obj"
ally = Archive((pack / "N_PO010_RTN.mdlx").read_bytes())
mesh, rig = Model(variant.members[4]), Model(ally.members[4])
assert mesh.count == 209 and rig.count == 62

joints = {2: 3, 5: 53, 7: 53, 9: 54, 10: 55, 13: 56, 16: 57, 18: 54,
          20: 58, 21: 59, 24: 60, 27: 61, 29: 58, 31: 3, 34: 28, 35: 28,
          38: 29, 40: 28, 202: 4, 208: 4}
joints.update(dict.fromkeys(range(79, 151), 29))
joints.update({89: 28, 91: 28, 93: 6, 189: 29, 191: 29, 193: 29,
               195: 29, 197: 29, 199: 28, 204: 28, 206: 31})
for source, target in ((0, 0), (110, 25)):
    for old, new in ((42, 5), (45, 6), (46, 7), (49, 10), (52, 10), (77, 7),
                     (55, 11), (58, 12), (59, 13), (61, 14), (62, 15), (63, 16),
                     (65, 17), (66, 18), (67, 19), (69, 20), (70, 21), (71, 22),
                     (73, 23), (74, 24), (75, 25)):
        joints[old + source] = new + target

used = {int(joint) for _, packets in mesh.groups + mesh.shadow for packet in packets for joint in packet.joints}
assert used <= joints.keys(), sorted(used - joints.keys())
mapped = np.array([joints.get(joint, 1) for joint in range(mesh.count)])
# Match the arm pivots, particularly the palm where the native blade attaches.
refit = mesh.rest.copy()
for source, target in ((0, 0), (110, 25)):
    for old, new in ((42, 5), (45, 6), (46, 7), (49, 10), (52, 10)):
        refit[old+source, :3, 3] = rig.rest[new+target, :3, 3]
    refit[55+source:76+source, :3, 3] += rig.rest[10+target, :3, 3] - mesh.rest[49+source, :3, 3]
    refit[77+source, :3, 3] += rig.rest[7+target, :3, 3] - mesh.rest[46+source, :3, 3]

transforms = np.linalg.inv(rig.rest[mapped]) @ refit
expected = []
for _, packets in mesh.groups + mesh.shadow:
    for packet in packets:
        expected.append(packet.points(refit))
        packet.local = np.einsum("nij,nj->ni", transforms[packet.joints], packet.local)
        packet.palette = tuple(mapped[list(packet.palette)])
raw = bytearray(mesh.write())
struct.pack_into("<H", raw, 160, rig.count)
raw[144+mesh.bo:144+mesh.bo+len(rig.bones)] = rig.bones
result = Model(raw)
assert result.bones == rig.bones
actual = [packet.points(result.rest) for _, packets in result.groups + result.shadow for packet in packets]
error = max(float(np.abs(left-right).max()) for left, right in zip(actual, expected, strict=True))
assert error < .001, error
ally.members[4], ally.members[7] = bytes(raw), variant.members[7]
(pack / "MP_RIKU_KH2_RTN.mdlx").write_bytes(ally.write())
print(f"KH2 Riku guest mesh verified against the companion rig, max coordinate error {error:.7g}")
