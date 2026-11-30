"""Remap Kairi's pale footwear panels to the existing charcoal rubber atlas."""

import sys
from pathlib import Path

import numpy as np
from PIL import Image


root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "fl/tools/xion"))
from mdlx import Archive, Model


assets = (
    Path("looks/kairi/obj/P_EX100.mdlx"),
    Path("rmc/obj/MP_KAIRI_RTN.mdlx"),
)
atlas_path = Path("looks/kairi/remastered/obj/P_EX100.mdlx/-0.dds")
uv_units = 4096
rubber_origin = np.array([0.155, 0.829])
rubber_size = np.array([0.030, 0.040])


def remap(path, destination, atlas):
    archive = Archive(path.read_bytes())
    body = bytearray(archive.members[4])
    model = Model(body)
    height, width = atlas.shape[:2]
    changed = 0
    for material, packets in model.groups:
        if material != 0:
            continue
        for packet in packets:
            assert np.all(packet.nodes[:, 3].reshape(-1, 3) == [16, 16, 32])
            positions = packet.points(model.rest).reshape(-1, 3, 3)
            uv = packet.nodes[:, :2].reshape(-1, 3, 2) / uv_units
            center = uv.mean(axis=1)
            atlas_points = np.floor(center * [width, height]).astype(int)
            x, y = np.clip(atlas_points, 0, [width - 1, height - 1]).T
            colors = atlas[y, x].astype(int)
            boot = (positions[:, :, 1].max(axis=1) < 30) & (center[:, 1] > 0.55) & (center[:, 0] < 0.31)
            pale = (colors.min(axis=1) > 120) & (np.ptp(colors, axis=1) < 45)
            panels = boot & pale
            if not panels.any():
                continue
            relative_uv = np.clip((uv[panels] - [0, 0.55]) / [0.31, 0.45], 0, 1)
            rubber_uv = rubber_origin + relative_uv * rubber_size
            stream = np.frombuffer(body, "<i2", len(packet.nodes) * 2, packet.uv_offset).reshape(-1, 3, 2)
            stream[panels] = np.rint(rubber_uv * uv_units)
            changed += np.count_nonzero(panels)
    assert changed, f"{path.name} has no pale boot panels to remap"
    archive.members[4] = bytes(body)
    destination.parent.mkdir(parents=True, exist_ok=True)
    with destination.open("xb") as output:
        output.write(archive.write())
    print(f"{path.name} remapped {changed} boot triangles")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("Usage: remap-kairi-boot-material.py SOURCE_DOCS STAGING_DOCS")
    source = Path(sys.argv[1])
    output = Path(sys.argv[2])
    with Image.open(source / atlas_path) as image:
        atlas = np.asarray(image.convert("RGB"))
    height, width = atlas.shape[:2]
    left, top = np.floor(rubber_origin * [width, height]).astype(int)
    right, bottom = np.ceil((rubber_origin + rubber_size) * [width, height]).astype(int)
    assert atlas[top:bottom, left:right].max() <= 65, "Expected the charcoal rubber tile"
    for relative in assets:
        remap(source / relative, output / relative, atlas)
