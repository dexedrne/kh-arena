"""Bake lighter Arena companion meshes with the existing fit, skin and materials."""
from pathlib import Path
import sys
from tempfile import TemporaryDirectory

from compact_arena_mesh import compact_skin


def bake(output):
    root = Path(__file__).resolve().parents[1]
    sys.path.insert(0, str(root.parent / "rmc-arena-model-review/tools"))
    import fit
    sys.path.insert(0, str(root.parent / "rmc-holo-partner/tools"))
    import build_data as companion

    assets = root / "docs/rmc/obj"
    rig = fit.rig
    output.mkdir(parents=True, exist_ok=True)
    for fighter, aliases in (("Kairi", ("MP_KAIRI_RTN",)), ("Riku", ("MP_RIKU_RTN", "MP_RIKU_DARK_RTN"))):
        if fighter == "Riku":
            fit.load_riku()
        player = assets / "AR_RIKU.mdlx" if fighter == "Riku" else root / "docs/looks/kairi/obj/P_EX100.mdlx"
        original = rig.Archive(player.read_bytes())
        model = rig.Model(original.members[4])
        body = compact_skin(fit, fighter, model)
        with TemporaryDirectory(prefix="arena-player-fit-") as temp:
            companion.RETAIL = Path(temp) / "body.mdlx"
            original.members[4] = body
            companion.RETAIL.write_bytes(original.write())
            body, _ = companion.roxas_model(rig.Archive((assets / "N_PO010_RTN.mdlx").read_bytes()))
        for alias in aliases:
            archive = rig.Archive((assets / f"{alias}.mdlx").read_bytes())
            before = len(archive.members[4])
            assert rig.Model(body).bones == rig.Model(archive.members[4]).bones
            archive.members[4] = body
            (output / f"{alias}.mdlx").write_bytes(archive.write())
            print(f"{alias} mesh {before:,} to {len(body):,} bytes", flush=True)


if __name__ == "__main__":
    bake(Path(sys.argv[1]))
