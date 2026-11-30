"""Replay the two solo Arena picks with the same stick and face inputs."""
import math
import os
from pathlib import Path
import re
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
work = root.parent
fighter = sys.argv[1]
assert fighter in ("Riku","Kairi")
out=root/"proof"/sys.argv[2]
out.mkdir()
fl=root/"fl"
docs=out/"home/Documents"
docs.mkdir(parents=True)
for name in ("looks","rmc","logos"):
    (docs/name).symlink_to(root/"docs"/name)
(out/"tmp").mkdir()
boss="--boss" in sys.argv and "--critical" not in sys.argv
capture_counter=boss and fighter=="Riku" and "--render" in sys.argv
combo_air="--combo-air" in sys.argv
combo_guard="--combo-guard" in sys.argv
combo_close_dash="--combo-close-dash" in sys.argv
combo_dash="--combo-dash" in sys.argv or combo_close_dash
combo_retry="--combo-retry" in sys.argv
mp_reset="--mp-reset" in sys.argv
source=Path("/home/alex/work/rmc-riku-imagegen-hud/proof")/("gauge-damage.route" if boss else "gauge-live/route")
route=source.read_text().split("@goto object")[0]
if boss and "--render" in sys.argv:
    options=route.index("@wait field")
    press=lambda key:f"+1 +3 {key}\n@wait frames 9\n"
    start=press("DPAD_DOWN")*3+press("B")
    assert route[:options].endswith(start)
    route=route[:options-len(start)]+press("DPAD_DOWN")*2+press("B")*2+press("DPAD_DOWN")+press("B")+route[options:]
if fighter=="Kairi":
    key="+1 +3 DPAD_LEFT\n@wait frames 9\n"
    route=route.replace(key,key*2)
activate="+1 +3 LB+X\n@wait frames 6\n"
if capture_counter:
    activate="+1 +2 LB+X\n+4 +7 X\n@wait frames 7\n"
if not boss:
    route+=activate+"@goto object HM_ROX_RTN radius 65 stall 240 timeout 600\n"
elif fighter=="Kairi":
    route+="@goto object B_EX110 radius 105 stall 300 timeout 900\n@wait hp-at-most 36 timeout 700\n"+activate
    route+="@goto object B_EX110 radius 95 stall 170 timeout 350\n"
else:
    route+="@goto object B_EX110 radius 80 stall 300 timeout 900\n"+activate
    if capture_counter:
        route+="@wait frames 15\n"
    else:
        route+="@press X+B until frames 220 every 16 hold 5 timeout 310\n"
if not capture_counter:
    route+="@press B until frames 130 every 17 hold 4 timeout 280\n@wait frames 20\n"
if "--critical" in sys.argv:
    route=(work/"rmc-riku-imagegen-hud/proof/gauge-critical-settle.route").read_text()
    setup,field=route.split("@wait field",1)
    up="+1 +3 DPAD_UP\n@wait frames 9\n"
    confirm="+1 +3 B\n@wait frames 9\n"
    assert setup.endswith(up+confirm+up+confirm)
    route=setup[:-len(up+confirm+up+confirm)]+up*2+confirm+up+confirm+"@wait field"+field
    if fighter=="Kairi":
        key="+1 +3 DPAD_LEFT\n@wait frames 9\n"
        route=route.replace(key,key*2)
