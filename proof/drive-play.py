"""Verify Arena fighters can evade with Drive disabled."""
import os
from pathlib import Path
import re
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
work = root.parent
fighter = sys.argv[1]
assert fighter in ("Riku","Kairi","KH2 Riku","Hooded Riku")
out=root/"proof"/sys.argv[2]
out.mkdir()
fl=root/"fl"
docs=out/"home/Documents"
docs.mkdir(parents=True)
for name in ("looks","rmc","logos"):
    (docs/name).symlink_to(root/"docs"/name)
(out/"tmp").mkdir()
boss="--boss" in sys.argv
capture_counter=boss and fighter=="Riku" and "--render" in sys.argv
source=Path("/home/alex/work/rmc-riku-imagegen-hud/proof")/("gauge-damage.route" if boss else "gauge-live/route")
route=source.read_text().split("@goto object")[0]
press=lambda key:f"+1 +3 {key}\n@wait frames 9\n"
if boss and "--render" in sys.argv:
    options=route.index("@wait field")
    start=press("DPAD_DOWN")*3+press("B")
    assert route[:options].endswith(start)
    route=route[:options-len(start)]+press("DPAD_DOWN")*2+press("B")*2+press("DPAD_DOWN")+press("B")+route[options:]
left={"Riku":1,"Kairi":2,"KH2 Riku":3,"Hooded Riku":4}[fighter]
route=route.replace(press("DPAD_LEFT"),press("DPAD_LEFT")*left)
hooded=fighter=="Hooded Riku"
wall_evade=fighter=="Kairi" and not boss
if wall_evade:
    route+="@goto -800 -1249 radius 18 stall 100 timeout 280\n@wait frames 20\n+1 +2 X\n@wait frames 30\n"
activate="+1 +3 LB+X\n@wait frames 35\n"
if capture_counter:
    activate="+1 +2 LB+X\n+4 +7 X\n@wait frames 7\n"
if hooded:
    route+="@expect not command-has 4\n"
    route+=press("LB")+"@wait frames 15\n"+press("LB 32767 0")+"@wait frames 25\n"
    opponent="B_EX110" if boss else "HM_ROX_RTN"
    route+=f"@goto object {opponent} radius 90 stall 240 timeout 600\n"
    route+="@press B until frames 270 every 14 hold 4 timeout 390\n"
else:
    route+="@expect command-has 2\n@expect not command-has 4\n@select command-id 4\n+1 +3 B\n@wait frames 10\n"
    route+="@expect command-depth 1\n@select command-id 1\n"
if not boss and not hooded:
    route+=activate+"@goto object HM_ROX_RTN radius 65 stall 240 timeout 600\n"
elif boss and fighter=="Kairi":
    route+="@goto object B_EX110 radius 105 stall 300 timeout 900\n@wait hp-at-most 36 timeout 700\n"+activate
    route+="@goto object B_EX110 radius 95 stall 170 timeout 350\n"
elif boss and not hooded:
    route+="@goto object B_EX110 radius 80 stall 300 timeout 900\n"+activate
    if capture_counter:
        route+="@wait frames 15\n"
    else:
        route+="@press X+B until frames 220 every 16 hold 5 timeout 310\n"
if not capture_counter and not hooded:
    route+="@press B until frames 130 every 17 hold 4 timeout 280\n@wait frames 20\n"
(out/"route").write_text(route)
env = dict(os.environ, KH_APP_HOME=str(out/"home"), KH_TMPDIR=str(out/"tmp"),
    KH_EXE=str(fl/"pc/kh2fm.exe"), KHNMC_DATA=str(fl/"data-full"),
    KHNMC_PKGDIR=str(work/"khnmc-host-assets/pc-out"), KHNMC_TEST_CHEAT_LOG="1",
    KHNMC_HD_MODLIST=str(work/"rmc-title/proof/current/modlist.txt"), KHNMC_HD_PACKAGES="none",
    KHNMC_ROUTE_END="exit", KHNMC_INPUT_SCRIPT=str(out/"route"), KHNMC_ROUTE_TRACE="2",
    KHNMC_GFX="null", KHNMC_CLOCK="frames", KHNMC_FRAME_MS="2", KHNMC_CLOCK_PACE="free",
    KH_RUN_SECONDS="100", LD_LIBRARY_PATH="/tmp/rmc-step2/lib", TMPDIR=str(work/"tmpdir"))
timeout=115
if "--render" in sys.argv:
    (out/"frames").mkdir()
    timeout=260
    env.update(KHNMC_GFX="vkd3dw", KHNMC_GFX_DRIVER="lavapipe", LP_NUM_THREADS="3",
               KH_RUN_SECONDS="245", KHNMC_GFX_DUMP=str(out/"frames"),
               KHNMC_SCREEN="800x600", KHNMC_GFX_DUMP_FROM="495" if hooded or fighter=="KH2 Riku" else "610",
               KHNMC_GFX_DUMP_TO="1750", KHNMC_GFX_DUMP_EVERY="5")
with (out/"run.log").open("w") as log:
    subprocess.run([fl/"khnmc-iospaths"], cwd=fl, env=env, stdout=log, stderr=subprocess.STDOUT,
                   check=True, timeout=timeout)
log=(out/"run.log").read_text()
assert f"practice player={fighter} cpu=" in log and "steps done" in log
assert "arena drive " not in log, "The retired L1 + Evade stance activated"
if hooded:
    assert "obj/AR_N_EX940_BTL_PLY.mset" in log
    for bank in (0,1,2,6,7,10):
        assert re.search(rf"^roster motion bank={bank} .*slot={1024+bank} ",log,re.MULTILINE), bank
    samples=[(int(age),float(phase)) for age,phase in re.findall(
        r"^hooded riku run frame=\d+ age=(\d+) phase=([\d.]+)",log,re.MULTILINE)]
    assert any(age2>age1 and phase1>phase2+12 for (age1,phase1),(age2,phase2) in zip(samples,samples[1:])), samples
    assert "roster hit fighter=N_EX940_BTL side=0" in log
    assert re.search(r"^arena damage target=1 amount=[1-9]\d*",log,re.MULTILINE)
    if boss:
        assert re.search(r"^arena damage target=0 amount=[1-9]\d*",log,re.MULTILINE)
    print("Hooded Riku looped his run, played Guard and Evade, and landed boss-kit damage in Practice")
    sys.exit(0)
evades=re.findall(r"^arena evade side=0 frame=(\d+)",log,re.MULTILINE)
assert len(evades)>=1+wall_evade
if fighter=="KH2 Riku":
    assert "/AR_RIKU_KH2.mdlx" in log and "Arena KH2 Riku motions " in log
if wall_evade:
    start=int(evades[0])
    samples=re.findall(r"route probe game-frame=(\d+) world=02 area=04 .*? pos=(-?[\d.]+),[-\d.]+,(-?[\d.]+)",log)
    during=[(float(x),float(z)) for frame,x,z in samples if start<=int(frame)<start+24]
    assert during and min(x for x,_ in during)<-860 and min(z for _,z in during)>=-1265, during
    print("Kairi slid along the Sandlot wall during Evade")
if not capture_counter:
    assert re.search(r"^arena damage target=1 amount=[1-9]\d*",log,re.MULTILINE)
print(f"{fighter} used a regular evade with the Arena Drive stance disabled")
