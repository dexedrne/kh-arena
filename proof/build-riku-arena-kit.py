"""Author shared Arena Riku attacks and bind them to the project's installed models."""
import argparse
from dataclasses import dataclass, replace
from pathlib import Path
from shutil import copyfile, copytree
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace

from compact_arena_mesh import compact_skin

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT.parent / project / "tools") for project in
               ("rmc-arena-roster", "rmc-arena-model-review")]
from build import archive
from inventory import members
import fit
from prepare_axel import raw, triggers

np = fit.np
FIRST_SLOT = 1024
AIR_SLOT = FIRST_SLOT + 11
DATA = ROOT / "fl/data-full/obj"
HOODED_JOINTS = (2, 5, 6, 9, 12, 14, 15, 18, 21, 96, 97, 98, 153, 156,
                 101, 104, 105, 123, 174, 177, 178, 196)
JOINT_MAPS = {
    # Hips, both legs, spine and head, then both sword-arm chains.
    "player": (2, 11, 12, 15, 17, 40, 41, 44, 46, 65, 66, 67, 137, 140,
               74, 78, 79, 85, 166, 170, 171, 177),
    "kh2": (2, 9, 10, 13, 16, 20, 21, 24, 27, 31, 32, 34, 35, 36,
            42, 45, 46, 49, 152, 155, 156, 159),
    "guest": (53, 54, 55, 56, 57, 58, 59, 60, 61, 2, 3, 4, 28, 29,
              5, 6, 7, 9, 30, 31, 32, 34),
}
HOODED_GRIP = (200, 201, 203, 206, 207, 209, 210, 211, 213, 214,
               215, 217, 218, 219, 221, 222)
GRIP_MAPS = {
    "player": (178, 179, 181, 184, 185, 187, 188, 189, 191, 192,
               193, 195, 196, 197, 199, 200),
    "kh2": (163, 164, 166, 169, 170, 172, 173, 174, 176, 177,
            178, 180, 181, 182, 184, 185),
    "guest": (35, 36, 37, 38, 39, 40, 41, 42, 43, 44,
              45, 46, 47, 48, 49, 50),
}


@dataclass(frozen=True)
class Move:
    label: str
    tag: bytes
    bank: int
    duration: int
    contact: tuple[int, int]
    attack_id: int
    damage: int
    reach: int
    radius: int
    # Donor motion slot and source window (start, contact start/end, end).
    donor: str
    slot: int
    source_window: tuple[int, int, int, int]


HOODED = "N_EX940_BTL"
PLAYABLE = "P_EH000"
DAYS = "Days"
MOVES = (
    Move("Crosscut", b"RCut", 0, 30, (10, 18), 128, 4, 91, 66, HOODED, 201, (0, 22, 36, 44)),
    Move("Rising Turn", b"RRis", 1, 34, (14, 26), 128, 5, 93, 60, HOODED, 202, (0, 14, 28, 48)),
    Move("Twilight Break", b"RBrk", 2, 44, (16, 24), 1563, 7, 103, 57, HOODED, 204, (0, 20, 25, 36)),
    Move("Rising Edge", b"RLft", 3, 40, (14, 20), 129, 6, 89, 45, HOODED, 201, (25, 36, 44, 59)),
    Move("Crescent Sweep", b"RSwp", 4, 48, (17, 23), 1558, 7, 119, 57, HOODED, 201, (51, 65, 79, 97)),
    Move("Shadow Counter", b"RShd", 5, 38, (10, 16), 1564, 8, 113, 55, HOODED, 206, (0, 34, 45, 56)),
    Move("Falling Cut", b"RAir", 11, 32, (12, 18), 1561, 6, 82, 51, PLAYABLE, 774, (0, 24, 30, 40)),
)