if combo_air or combo_guard or combo_dash or combo_retry or mp_reset or "--combo-dummy" in sys.argv:
    setup=route.split("@wait field")[0]
    press=lambda key:f"+1 +3 {key}\n@wait frames 9\n"
    start=press("DPAD_DOWN")*3+press("B")
    assert setup.endswith(start)
    route=setup[:-len(start)]+press("B")*(6 if combo_guard else 4)+start
    if combo_dash and not combo_close_dash:
        route=route[:-len(start)]+press("DPAD_DOWN")*2+press("B")+press("DPAD_DOWN")+press("B")
    route+="@wait field timeout 4500\n@expect world 2\n@expect area 4\n@wait frames 30\n"
    approach="@goto object HM_ROX_RTN radius 85 stall 240 timeout 600\n"
    if mp_reset:
        magic='@select command-row 1\n'+press('B')+'@wait command-depth 2 timeout 150\n'
        fire=magic+'@select command-id 119\n'+press('B')+'@wait mp-below-max timeout 180\n'
        cure=magic+'@select command-id 52\n'+press('B')+'@wait command-depth 3 timeout 150\n'+press('B')
        full_mp='@expect not mp-below-max\n@wait frames 40\n@expect not mp-below-max\n'
        route+=fire+press('RSTICK')+full_mp
        route+=cure+'@wait mp-at-most 0 timeout 180\n@wait frames 12\n'+press('LB+RSTICK')+full_mp
        route+=fire+'@wait frames 12\n'
    elif combo_retry:
        opener="@press B until hits 1 every 14 hold 4 timeout 110\n"
        route+=approach+opener+"@wait frames 60\n"+approach+opener+"@wait frames 70\n"
    elif combo_dash:
        route+=press("LT+B")+"@wait frames 5\n"+press("RSTICK")+"@wait frames 4\n"+press("LT+B")
        route+="@wait frames 16\n@goto object HM_ROX_RTN radius 120 stall 2 timeout 3\n"
        route+="@press B until hits 1 every 14 hold 4 timeout 110\n@wait frames 100\n"
    elif combo_guard:
        string="@press B until frames 92 every 14 hold 4 timeout 130\n"
        attempt=press("RSTICK")+"@wait frames 37\n"+approach+string
        attempt+="@wait frames 170\n"+approach+string
        route+=attempt*2
    elif combo_air:
        if fighter=="Kairi":
            route+=approach.replace("radius 85","radius 98")+"+1 +1 A\n@wait frames 3\n"
            route+="@press B until frames 100 every 10 hold 3 timeout 125\n@wait frames 150\n"
        for jump,attack in ((1,3),(5,3),(1,10)):
            route+=f"+1 +1 LB+RSTICK\n@wait frames {jump}\n+1 +1 A\n@wait frames {attack}\n"
            route+="@press B until frames 90 every 9 hold 3 timeout 125\n@wait frames 155\n"
        route+=press("RSTICK")+"@wait frames 25\n@goto object HM_ROX_RTN radius 180 stall 2 timeout 3\n"
    else:
        reset_delay=10 if "--render" in sys.argv else 16
        route+=f"+1 +3 A\n@wait frames {reset_delay}\n"+press("RSTICK")+"@wait frames 40\n"
        route+="@goto object HM_ROX_RTN radius 180 stall 2 timeout 3\n"
        string="@press B until frames 90 every 14 hold 4 timeout 130\n"
        route+=(approach+string)*4+"@wait frames 170\n"+approach
        route+="@press B until hits 1 every 14 hold 4 timeout 170\n"
        route+=press("RSTICK")+"@wait frames 25\n"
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
               KHNMC_SCREEN=os.environ.get("KHNMC_SCREEN","800x600"),
               KHNMC_GFX_DUMP_FROM=os.environ.get("KHNMC_GFX_DUMP_FROM","705"),
               KHNMC_GFX_DUMP_TO=os.environ.get("KHNMC_GFX_DUMP_TO","1300"), KHNMC_GFX_DUMP_EVERY="5")
with (out/"run.log").open("w") as log:
    subprocess.run([fl/"khnmc-iospaths"], cwd=fl, env=env, stdout=log, stderr=subprocess.STDOUT,
                   check=True, timeout=timeout)
log=(out/"run.log").read_text()
assert f"practice player={fighter} cpu=" in log and "steps done" in log
if mp_reset:
    assert log.count("practice reset positions player=1 cpu=1")==2
    assert log.count("combo dummy air reset frame=")==1
    assert log.count("cheat MP delta=-12 protected=0")==2
    before, ground_reset, air_reset=log.split("practice reset positions player=1 cpu=1")
    idle_after_fire=ground_reset.split("`@select command-row 1`",1)[0]
    assert "arena damage target=1" in before and "arena damage target=1" in air_reset
    assert "arena damage target=1" not in idle_after_fire, "Fire carried damage into the next attempt after Ground Reset"
    print(f"{fighter} reset MP, cleared the old Fire hits, and landed a fresh cast after Air Reset.")
    sys.exit(0)
if combo_dash:
    opening,retry=log.split("practice reset positions player=1 cpu=1")
    gap_min,gap_max=(145,155) if combo_close_dash else (500,540)
    opponent=re.search(r"^arena starts: .* opponent (-?[\d.]+) -?[\d.]+ (-?[\d.]+)$",opening,re.MULTILINE)
    target=tuple(map(float,opponent.groups()))
    for part in (opening,retry):
        start=re.search(r"^arena light dash side=0 frame=(\d+) distance=([\d.]+)$",part,re.MULTILINE)
        assert start and gap_min<=float(start[2])<=gap_max
        settled=[math.dist((float(x),float(z)),target)
                 for frame,x,z in re.findall(r"^kh: route probe game-frame=(\d+) .*? pos=(-?[\d.]+),-?[\d.]+,(-?[\d.]+)",part,re.MULTILINE)
                 if int(start[1])<int(frame)<=int(start[1])+20]
        assert settled and 108<=min(settled)<=112, settled
    assert "arena damage target=1" not in opening and "arena damage target=1" in retry
    assert "combo dummy ended" in retry
    print(f"{fighter} reset at dash range, closed in with Light Dash and landed a combo opener.")
    sys.exit(0)
