"""Add Kairi's airborne combo and alternate ground finisher to the private pack."""
import argparse
import struct
import sys
import tempfile
from pathlib import Path

SLOTS = {620: "1304", 724: "1311", 728: "1312", 732: "1313", 736: "1313"}
FRIENDS_TRACKS = (128, 2611968)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("looks", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--tools", type=Path, default=Path.home() / "work/rmc-lea")
    args = parser.parse_args()
    sys.path.insert(0, str(args.tools))
    from build_lea import kh, poses, sample, weapon

    def unpack(archive):
        return [(kind, name, archive[offset:offset + size])
                for kind, _, name, offset, size in kh.directory(archive)]

    old = (args.looks / "kairi/combo.bin").read_bytes()
    if old[:4] != b"KCB1":
        raise ValueError("Invalid Kairi combo pack")
    skeleton = kh.load(args.looks / "kairi/obj/P_EX100.mdlx")
    friends = (args.looks / "xion/friends.bin").read_bytes()
    offsets = struct.unpack_from("<2I", old, 4)
    tracks = [unpack(old[offset:]) for offset in offsets]

    with tempfile.TemporaryDirectory() as temporary:
        grip = kh.bake(Path(temporary), "grip", kh.ORIG / "044c0919.5f77.bin",
                      kh.slot((kh.ORIG / "71909f16.f168.bin").read_bytes(), 604))[0][0]
    for slot, source in SLOTS.items():
        templates = [kh.slot(friends[offset:], slot) for offset in FRIENDS_TRACKS]
        duration = struct.unpack_from("<I", kh.field(templates[0], 9), 164)[0]
        names, positions, rotations = sample(args.source / f"{source}.psa", duration // 2 + 1)
        body, scale = poses(skeleton, names, positions, rotations, slot)
        if slot >= 724:
            # The native air action already moves the fighter through the world.
            body[:, :, :3, 3] -= (body[:, 0, :3, 3] - body[0, 0, :3, 3])[:, None, :]
        blade = weapon(skeleton, "R", 178, names, positions, rotations, scale, grip)
        tag = source.encode("ascii")
        for track, template, motion in zip(tracks, templates, (body, blade), strict=True):
            track.extend([(17, b"DUMM", b"")] * (slot + 1 - len(track)))
            track[slot] = (17, tag, kh.archive([(9, tag, kh.raw(motion)), (16, b"trig", kh.field(template, 16))]))
    payload = bytearray(old[:128])
    for lane, track in enumerate(tracks):
        payload.extend(bytes(-len(payload) % 128))
        struct.pack_into("<I", payload, 4 + 4 * lane, len(payload))
        payload.extend(kh.archive(track))
    args.output.write_bytes(payload)
    digest = 14695981039346656037
    for byte in payload:
        digest = ((digest ^ byte) * 1099511628211) & 0xffffffffffffffff
    print(f"{len(payload)} bytes, FNV 0x{digest:016x}")


if __name__ == "__main__":
    main()