def sample_days_finisher(rom, scratch):
    project = ROOT.parent / "khdays-ios/src"
    sys.path.insert(0, str(project / "tools"))
    from extract_data import parse_fat, parse_fnt, read_exact, read_header
    from decompress_data import decompress_nitro

    size = rom.stat().st_size
    with rom.open("rb") as stream:
        header = read_header(stream, size)
        fat = parse_fat(read_exact(stream, header.fat_offset, header.fat_size, "FAT"), size)
        records = parse_fnt(read_exact(stream, header.fnt_offset, header.fnt_size, "FNT"), len(fat))
        paths = {str(path): fat[index] for index, path in records.items()}
        model, pack = [read_exact(stream, paths[name].start, paths[name].size, name)
                       for name in ("ba/ch/ri/def_h.p.z", "ba/ch/ri/am.p2")]
    _, model = decompress_nitro(model)
    # Entry 2 is the B002 body motion. The weapon track is a separate archive.
    assert pack[:2] == b"P2"
    entries, = struct.unpack_from("<H", pack, 2)
    entries &= 0x1ff
    assert entries > 2
    base, = struct.unpack_from("<I", pack, 12)
    page, = struct.unpack_from("<H", pack, 20)
    descriptor, = struct.unpack_from("<I", pack, 16 + ((entries + 1) // 2) * 4 + 8)
    start = base + (page << 9)
    size = descriptor & 0x7fffffff
    assert start + size <= len(pack)
    clip = pack[start:start + size]
    if descriptor >> 31:
        _, clip = decompress_nitro(clip)
    start = clip.index(b"BCA0")
    size, = struct.unpack_from("<I", clip, start + 8)
    clip = clip[start:start + size]
    assert len(clip) == size and b"b_ri_B002\0" in clip
    model_path, clip_path = scratch / "riku.kaph", scratch / "riku.bca"
    model_path.write_bytes(model)
    clip_path.write_bytes(clip)
    tool = scratch / "sample-days-riku"
    decoder = project / "assets"
    subprocess.run(["c++", "-std=c++20", "-O2", "-I", decoder / "include",
                    ROOT / "proof/sample-days-riku.cpp", decoder / "src/animation.cpp",
                    decoder / "src/mesh.cpp", "-o", tool], check=True)
    output = subprocess.check_output([tool, model_path, clip_path], text=True).splitlines()
    frames, count = map(int, output[0].split())
    names = output[1:count+1]
    matrices = np.fromstring(" ".join(output[count+1:]), sep=" ").reshape(
        frames + 1, count, 4, 4).transpose(0, 1, 3, 2)
    days_joints = ("Pelvis", "L_Thigh", "L_Calf", "L_Foot", "L_Foot", "R_Thigh", "R_Calf",
                   "R_Foot", "R_Foot", "Spine", "Spine", "Spine1", "Neck", "Head", "L_Clavicle",
                   "L_UpperArm", "L_Forearm", "L_Hand", "R_Clavicle", "R_UpperArm", "R_Forearm", "R_Hand")
    joints = {target: names.index(f"Bip01_{source}")
              for target, source in zip(HOODED_JOINTS, days_joints, strict=True)}
    del joints[12], joints[21], joints[97]
    return matrices[1:], SimpleNamespace(rest=matrices[0], joints=joints)


def donor_motion(move, poses, source, model, stance):
    ticks = np.arange(0, move.duration + 1, 2)
    frames = np.interp(ticks, [0, *move.contact, move.duration], move.source_window) / 2
    assert frames[-1] <= len(poses)
    # Keep native joint transforms orthogonal. Arena owns travel and elevation.
    poses = poses[np.minimum(np.rint(frames).astype(int), len(poses) - 1)].copy()
    if move.donor != HOODED:
        joints = (source.joints if move.donor == DAYS else
                  dict(zip(HOODED_JOINTS, JOINT_MAPS["kh2"], strict=True)))
        poses = fit_to_rig(poses, source, model, joints=joints)
        poses[:, 225] = poses[:, 199] @ np.linalg.solve(stance[199], stance[225])
        poses[:, 226] = poses[:, 225] @ np.linalg.solve(stance[225], stance[226])
    poses[:, :, (0, 2), 3] -= poses[:, :1, (0, 2), 3]
    if move.bank != AIR_SLOT - FIRST_SLOT:
        feet = [9, 12, 18, 21]
        floor = stance[feet, 1, 3].min()
        poses[:, :, 1, 3] -= (poses[:, feet, 1, 3].min(axis=1) - floor)[:, None]
    return poses


def fit_to_rig(poses, source, target, layout=None, *, joints=None):
    if joints is None:
        joints = dict(zip(JOINT_MAPS[layout], HOODED_JOINTS, strict=True))
        joints.update(zip(GRIP_MAPS[layout], HOODED_GRIP, strict=True))
    result = np.empty((len(poses), target.count, 4, 4))
    for joint, parent in enumerate(target.parents):
        bind = target.rest[joint]
        if parent < 0:
            result[:, joint] = bind
            result[:, joint, 1, 3] += poses[:, 0, 1, 3] - poses[0, 0, 1, 3]
        else:
            result[:, joint] = result[:, parent] @ np.linalg.solve(target.rest[parent], bind)
        if joint in joints:
            donor = joints[joint]
            result[:, joint, :3, :3] = poses[:, donor, :3, :3] @ np.linalg.solve(
                source.rest[donor, :3, :3], bind[:3, :3])
    return result


def add_contacts(body, rows):
    collision = bytearray(body.members[23])
    old_count, = struct.unpack_from("<I", collision)
    shape = struct.Struct("<BBhBBH6h")
    assert len(collision) == 64 + old_count * shape.size
    groups = {row[0] for row in shape.iter_unpack(collision[64:])}
    for group, dims in rows:
        assert 0 <= group < 32 and group not in groups
        collision.extend(shape.pack(group, 0, 0, 6, 3, 0x4000, *dims))
    struct.pack_into("<I", collision, 0, old_count + len(rows))
    body.members[23] = bytes(collision)


def contact_trigger(move, group):
    return bytes(triggers([(*move.contact, 10, (move.attack_id, group))], []))


def write_track(path, template, slots):
    entries = members(template)
    entries.extend([(17, b"DUMM", b"")] * max(0, FIRST_SLOT + len(slots) - len(entries)))
    entries[FIRST_SLOT:FIRST_SLOT + len(slots)] = slots
    motion = archive(entries)
    motion[12:16] = template[12:16]
    path.write_bytes(motion)
    assert members(motion)[FIRST_SLOT:FIRST_SLOT + len(slots)] == slots


def add_solo_weapon(part, model, material, half_atlas):
    header = 144
    bones, aux, groups = struct.unpack_from("<3I", part, header + 20)
    weapon_group = len(model.groups) - 1
    original = model.template
    material_offset = header + 32 * (weapon_group + 1)
    assert all(p.palette == (226,) for p in model.groups[weapon_group][1])
    group = bytearray(original[material_offset:material_offset + 32])
    old_dma, old_pal, tags = struct.unpack_from("<3I", group, 16)
    table_end = header + 32 * (groups + 1)
    # The extra group header shifts main-section offsets. Shadow offsets are section-relative.
    part[table_end:table_end] = group
    struct.pack_into("<3I", part, header + 20, bones + 32, aux + 32, groups + 1)
    shadow, = struct.unpack_from("<I", part, header + 12)
    if shadow:
        struct.pack_into("<I", part, header + 12, shadow + 32)
    for offset in range(header + 32, table_end, 32):
        dma, pal, tags_count = struct.unpack_from("<3I", part, offset + 16)
        struct.pack_into("<II", part, offset + 16, dma + 32, pal + 32)
        for tag in range(header + dma + 32, header + dma + 32 + 16 * tags_count, 16):
            word, address, vif1, vif2 = struct.unpack_from("<4I", part, tag)
            if word >> 28 == 3 and not (vif1 or vif2):
                struct.pack_into("<I", part, tag + 4, address + 32)
    dma = bytearray(original[header + old_dma:header + old_dma + 16 * tags])
    for packet in model.groups[weapon_group][1]:
        tag = packet.first - header - old_dma
        words, addr = struct.unpack_from("<II", dma, tag)
        start = len(part)
        part.extend(original[header + addr:header + addr + 16 * (words & 65535)])
        if half_atlas:
            uv = packet.nodes[:, :2].copy()
            uv[:, 1] = uv[:, 1] // 2 + 2048
            offset = start + packet.uv_offset - header - addr
            encoded = uv.astype("<i2").tobytes()
            part[offset:offset + len(encoded)] = encoded
        struct.pack_into("<I", dma, tag + 4, start - header)
    new_dma = len(part) - header
    part.extend(dma)
    new_pal = len(part) - header
    count, = struct.unpack_from("<I", original, header + old_pal)
    part.extend(original[header + old_pal:header + old_pal + 4 * (count + 1)])
    struct.pack_into("<I", part, table_end + 4, material)
    struct.pack_into("<II", part, table_end + 16, new_dma, new_pal)
    return part


def bind_solo_skin(look, body, model, layout, material):
    skin = fit.rig.Model(look.members[4])
    joints = dict(zip(JOINT_MAPS[layout], HOODED_JOINTS, strict=True))
    joints.update(zip(GRIP_MAPS[layout], HOODED_GRIP, strict=True))
    joints[0] = 0
    mapping, anchors = [], []
    for joint, parent in enumerate(skin.parents):
        mapping.append(joints.get(joint, mapping[parent] if parent >= 0 else 0))
        anchors.append(joint if joint in joints else anchors[parent] if parent >= 0 else 0)
    mapping, anchors = np.array(mapping), np.array(anchors)
    for texture, packets in skin.groups + skin.shadow:
        for packet in packets:
            target = mapping[packet.joints]
            bind = skin.rest[packet.joints].copy()
            displacement = model.rest[target, :3, 3] - skin.rest[anchors[packet.joints], :3, 3]
            bind[:, :3, 3] += displacement
            transform = np.linalg.solve(model.rest[target], bind)
            packet.local = np.einsum("bij,bj->bi", transform, packet.local)
            packet.palette = tuple(mapping[list(packet.palette)])
            if layout == "kh2" and texture == material:
                packet.nodes[:, 1] //= 2
    # Preserve the appearance's materials and shadow while using the fight rig's bones and collision.
    part = bytearray(skin.write())
    part.extend(bytes(-len(part) % 16))
    struct.pack_into("<H", part, 144 + 16, model.count)
    struct.pack_into("<I", part, 144 + 20, len(part) - 144)
    part.extend(model.bones)
    part = add_solo_weapon(part, model, material, layout == "kh2")
    rebound = fit.rig.Model(part)
    assert rebound.bones == model.bones
    assert rebound.groups[-1][0] == material
    result = fit.rig.Archive(body.write())
    result.members[4] = bytes(part)
    result.members[7] = look.members[7]
    return result


def write_solo_looks(assets, output, body, model):
    hooded = "AR_N_EX940_BTL.a.us"
    remastered = Path("remastered/obj")
    weapon = fit.Image.open(assets / remastered / "AR_N_EX940_BTL.mdlx/-2.dds").convert("RGBA")
    (output / "obj").mkdir(parents=True, exist_ok=True)
    for suffix in ("", "_KH2", "_DARK"):
        source = f"AR_RIKU{suffix}.mdlx"
        name = f"AR_SOLO_RIKU{suffix}"
        layout = "kh2" if suffix == "_KH2" else "player"
        look = fit.rig.Archive((assets / "obj" / source).read_bytes())
        slot = 3 if layout == "kh2" else 2
        textures = (DATA.parent / remastered / "P_EH000.mdlx"
                    if layout == "kh2" else assets / remastered / source)
        texture_output = output / remastered / f"{name}.mdlx"
        copytree(textures, texture_output, dirs_exist_ok=True)
        if layout == "kh2":
            texture_path = texture_output / "-5.dds"
            hair = fit.Image.open(texture_path).convert("RGBA")
            atlas = fit.Image.new("RGBA", (hair.width, hair.height * 2))
            atlas.paste(hair, (0, 0))
            atlas.paste(weapon.resize(hair.size, fit.Image.Resampling.LANCZOS), (0, hair.height))
        else:
            texture_path = texture_output / "-2.dds"
            atlas = weapon
        atlas.save(texture_path)
        rebound = bind_solo_skin(look, body, model, layout, slot)
        # Point the texture writer at just this GS slot and retain the other native images.
        native = bytearray(rebound.members[7])
        image_index, _, gs = struct.unpack_from("<3I", native, 16)
        struct.pack_into("<I", native, 16, image_index + slot)
        struct.pack_into("<I", native, 24, gs + 160 * slot)
        rebound.members[7] = look.members[7][:36] + fit.rig.texpack(native, [atlas])[36:]
        (output / "obj" / f"{name}.mdlx").write_bytes(rebound.write())
        copyfile(assets / "obj" / hooded, output / "obj" / f"{name}.a.us")
        copytree(assets / remastered / hooded, output / remastered / f"{name}.a.us", dirs_exist_ok=True)


def compact_watch_mesh(assets, body):
    fit.load_riku()
    look = fit.rig.Archive((assets / "obj/AR_RIKU.mdlx").read_bytes())
    look.members[4] = compact_skin(fit, "Riku", fit.rig.Model(look.members[4]))
    return bind_solo_skin(look, body, fit.rig.Model(body.members[4]), "player", 2).members[4]


def write_watch_looks(assets, output, body):
    remastered = Path("remastered/obj")
    hooded = "AR_N_EX940_BTL"
    ally = (assets / "obj/AG_N_EX940_BTL.mdlx").read_bytes()
    controller = next(row for row in members(ally) if row[0] == 3)
    # The full Riku mesh can exhaust native render buffers alongside Kairi's player mesh.
    compact = compact_watch_mesh(assets, body)
    for suffix in ("", "_KH2", "_HOODED", "_DARK"):
        name = f"AG_SOLO_RIKU{suffix}"
        source = hooded if suffix == "_HOODED" else f"AR_SOLO_RIKU{suffix}"
        source_root = assets if suffix == "_HOODED" else output
        mesh = body.write() if suffix == "_HOODED" else (output / "obj" / f"{source}.mdlx").read_bytes()
        rows = members(mesh)
        if suffix in ("", "_DARK"):
            rows = [(kind, key, compact if kind == 4 else data) for kind, key, data in rows]
        companion = archive([*rows, controller])
        assert members(companion)[:-1] == rows
        (output / "obj" / f"{name}.mdlx").write_bytes(companion)
        copyfile(source_root / "obj" / f"{source}.a.us", output / "obj" / f"{name}.a.us")
        for extension in ("mdlx", "a.us"):
            copytree(source_root / remastered / f"{source}.{extension}",
                     output / remastered / f"{name}.{extension}", dirs_exist_ok=True)


def build(assets, output, days_rom):
    source = assets / "obj/AR_N_EX940_BTL.mdlx"
    base = (assets / "obj/AR_N_EX940_BTL_PLY.mset").read_bytes()
    body = fit.rig.Archive(source.read_bytes())
    model = fit.rig.Model(body.members[4])
    clips = members(base)
    assert len(clips) == AIR_SLOT and model.count == 227
    clips.append((17, b"DUMM", b""))
    motion_poses = {}
    moves = [replace(move, donor=DAYS, slot=2, source_window=(22, 34, 44, 60))
             if days_rom and move.bank == 4 else move for move in MOVES]
    with TemporaryDirectory() as scratch:
        for bank in range(6, 11):
            slot = FIRST_SLOT + bank
            clip = fit.slot(base, slot)
            animation = fit.field(clip, 9)
            if struct.unpack_from("<I", animation, 144)[0] == 1:
                motion_poses[bank] = np.frombuffer(animation, "<f4", offset=240).reshape(
                    -1, model.count, 4, 4).transpose(0, 1, 3, 2)
            else:
                poses, _ = fit.bake(Path(scratch), f"riku-{bank}", source, clip)
                motion_poses[bank] = poses
        donors = {}
        for name in {move.donor for move in moves} - {DAYS}:
            donor_model = DATA / f"{name}.mdlx"
            donor = fit.rig.Model(fit.rig.Archive(donor_model.read_bytes()).members[4])
            track = donor_model.with_suffix(".mset").read_bytes()
            for slot in {move.slot for move in moves if move.donor == name}:
                poses, _ = fit.bake(Path(scratch), f"{name}-{slot}", donor_model, fit.slot(track, slot))
                donors[name, slot] = poses, donor
        if days_rom:
            donors[DAYS, 2] = sample_days_finisher(days_rom, Path(scratch))
    stance = motion_poses[9][min(12, len(motion_poses[9]) - 1)]
    legacy = (assets / "roster/N_EX940_BTL.bin").read_bytes()
    magic, _, *duration = struct.unpack_from("<4s12H", legacy)
    assert magic == b"AR01"
    duration.append(0)
    rows = []
    hit_groups = []
    # Native motion triggers index a pair of 32-bit collision masks.
    for group, move in enumerate(moves, start=8):
        assert 0 < move.contact[0] < move.contact[1] < move.duration
        dims = (0, -91, -move.reach, 0, move.radius, move.radius)
        hit_groups.append((group, dims))
        motion_poses[move.bank] = donor_motion(move, *donors[move.donor, move.slot], model, stance)
        event = contact_trigger(move, group)
        animation = raw(motion_poses[move.bank])
        duration[move.bank], = struct.unpack_from("<I", animation, 176)
        assert duration[move.bank] == move.duration
        clip = archive([(9, move.tag, animation), (16, b"trig", event)])
        clips[FIRST_SLOT + move.bank] = (17, move.tag, bytes(clip))
        rows.append((move.bank, *move.contact, move.attack_id, move.damage, 0x4000, 3, *dims))
    add_contacts(body, hit_groups)
    assert len(duration) == len(clips[FIRST_SLOT:]) and all(duration)
    profile = struct.pack("<4sH12H", b"RK02", len(rows), *duration)
    profile += b"".join(struct.pack("<13h", *row) for row in rows)
    output.mkdir(parents=True, exist_ok=True)
    (output / "riku-shared.mdlx").write_bytes(body.write())
    write_track(output / "riku-shared.mset", base, clips[FIRST_SLOT:])
    (output / "riku-shared.bin").write_bytes(profile)
    write_solo_looks(assets, output, body, model)
    write_watch_looks(assets, output, body)
    print(f"{len(MOVES)} Arena moves and twelve action banks")
    names = [("AR_RIKU", "player", "P_EX100"), ("AR_RIKU_DARK", "player", "P_EX100"),
             ("AR_RIKU_KH2", "kh2", "P_EH000"), ("MP_RIKU_RTN", "guest", "N_PO010_RTN"),
             ("MP_RIKU_DARK_RTN", "guest", "N_PO010_RTN"), ("MP_RIKU_KH2_RTN", "guest", "N_PO010_RTN")]
    legacy_groups = (1, 4, 5, 7, 28, 29, 30)
    legacy_contacts = [(group, dims) for group, (_, dims) in zip(legacy_groups, hit_groups, strict=True)]
    legacy_triggers = {move.bank: contact_trigger(move, group) for move, group in zip(moves, legacy_groups, strict=True)}
    empty_trigger = bytes(triggers([], []))
    bindings = {}
    for name, layout, template in names:
        look = fit.rig.Archive((assets / "obj" / f"{name}.mdlx").read_bytes())
        mesh = fit.rig.Model(look.members[4])
        add_contacts(look, legacy_contacts)
        (output / f"{name}_KIT.mdlx").write_bytes(look.write())
        if layout in bindings:
            assert bindings[layout] == mesh.bones, f"{name} changed its rig"
            continue
        bindings[layout] = mesh.bones
        fitted = []
        for bank in range(len(duration)):
            _, tag, _ = clips[FIRST_SLOT + bank]
            poses = fit_to_rig(motion_poses[bank], model, mesh, layout)
            animation = bytearray(raw(poses))
            if bank >= 9 and bank <= 10:
                struct.pack_into("<f", animation, 236, 0.)
            event = legacy_triggers.get(bank, empty_trigger)
            fitted.append((17, tag, bytes(archive([(9, tag, bytes(animation)), (16, b"trig", event)]))))
        write_track(output / f"riku-{layout}.mset", (DATA / f"{template}.mset").read_bytes(), fitted)

    ally = fit.rig.Archive((assets / "obj/AG_N_EX940_BTL.mdlx").read_bytes())
    assert fit.rig.Model(ally.members[4]).bones == model.bones
    add_contacts(ally, hit_groups)
    (output / "AG_N_EX940_BTL_KIT.mdlx").write_bytes(ally.write())

    textures = fit.images(assets / "remastered/obj/AR_N_EX940_BTL.mdlx")
    if textures:
        from rig_preview import textured_parts
        sheet = fit.Image.new("RGB", (180 * len(MOVES), 240), "#18212b")
        for index, move in enumerate(moves):
            pose = motion_poses[move.bank][sum(move.contact) // 4]
            shot = fit.render(textured_parts(model, pose, textures), yaw=.65, wh=(176, 207))
            fit.card(sheet, (index * 180, 0), move.label, shot)
        sheet.save(output / "riku-shared-poses.png")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, epilog=(
        "Install the generated .mdlx, .mset and .bin files from the output root in rmc/riku-kit. "
        "Copy the generated obj and remastered directories into the same rmc overlay."))
    parser.add_argument("output", type=Path)
    parser.add_argument("--assets", type=Path, default=ROOT / "docs/rmc")
    parser.add_argument("--days-rom", type=Path, help="Use the local 358/2 Days finisher for the sweep")
    args = parser.parse_args()
    build(args.assets, args.output, args.days_rom)