if combo_guard:
    assert "level=6 infinite=0 hp=40,40" in log and "arena round 1 finished" not in log
    attempts=log.split("practice reset positions player=1 cpu=1")[1:]
    assert len(attempts)==2
    minimum=1 if "--render" in sys.argv else 2
    best=(0,0)
    for attempt in attempts:
        combo,marker,after=attempt.partition("combo dummy ended hits=")
        assert marker and int(after.split()[0])>=minimum, attempt[-500:]
        assert combo.count("arena damage target=1")>=minimum
        hits,damage=map(int,re.match(r"(\d+) damage=(\d+)",after).groups())
        records=[(int(d),int(h)) for h,d in re.findall(r"^combo dummy best hits=(\d+) damage=(\d+)",attempt,re.MULTILINE)]
        assert records==([(damage,hits)] if (damage,hits)>best else []), (best,hits,damage,records)
        best=max(best,(damage,hits))
        closed=int(re.match(r"\d+ damage=\d+ frame=(\d+)",after)[1])
        last_hit=int(re.findall(r"^combo dummy move=.* frame=(\d+)",combo,re.MULTILINE)[-1])
        assert re.findall(r"^combo dummy HUD ready after=(\d+)f$",after,re.MULTILINE)==[str(closed-last_hit)]
        blocks=list(re.finditer(r"^combo dummy gap blocked hp=(\d+) frame=(\d+) gap=(\d+)$",after,re.MULTILINE))
        assert len(blocks)==1, blocks
        hp,frame,gap=map(int,blocks[0].groups())
        assert gap==frame-closed, (gap,frame,closed)
        hp_after_hit=re.findall(r"^arena damage target=1 amount=\d+ remaining=(\d+)$",combo,re.MULTILINE)[-1]
        refilled_before_block="combo dummy recovered hp=40" in after[:blocks[0].start()]
        assert hp==(40 if refilled_before_block else int(hp_after_hit)), (hp,refilled_before_block,hp_after_hit)
        assert "combo dummy recovered hp=40" in after
        assert "arena damage target=1" not in after
    print(f"{fighter} measured both blocked gaps and kept a session best of {best[0]} damage.")
    sys.exit(0)
if combo_air:
    attempts=log.split("combo dummy air reset frame=")
    assert len(attempts)==4 and log.count("practice reset positions player=1 cpu=1")==4
    if fighter=="Kairi" and "--render" not in sys.argv:
        hit=int(re.search(r"combo dummy move=728 .*frame=(\d+) air=1,0",attempts[0])[1])
        end=int(re.search(r"combo dummy ended .*frame=(\d+)",attempts[0])[1])
        assert 0<end-hit<100, (hit,end)
    linked=[]
    for attempt in attempts[1:]:
        active,_,ended=attempt.partition("combo dummy ended")
        contacts=[int(frame) for frame,y,target_y in re.findall(
            r"combo dummy move=\d+ .*frame=(\d+) air=1,1 y=(-?[\d.]+),(-?[\d.]+)",active)
                  if float(y)<-45 and float(target_y)<-45]
        if contacts and ended:
            hits,finish,air=map(int,re.match(r" hits=(\d+) damage=\d+ frame=(\d+) air=(\d+)",ended).groups())
            assert hits>=len(contacts) and 0<finish-contacts[-1]<150 and not air
            linked.append(len(contacts))
    minimum=1 if "--render" in sys.argv else 2
    assert max(linked,default=0)>=minimum, "Air hits did not stay in one combo through the dummy's landing"
    print(f"{fighter} landed {max(linked)} airborne hit(s) and kept the combo through the dummy's landing")
    sys.exit(0)
if "--critical" in sys.argv:
    assert re.search(r"arena damage target=0 amount=[1-9][0-9]* remaining=[1-4]\b",log)
    print(f"{fighter} completed the Critical HP route")
    sys.exit(0)
