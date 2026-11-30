"""Build render geometry from native model groups, including strips continued across packets."""
import numpy as np


def textured_parts(model, pose, textures):
    parts = []
    for material, packets in model.groups:
        points, uv, triangles = [], [], []
        for packet in packets:
            start = len(points)
            points.extend(packet.points(pose))
            uv.extend(packet.nodes[:, :2] / 4096)
            for index, flag in enumerate(packet.nodes[:, 3], start):
                if index >= 2 and flag in (32, 48):
                    left, right = index - 2, index - 1
                    triangles.append((right, left, index) if flag == 48 else (left, right, index))
        parts.append((np.array(points), np.array(uv), np.array(triangles), textures[material]))
    return parts
