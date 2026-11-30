"""Reduce dense Arena meshes while retaining their skeleton and texture mapping."""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

import numpy as np


def simplify(parts):
    import bpy

    for path in sorted(parts.glob("*.npz")):
        with np.load(path) as source:
            points, triangles, uv, skin = (source[key] for key in ("points", "triangles", "uv", "skin"))
            ratio = float(source["ratio"])
        mesh = bpy.data.meshes.new(path.stem)
        mesh.from_pydata(points.tolist(), [], triangles.tolist())
        mesh.update()
        body = bpy.data.objects.new(path.stem, mesh)
        bpy.context.collection.objects.link(body)
        layer = mesh.uv_layers.new()
        for loop in mesh.loops:
            layer.data[loop.index].uv = uv[loop.vertex_index]
        joints = np.flatnonzero(skin.any(axis=0))
        for joint in joints:
            group = body.vertex_groups.new(name=str(joint))
            for vertex in np.flatnonzero(skin[:, joint]):
                group.add([int(vertex)], float(skin[vertex, joint]), "REPLACE")
        decimate = body.modifiers.new("Arena companion triangle budget", "DECIMATE")
        decimate.ratio = ratio
        decimate.use_collapse_triangulate = True
        evaluated = body.evaluated_get(bpy.context.evaluated_depsgraph_get())
        result = evaluated.to_mesh()
        result.calc_loop_triangles()
        corners = np.array([triangle.loops[:] for triangle in result.loop_triangles])
        vertices = np.array([loop.vertex_index for loop in result.loops])
        weights = np.zeros((len(result.vertices), skin.shape[1]))
        for vertex in result.vertices:
            for group in vertex.groups:
                weights[vertex.index, joints[group.group]] = group.weight
        assert np.all(weights.sum(axis=1) > 0)
        weights /= weights.sum(axis=1, keepdims=True)
        np.savez(path, points=np.array([v.co[:] for v in result.vertices]), skin=weights,
                 triangles=vertices[corners], uv=np.array([uv.uv[:] for uv in result.uv_layers.active.data]),
                 uv_triangles=corners)
        evaluated.to_mesh_clear()
        bpy.data.objects.remove(body, do_unlink=True)


def compact_skin(fit, fighter, model):
    rig = fit.rig
    parts, _, _, positions, skin = fit.fit_body(fighter, model)
    points, weights, _, _ = fit.weld(parts, positions, skin)
    original_size = len(model.template)
    new_points, new_weights = {}, {}
    with TemporaryDirectory(prefix="arena-companion-") as temp:
        directory = Path(temp)
        offset = 0
        for index, part in parts:
            span = slice(offset, offset + len(part["pos"]))
            offset = span.stop
            triangle_count = len(part["tri"])
            if triangle_count <= 1900:
                new_points[index], new_weights[index] = points[span], weights[span]
                continue
            np.savez(directory / f"{index}.npz", points=points[span], skin=weights[span],
                     triangles=part["tri"], uv=part["uv"], ratio=.28)
        subprocess.run(["blender", "-b", "-t", "2", "--python-exit-code", "1", "--python", str(Path(__file__).resolve()),
                        "--", str(directory)], check=True)
        for path in sorted(directory.glob("*.npz")):
            index = int(path.stem)
            with np.load(path) as part:
                vertices = part["triangles"].ravel()
                uv = part["uv"][part["uv_triangles"].ravel()]
                corner_keys = np.column_stack((vertices, uv))
                _, used, inverse = np.unique(corner_keys, axis=0, return_index=True, return_inverse=True)
                rig.data[index]["tri"] = inverse.reshape(-1, 3)
                rig.data[index]["uv"] = uv[used]
                new_points[index], new_weights[index] = part["points"][vertices[used]], part["skin"][vertices[used]]
    region = {id(part): index for index, part in parts}
    original_fit, original_weights = rig.fitted, rig.weights
    try:
        rig.fitted = lambda part: new_points[region[id(part)]]
        rig.weights = lambda part, model, index: new_weights[index]
        body = rig.build_model(model)
    finally:
        rig.fitted, rig.weights = original_fit, original_weights
    assert rig.Model(body).bones == model.bones and len(body) < original_size // 2
    return body


if __name__ == "__main__":
    simplify(Path(sys.argv[-1]))