if combo_retry:
    assert "level=4 infinite=0 hp=40,40" in log
    first,end,second=log.partition("combo dummy ended hits=1")
    assert end
    contacts=r"^arena damage target=1 amount=(\d+) remaining=(\d+)$"
    opening=re.findall(contacts,first,re.MULTILINE)
    retry=re.findall(contacts,second,re.MULTILINE)
    assert len(opening)==len(retry)==1, (opening,retry)
    frames=[int(n) for n in re.findall(r"^combo dummy move=.* frame=(\d+)",log,re.MULTILINE)]
    assert len(frames)==2 and 0<frames[1]-frames[0]<150, frames
    end_frames=[int(n) for n in re.findall(r"^combo dummy ended hits=1 damage=\d+ frame=(\d+)",log,re.MULTILINE)]
    ready_times=[int(n) for n in re.findall(r"^combo dummy HUD ready after=(\d+)f$",log,re.MULTILINE)]
    assert len(end_frames)==2 and ready_times==[end-hit for end,hit in zip(end_frames,frames)], (end_frames,frames,ready_times)
    recovery=re.search(r"^combo dummy recovered hp=40 hits=1 damage=\d+ frame=(\d+)$",second,re.MULTILINE)
    assert recovery and frames[0]<int(recovery[1])<frames[1], "Dummy did not heal before the retry"
    damage,remaining=map(int,retry[0])
    assert remaining==max(1,40-damage), (damage,remaining)
    print(f"{fighter} started a new string at full dummy HP without waiting for the idle timeout.")
    sys.exit(0)
if "--combo-dummy" in sys.argv:
    assert "level=4 infinite=0 hp=40,40" in log and "practice reset positions player=1 cpu=1" in log
    assert "arena round 1 finished" not in log
    before,after=log.split("practice reset positions player=1 cpu=1",1)
    y_probe=r"^kh: route probe game-frame=\d+ .*? pos=-?[\d.]+,(-?[\d.]+),"
    assert float(re.findall(y_probe,before,re.MULTILINE)[-1])<-60, "Reset must start in midair"
    assert abs(float(re.search(y_probe,after,re.MULTILINE)[1]))<20, "Reset left the player airborne"
    fighting,settled=after.rsplit("practice reset positions player=1 cpu=1",1)
    assert fighting.rfind("arena damage target=1")>max(0,fighting.rfind("combo dummy ended")), "Reset must interrupt a live combo"
    assert "arena damage target=1" not in settled
    last_damage=re.findall(r"^arena damage target=1 amount=(\d+) remaining=",fighting,re.MULTILINE)[-1]
    assert f"combo dummy HUD last hits=1 damage={last_damage} style=20" in settled, "Reset lost the last attempt"
    strings=log.split("combo dummy recovered")
    assert re.search(r"^arena damage target=1 amount=\d+ remaining=1$",log,re.MULTILINE), "No string reached the dummy's HP floor"
    assert any(re.search(r"^ hp=40 hits=[1-9]\d* damage=",part) and "arena damage target=1" in part
               for part in strings[1:])
    combos=re.split(r"^combo dummy ended hits=(\d+) damage=(\d+) frame=(\d+) air=\d+\n",log,flags=re.MULTILINE)
    assert len(combos)>1, "The HUD never finished a combo"
    recovered_early=False
    for part,hits,damage,finish in zip(combos[::4],combos[1::4],combos[2::4],combos[3::4]):
        part=part.rsplit("practice reset positions",1)[-1]
        dealt=[int(hit) for hit in re.findall(r"^arena damage target=1 amount=(\d+)",part,re.MULTILINE)]
        assert (int(hits),int(damage))==(len(dealt),sum(dealt)), (hits,damage,dealt)
        last_hit=int(re.findall(r"^combo dummy move=.* frame=(\d+)",part,re.MULTILINE)[-1])
        recovered_early |= 0<int(finish)-last_hit<150
    assert recovered_early, "No combo finished before the heal timer"
    repeated=False
    scores=[]
    for part in re.split(r"^combo dummy ended .*\n|^practice reset positions .*\n",log,flags=re.MULTILINE):
        moves=set()
        for move, style in re.findall(r"combo dummy move=([1-9]\d*) style=(\d+)",part):
            repeated |= move in moves and len(moves)<5
            moves.add(move)
            scores.append(int(style))
            assert int(style)==min(len(moves),5)*20
    assert scores
    if "--render" not in sys.argv:
        assert max(scores)>=40
        if fighter=="Kairi":
            assert repeated
    print(f"{fighter} recorded separate strings up to Style {max(scores)} and reset mid-jump and mid-combo with R3")
    sys.exit(0)
assert "arena drive " not in log
assert re.search(r"^arena evade side=0 frame=\d+",log,re.MULTILINE)
if not capture_counter:
    assert re.search(r"^arena damage target=1 amount=[1-9]\d*",log,re.MULTILINE)
print(f"{fighter} evaded and finished the Arena route")
