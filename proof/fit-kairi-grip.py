"""Apply the native closed grip to Kairi's nine paired attack clips."""
import argparse
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory


ATTACK_SLOTS = (604, 608, 612, 616, 620, 724, 728, 732, 736)
RIGHT_FINGERS = tuple(range(179, 201))


def build(combo, model_file, native_motions, output):
    root = Path(__file__).resolve().parents[1]
    sys.path.insert(0, str(root.parent / "rmc-arena-model-review/tools"))
    import fit
    from prepare_axel import directory

    np = fit.np
    model = fit.rig.Model(fit.rig.Archive(model_file.read_bytes()).members[4])
    assert model.count == 229 and model.parents[179] == 178
    joints = list(RIGHT_FINGERS)
    parents = np.array(model.parents)[joints]
    assert all(parent == 178 or parent in RIGHT_FINGERS[:i] for i, parent in enumerate(parents))

    reference = fit.slot(native_motions.read_bytes(), 604)
    with TemporaryDirectory(prefix="kairi-native-grip-") as temp:
        poses, _ = fit.bake(Path(temp), "native-grip", model_file, reference)
    grip_pose = poses[10]
    grip = np.linalg.solve(grip_pose[parents], grip_pose[joints])
    bind = np.linalg.solve(model.rest[parents], model.rest[joints])
    assert np.count_nonzero(np.max(np.abs(grip - bind), axis=(1, 2)) > .01) >= 5

    pack = bytearray(combo.read_bytes())
    assert pack[:4] == b"KCB1"
    body, weapon = struct.unpack_from("<2I", pack, 4)
    original_weapon = pack[weapon:]
    for slot in ATTACK_SLOTS:
        _, _, offset, size = struct.unpack_from("<I4sII", pack, body + 16 + 16 * slot)
        base = body + offset
        clip = bytes(pack[base:base + size])
        motion = next(base + start for kind, _, _, start, _ in directory(clip) if kind == 9)
        mode, _, _, _, bones = struct.unpack_from("<5I", pack, motion + 144)
        frames, = struct.unpack_from("<I", pack, motion + 180)
        assert mode == 1 and bones == model.count and frames > 10
        samples = np.frombuffer(pack, "<f4", frames * bones * 16, motion + 240)
        poses = samples.reshape(frames, bones, 4, 4).transpose(0, 1, 3, 2)
        for index, joint in enumerate(joints):
            poses[:, joint] = poses[:, parents[index]] @ grip[index]
        assert np.isfinite(poses).all()

        # Retain the original conservative bounds and include the curled fingers.
        positions = poses[:, joints, :3, 3]
        low = np.minimum(struct.unpack_from("<3f", pack, motion + 192), positions.min(axis=(0, 1)))
        high = np.maximum(struct.unpack_from("<3f", pack, motion + 208), positions.max(axis=(0, 1)))
        struct.pack_into("<3f", pack, motion + 192, *low)
        struct.pack_into("<3f", pack, motion + 208, *high)
        print(f"slot {slot}: {frames} poses")

    assert pack[weapon:] == original_weapon
    output.write_bytes(pack)
    digest = 14695981039346656037
    for byte in pack:
        digest = ((digest ^ byte) * 1099511628211) & 0xffffffffffffffff
    print(f"{len(pack)} bytes, FNV 0x{digest:016x}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("combo", "model", "native_motions", "output"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    build(args.combo, args.model, args.native_motions, args.output)
