"""Replay the native Arena practice, sparring and CPU match entry points."""
import math
import os
from pathlib import Path
import re
import subprocess
import sys

root=Path(__file__).resolve().parents[1]
work=root.parent
out=root/"proof"/sys.argv[1]
docs=out/"home/Documents"
docs.mkdir(parents=True)
for name in ("looks","rmc","logos"):
    (docs/name).symlink_to(root/"docs"/name)
(out/"tmp").mkdir()
fl=root/"fl"
source=(work/"rmc-riku-imagegen-hud/proof/gauge-damage.route").read_text()
press=lambda key:f"+1 +3 {key}\n@wait frames 9\n"
entry=source.split(press("B")*2+press("DPAD_LEFT"))[0]
watch="--watch" in sys.argv
watch_counter=watch and "--cpu-counter" in sys.argv
hooded_interrupt=watch and "--hooded-interrupt" in sys.argv
watch_kairi=next((arg.split("=",1)[1] for arg in sys.argv if arg.startswith("--watch-kairi=")),None)
watch_pair=next((arg.split("=",1)[1].split("/") for arg in sys.argv if arg.startswith("--watch-pair=")),None)
if (watch_counter or hooded_interrupt) and watch_pair is None:
    watch_pair=["Hooded Riku","KH2 Riku"]
assert not hooded_interrupt or (watch_pair==["Hooded Riku","KH2 Riku"] and not watch_kairi)
watch_picks=("Roxas","Xion","Axel","Kairi","Riku","KH2 Riku","Hooded Riku","Dark Riku")
assert watch_pair is None or (watch and not watch_kairi and len(watch_pair)==2 and all(p in watch_picks for p in watch_pair))
venues={
    "struggle":(1,2,5,"Struggle Sandlot"),
    "coliseum":(2,6,0,"Coliseum"),
    "station":(3,2,8,"Station Plaza"),
    "bailey":(4,4,8,"Bailey"),
    "courtyard":(5,5,6,"Beast's Castle Courtyard"),
}
venue=next((name for name in venues if watch and f"--{name}" in sys.argv),None)
map_steps,world,area,venue_name=venues[venue] if venue else (0,2,4,"Sandlot")
cleared_map=venue in ("bailey","courtyard")
assert watch_kairi is None or (watch_kairi in ("host","guest") and venue)
watch_input=watch and "--spectator-input" in sys.argv
watch_camera=watch and "--spectator-camera" in sys.argv
watch_master="--watch-master" in sys.argv
watch_expert="--watch-expert" in sys.argv
rule_directions="--rule-directions" in sys.argv
assert not (watch_master and watch_expert)
watch_difficulty=2 if watch_master else int(watch_expert)
watch_tiers=("Hard","Expert","Master")
watch_label=watch_tiers[watch_difficulty]
second_ai=next((arg.removeprefix("--fighter2-ai=") for arg in sys.argv if arg.startswith("--fighter2-ai=")),None)
assert second_ai is None or (watch and second_ai in watch_tiers)
second_ai_steps=watch_tiers.index(second_ai)+1 if second_ai else 0
second_watch_label=second_ai or watch_label
mixed_watch_ai=second_watch_label!=watch_label
render="--render" in sys.argv
watch_rounds=next((int(arg.split("=",1)[1]) for arg in sys.argv if arg.startswith("--watch-rounds=")),1)
watch_hp=next((int(arg.split("=",1)[1]) for arg in sys.argv if arg.startswith("--watch-hp=")),120)
watch_set=watch_rounds>1
watch_auto="--watch-auto-advance" in sys.argv
assert 1<=watch_rounds<=3 and (not watch_set or (watch and not render and not venue and not watch_pair and not watch_input))
assert watch_hp in (40,80,120) and (watch or (watch_hp==120 and not watch_difficulty))
assert not watch_auto or (watch and watch_set)
master_spar="--master-spar" in sys.argv
expert_spar="--expert-spar" in sys.argv
pvp_spar=master_spar or expert_spar or "--pvp-spar" in sys.argv
spell_reset="--spell-reset" in sys.argv
spell_rematch="--spell-rematch" in sys.argv
spell_pause="--spell-pause" in sys.argv
round_end_item="--round-end-item" in sys.argv
hard_reset="--hard-reset" in sys.argv
hard_cpu_hit="--hard-cpu-hit" in sys.argv
hard_jump_response="--jump-response" in sys.argv
hard_practice=hard_reset or hard_cpu_hit
round_clock="--round-clock" in sys.argv
untimed="--untimed" in sys.argv
leave_pause="--leave-pause" in sys.argv
native_tech_taps="--native-tech-taps" in sys.argv
practice_cpu=next((arg.removeprefix("--practice-cpu=") for arg in sys.argv if arg.startswith("--practice-cpu=")),None)
combo_guard="--combo-guard-cpu" in sys.argv
combo_reversal="--combo-reversal-cpu" in sys.argv
combo_mixed="--combo-mixed-cpu" in sys.argv
combo_timed_guard="--recovery-guard-cpu" in sys.argv
combo_level=11 if combo_timed_guard else 8 if combo_mixed else 7 if combo_reversal else 6 if combo_guard else 4
combo_cpu=practice_cpu and ("--combo-cpu" in sys.argv or combo_level!=4)
practice_hp=next((int(arg.split("=",1)[1]) for arg in sys.argv if arg.startswith("--practice-hp=")),None)
practice_critical="--practice-critical" in sys.argv
practice_health=practice_hp is not None or practice_critical
hooded_counter_spar=practice_cpu=="Hooded Riku" and (master_spar or expert_spar)
assert not (master_spar and expert_spar)
assert not (master_spar or expert_spar) or (not watch and (practice_health or hooded_counter_spar) and not combo_cpu)
combo_taps="--combo-taps" in sys.argv
reset_held_attack="--reset-held-attack" in sys.argv
combo_anchor="--combo-anchor" in sys.argv
combo_swap="--combo-swap" in sys.argv
item_reset="--item-reset" in sys.argv
item_pause="--item-pause" in sys.argv
combo_dash_tap="--combo-dash-tap" in sys.argv
combo_hooded_air="--combo-hooded-air" in sys.argv
saved_facing="--saved-facing" in sys.argv
saved_reset="--saved-reset" in sys.argv or saved_facing
spar_saved_reset=saved_reset and pvp_spar
dummy_response="--dummy-response" in sys.argv
assert not dummy_response or (combo_cpu and combo_level==4 and practice_cpu=="Riku")
assert not saved_reset or (spar_saved_reset or (combo_cpu and combo_level==4 and practice_cpu=="Riku"))
assert not saved_facing or not pvp_spar
assert sum((combo_guard,combo_reversal,combo_mixed,combo_timed_guard))<=1 and (combo_level==4 or combo_cpu)
cpu_steps={"Hooded Riku":11,"Kairi":-4,"Riku":-3,"KH2 Riku":-2,"Dark Riku":-1}
assert practice_cpu is None or (not watch and practice_cpu in cpu_steps and (pvp_spar or combo_cpu))
reversal_counter=pvp_spar and "--reversal-counter" in sys.argv
fighter=next((arg.removeprefix("--fighter=") for arg in sys.argv[2:] if arg.startswith("--fighter=")),
             "Kairi" if hard_practice else "Roxas")
assert practice_hp in (None,40,80,120)
assert not practice_health or (fighter=="Roxas" and (
    (pvp_spar and not practice_cpu) or (combo_cpu and practice_cpu=="Riku" and combo_level==4)))
assert sum((spell_reset,spell_rematch,spell_pause,round_end_item))<=1
assert not (spell_reset or spell_rematch or spell_pause or round_end_item) or (pvp_spar and fighter=="Kairi" and not practice_cpu)
assert not (hard_reset and hard_cpu_hit)
assert not hard_jump_response or hard_cpu_hit
assert not hard_practice or (fighter=="Kairi" and not (watch or pvp_spar or practice_cpu))
cpu_recovery="--cpu-recovery" in sys.argv
assert not cpu_recovery or (pvp_spar and render and fighter=="Hooded Riku" and not practice_cpu)
dark_counter=reversal_counter and fighter=="Dark Riku"
reversal_impact=reversal_counter and render and not dark_counter
defense_replay="--defense-replay" in sys.argv or (pvp_spar and fighter in ("KH2 Riku","Hooded Riku"))
assert not round_clock or (pvp_spar and not practice_cpu and not watch and not reversal_counter and not defense_replay)
assert not untimed or (round_clock and not practice_health)
assert not leave_pause or (combo_guard and not pvp_spar) or (
    pvp_spar and not round_clock and not practice_cpu and not reversal_counter and not defense_replay)
assert fighter in ("Roxas","Kairi","Riku","KH2 Riku","Hooded Riku","Dark Riku") and (
    fighter=="Roxas" or pvp_spar or combo_cpu or hard_practice)
assert not spar_saved_reset or (fighter=="Roxas" and not practice_cpu and not practice_health and not round_clock)
assert not reversal_counter or fighter in ("Roxas","Dark Riku")
assert not defense_replay or (pvp_spar and not reversal_counter)
assert not native_tech_taps or (pvp_spar and fighter=="Roxas" and not practice_cpu and not defense_replay)
assert not (combo_taps or reset_held_attack) or (combo_cpu and combo_level==4 and practice_cpu=="Riku" and
                                                fighter in ("Roxas","Hooded Riku"))
assert not combo_anchor or (combo_cpu and combo_level==4 and fighter=="Kairi" and practice_cpu=="Riku")
assert not combo_swap or (combo_cpu and combo_level==4 and fighter=="Kairi" and practice_cpu=="Riku")
assert not (item_reset and item_pause)
assert not (item_reset or item_pause) or (combo_cpu and combo_level==4 and fighter=="Kairi" and practice_cpu=="Riku")
assert not combo_dash_tap or (combo_cpu and combo_level==4 and not combo_taps and
                              practice_cpu=="Riku" and fighter=="Hooded Riku")
assert not combo_hooded_air or (combo_cpu and combo_level==4 and
                               not combo_taps and not combo_dash_tap and not saved_reset and not dummy_response and
                               (fighter,practice_cpu) in (("Hooded Riku","Riku"),("Roxas","Hooded Riku")))
def cycle_rule(steps,count):
    if not rule_directions:
        return press("B")*steps
    if steps>count//2:
        return press("DPAD_LEFT")*(count-steps)
    return press("DPAD_RIGHT")*steps

if watch:
    route=entry+press("DPAD_UP")+press("B")
    if venue or watch_pair:
        if watch_pair:
            host=press("DPAD_RIGHT")*watch_picks.index(watch_pair[0])
            steps=watch_picks.index(watch_pair[1])-2
            guest=press("DPAD_RIGHT" if steps>=0 else "DPAD_LEFT")*abs(steps)
        else:
            host=press("DPAD_RIGHT")*(3 if watch_kairi=="host" else 1)
            guest=press("DPAD_RIGHT") if watch_kairi=="guest" else press("DPAD_LEFT")*2
        route+=press("DPAD_DOWN")+press("B")+host+press("B")
        route+=press("DPAD_DOWN")+press("B")+guest+press("B")
        route+=press("DPAD_DOWN")+press("B")*map_steps+press("DPAD_UP")*3
    if watch_set:
        route+=press("DPAD_DOWN")*4+press("B")*(watch_rounds-1)+press("DPAD_UP")*4
    if watch_hp!=120:
        route+=press("DPAD_UP")*3+cycle_rule(watch_hp//40,3)+press("DPAD_DOWN")*3
    if watch_difficulty:
        route+=press("DPAD_UP")*2+cycle_rule(watch_difficulty,3)+press("DPAD_DOWN")*2
    if second_ai_steps:
        route+=press("DPAD_UP")+cycle_rule(second_ai_steps,4)+press("DPAD_DOWN")
    if watch_auto:
        route+=press("DPAD_DOWN")*5+press("B")+press("DPAD_UP")*5
    route+=(press("DPAD_LEFT") if rule_directions else "")+press("B")
elif pvp_spar or combo_cpu or hard_practice:
    route=entry+press("B")*2+press("DPAD_LEFT")*{"Roxas":0,"Riku":1,"Kairi":2,"KH2 Riku":3,"Hooded Riku":4,"Dark Riku":5}[fighter]+press("B")
    route+=press("DPAD_DOWN")+press("B")
    steps=cpu_steps[practice_cpu] if practice_cpu else 2
    route+=press("DPAD_RIGHT" if steps>=0 else "DPAD_LEFT")*abs(steps)+press("B")
    route+=press("DPAD_DOWN")*2+press("B")
    if hard_practice:
        route+=cycle_rule(3,12)
        if hard_reset:
            route+=press("DPAD_DOWN")+press("B")+press("DPAD_UP")
        route+=press("DPAD_UP")+press("DPAD_LEFT")+press("DPAD_UP")*2
    elif combo_cpu:
        route+=press("B")*combo_level+press("DPAD_DOWN")*2
        if combo_dash_tap:
            route+=press("B")
        route+=press("DPAD_DOWN")
    else:
        if not round_end_item:
            route+=cycle_rule(10 if master_spar else 9 if expert_spar else 5,12)
        route+=press("DPAD_DOWN")
        if cpu_recovery:
            route+=press("DPAD_DOWN")+press("B")*2+press("DPAD_DOWN")
        elif leave_pause:
            route+=press("DPAD_DOWN")*2
        else:
            if not practice_health and not hooded_counter_spar:
                route+=press("B")
            route+=press("DPAD_DOWN")
            if untimed:
                route+=press("B")*3
            route+=press("DPAD_DOWN")
    if practice_hp and practice_hp!=40:
        route+=press("DPAD_DOWN")*2+cycle_rule((practice_hp-40)//40,3)+press("DPAD_UP")*2
    if practice_critical:
        route+=press("DPAD_DOWN")+press("B")+press("DPAD_UP")
    route+=press("B")
else:
    route=entry+press("B")*3+press("DPAD_DOWN")+press("B")
    route+=press("DPAD_RIGHT")*3+press("B")
    route+=press("DPAD_DOWN")*2+press("B")*4
    route+=press("DPAD_DOWN")*3+press("B")
route+=f"@wait field timeout 4500\n@expect world {world}\n@expect area {area}\n"
if cleared_map:
    route+="@expect btl-program 0\n"
spar_frames=600 if watch_camera and render else 1400 if watch_set or (watch and render) else 3700 if watch else 850
if (watch_difficulty or second_ai_steps>1) and not render:
    spar_frames=3700
if watch_auto:
    spar_frames=watch_rounds*3600+(watch_rounds-1)*180+240
if item_reset or item_pause:
    fire=("@select command-row 1\n"+press("B")+"@wait command-depth 2 timeout 120\n"
          "@select command-id 119\n"+press("B")+"@wait mp-below-max timeout 120\n")
    ether=("@select command-row 2\n"+press("B")+"@wait command-depth 2 timeout 120\n"
           "@select command-id 21\n"+press("B")+"@wait command-depth 3 timeout 120\n")
    route+="@wait frames 15\n"+fire+"@wait frames 70\n"+ether
    route+="+1 +1 B\n@wait frames 29\n"
    if item_pause:
        route+=press("START")+"@wait frames 100\n"+press("A")+"@expect mp-below-max\n"
    else:
        route+=press("RSTICK")+"@expect not mp-below-max\n@wait frames 105\n"+fire+"@wait frames 70\n"
    route+=ether+press("B")+"@wait item-heal timeout 140\n@expect not mp-below-max\n"
elif practice_health:
    full_hp=(practice_hp or 40)//(2 if practice_critical else 1)
    has_full_hp=f"@expect hp-at-most {full_hp}\n@expect not hp-at-most {full_hp-1}\n@expect not hp-below-max\n"
    route+="@wait frames 3\n"+has_full_hp
    if combo_cpu:
        route+="@goto object MP_RIKU_RTN radius 85 stall 240 timeout 600\n"
        route+="@press B until hits 1 every 14 hold 4 timeout 130\n@wait frames 160\n"
    else:
        route+="@wait hp-below-max timeout 550\n"
    route+=press("RSTICK")+has_full_hp+"@wait frames 30\n"
elif hard_cpu_hit:
    route+="@wait frames 4\n@expect not hp-below-max\n"
    if hard_jump_response:
        route+="@goto object MP_AXEL_RTN radius 130 stall 180 timeout 400\n+1 +1 A\n@wait frames 110\n"
    else:
        route+="@wait hp-below-max timeout 600\n@wait frames 34\n"
elif spell_reset or spell_rematch or spell_pause or round_end_item or hard_reset:
    fire="@select command-row 1\n+1 +1 B\n@wait frames 3\n@wait command-depth 2 timeout 150\n"
    fire+="@select command-id 119\n+1 +3 B\n@wait mp-below-max timeout 230\n"
    if hard_reset:
        approach="@goto object MP_AXEL_RTN radius 125 stall 180 timeout 400\n"
        full="@expect not hp-below-max\n@expect not mp-below-max\n"
        route+="@wait frames 4\n"+full+approach+fire
        route+="+1 +1 RSTICK\n@wait frames 3\n"+full+"@wait frames 20\n"+approach+fire
        route+="@wait frames 1810\n@expect mp-below-max\n+1 +1 B\n@wait frames 3\n"+full
    else:
        route+="@wait frames 1\n+1 +1 RB\n@wait frames 2\n"+fire
        if round_end_item:
            route+="@wait frames 1708\n@select command-row 2\n"+press("B")+"@wait command-depth 2 timeout 120\n"
            route+="@select command-id 21\n"+press("B")+"@wait command-depth 3 timeout 120\n"
            route+="+1 +1 B\n@wait arena-result timeout 130\n@wait frames 75\n@expect mp-below-max\n"
        elif spell_rematch:
            # Let the 30-second round finish with MP still spent.
            route+="@wait frames 1810\n@expect mp-below-max\n+1 +1 B\n@wait not mp-below-max timeout 35\n"
            route+="+1 +1 RB\n@wait frames 2\n@expect lock-on\n"
        else:
            if spell_pause:
                route+="+1 +1 START\n@wait frames 2\n+1 +1 A\n@wait frames 130\n@expect mp-below-max\n"
            route+=press("RSTICK")+f"@expect not mp-below-max\n@wait frames {100 if spell_pause else 112}\n"
        if not round_end_item:
            route+=fire+"@wait frames 100\n"
elif round_clock:
    route+="@wait frames 130\n"+press("RSTICK")+"@wait frames 1840\n"
    if untimed:
        route+=press("RB")+"@expect lock-on\n"+press("RSTICK")+"@wait frames 12\n"
elif native_tech_taps:
    route+="@wait frames 2\n+1 +1 LT+B\n@wait frames 1\n+1 +1 B\n@wait frames 120\n"
    route+="+1 +1 RSTICK\n@wait frames 3\n+1 +1 RT+X\n@wait frames 2\n+1 +1 B\n@wait frames 105\n"
    route+="+1 +1 RSTICK\n@wait frames 8\n+1 +1 B\n@wait frames 4\n+1 +1 B\n@wait frames 110\n"
    route+="+1 +1 RSTICK\n@wait frames 3\n+1 +1 X\n@wait frames 2\n+1 +1 B\n@wait frames 115\n"
elif leave_pause and pvp_spar:
    route+="@wait frames 12\n"+press("START")+"@wait frames 165\n"
    route+=press("A")+"@wait hp-at-most 34 timeout 620\n@wait frames 80\n"
elif combo_swap:
    approach="@goto object MP_RIKU_RTN radius 80 stall 240 timeout 750\n@wait frames 26\n"
    trial="@press B until frames 140 every 12 hold 4 timeout 210\n@wait frames 67\n"
    route+="@wait frames 35\n+1 +1 A\n@wait frames 6\n"+press("RT+RSTICK")+"@wait frames 90\n"
    route+="+1 +165 - 0 -32767\n@wait frames 26\n"+press("RT+RSTICK")+"@wait frames 49\n"
    route+=approach+press("RB")+"@expect lock-on\n"+press("LT+RSTICK")+trial
    route+=press("RSTICK")+"@wait frames 26\n"+trial
    route+=press("LT+RSTICK")+press("RSTICK")+"@wait frames 29\n"
elif combo_anchor:
    route+="@wait frames 30\n+1 +155 - 0 32767\n@wait frames 160\n"
    route+="@goto object MP_RIKU_RTN radius 87 stall 230 timeout 650\n"+press("RB")+"@expect lock-on\n"
    route+="+1 +1 B\n@wait frames 4\n+1 +1 B\n@wait frames 120\n"
elif reset_held_attack:
    route+="@wait frames 35\n@goto object MP_RIKU_RTN radius 84 stall 180 timeout 400\n@wait frames 25\n"
    route+=press("LT+RSTICK")+"+1 +93 B\n"
    route+="+6 +8 B+RSTICK\n" if fighter=="Hooded Riku" else "+1 +3 B+RSTICK\n"
    route+="@wait frames 19\n+1 +1 B\n@wait frames 110\n"
elif combo_taps:
    approach="@goto object MP_RIKU_RTN radius 92 stall 180 timeout 400\n"
    taps="+1 +1 B\n@wait frames 4\n+1 +1 B\n"
    route+="@wait frames 30\n"+approach+taps+"@wait frames 120\n"+press("RSTICK")
    route+=approach+taps+"@wait frames 4\n"+press("RSTICK")+"@wait frames 80\n"
    if fighter=="Hooded Riku":
        route+=approach+taps+"@wait frames 44\n+1 +1 B\n@wait frames 120\n"
        route+=press("RSTICK")+"@goto -1450 -1230 radius 45 stall 180 timeout 400\n"
        route+="@goto -320 -1230 radius 60 stall 180 timeout 400\n@wait frames 25\n"
        route+=taps+"@wait frames 164\n"
elif combo_dash_tap:
    dash="+1 +1 LT+B\n@wait frames 2\n"
    route+="@wait frames 30\n"
    for attack in ("B","RT+B"):
        route+=dash+f"+1 +1 {attack}\n@wait frames 95\n"+press("RSTICK")+"@wait frames 12\n"
    route+=dash+"+1 +1 RT+B\n@wait frames 2\n"+press("RSTICK")+"@wait frames 80\n"
elif combo_hooded_air:
    route+="@wait frames 30\n+1 +1 LB+RSTICK\n@wait frames 2\n"
    if fighter=="Hooded Riku":
        route+="@wait frames 18\n+1 +1 B\n@wait frames 170\n"
    else:
        route+=press("RB")+"@wait frames 18\n+1 +1 A\n@wait frames 4\n"
        route+="@press B until frames 75 every 9 hold 3 timeout 115\n@wait frames 120\n"
    route+=press("RSTICK")+"@wait frames 55\n"
elif dummy_response:
    attack="@press B until frames 92 every 14 hold 4 timeout 130\n"
    follow_up="@goto object MP_RIKU_RTN radius 85 stall 240 timeout 600\n"+attack
    switch="+1 +3 RB\n+1 +3 RB+RSTICK\n@wait frames 30\n@expect not lock-on\n"
    route+="@wait frames 30\n@goto object MP_RIKU_RTN radius 100 stall 180 timeout 400\n"
    route+=press("LT+RSTICK")+attack+"@wait frames 170\n"
    route+=(switch+follow_up+"@wait frames 170\n"+follow_up)*4
    route+=switch+follow_up
elif spar_saved_reset:
    route+="@wait frames 2\n"+press("LT+B")+"@wait arena-opponent-windup timeout 240\n"+press("LT+RSTICK")
    route+="@wait frames 65\n"+press("RSTICK")+"@wait frames 20\n"
    route+=press("LT+RSTICK")+press("RSTICK")+"@wait frames 12\n"
elif saved_facing:
    route+="@wait frames 35\n+1 +14 - 0 -32767\n@wait frames 16\n"
    route+=press("LT+RSTICK")+"@wait frames 20\n"+press("RSTICK")+"@wait frames 30\n"
    route+="+1 +15 - 32767 0\n@wait frames 18\n"+press("LB+RSTICK")+"@wait frames 30\n"
    route+=press("LT+RSTICK")+press("RSTICK")+"@wait frames 25\n"
elif saved_reset:
    trial="@press B until frames 82 every 10 hold 3 timeout 130\n@wait frames 160\n"
    first_trial="@press B until hits 3 every 10 hold 3 timeout 140\n@wait frames 10\n" if fighter=="Roxas" else trial
    route+="@wait frames 30\n@goto object MP_RIKU_RTN radius 112 stall 180 timeout 400\n@wait frames 22\n"
    route+=press("LT+RSTICK")+first_trial+press("RSTICK")+trial
    if fighter=="Roxas":
        route+="+1 +2 LB+RSTICK\n@wait frames 1\n+1 +1 A\n@wait frames 4\n"
        route+="@press B until frames 90 every 9 hold 3 timeout 130\n@wait frames 155\n"
    else:
        route+=press("LB+RSTICK")
    route+=press("RSTICK")+press("LT+RSTICK")+press("RSTICK")
elif combo_level!=4:
    actor={"Kairi":"MP_KAIRI_RTN","Riku":"MP_RIKU_RTN","KH2 Riku":"MP_RIKU_KH2_RTN",
           "Dark Riku":"MP_RIKU_DARK_RTN","Hooded Riku":"AG_N_EX940_BTL"}[practice_cpu]
    approach=f"@goto object {actor} radius 85 stall 240 timeout 600\n"
    attempt=approach+"@press B until frames 92 every 14 hold 4 timeout 130\n"
    settle="@wait frames 170\n"
    reset=press("RSTICK")+"@wait frames 37\n"
    route+="@wait frames 30\n"
    if combo_timed_guard:
        single=approach+"+1 +1 B\n@wait hits 1 timeout 130\n"
        route+=single+settle+single+settle+reset
    elif leave_pause:
        pause=press("START")+"@wait frames 180\n"+press("A")
        route+=approach+"@press B until hits 1 every 14 hold 4 timeout 130\n"+pause+settle+attempt
        route+=reset+attempt+settle+pause+attempt
    elif combo_mixed:
        opener=approach+"@press B until hits 1 every 14 hold 4 timeout 130\n"
        locked="@expect lock-on\n"
        trial=locked+opener+settle+approach+press("B")+"@wait frames 60\n"+locked+opener
        # The last tap can trigger another Reversal against a fast-recovering dummy.
        trial+="@wait frames 13\n"
        route+=press("RB")+trial+reset+trial+press("RB")+"@expect not lock-on\n"
    else:
        exchange=attempt+settle+attempt
        if combo_reversal:
            exchange+="@wait frames 20\n"+attempt
        route+=exchange+reset+exchange
elif combo_cpu:
    route+="@wait frames 43\n@press B until frames 85 every 10 hold 3 timeout 130\n"
    route+="@wait frames 155\n"+press("RSTICK")+"@wait frames 20\n"
    if practice_cpu!="Hooded Riku" and fighter!="Hooded Riku":
        route+="+1 +2 LB+RSTICK\n@wait frames 1\n+1 +1 A\n@wait frames 4\n"
        route+="@press B until frames 90 every 9 hold 3 timeout 130\n@wait frames 155\n"
elif practice_cpu:
    route+="@wait frames 4\n"+press("LT+B")+press("RB")+"@expect lock-on\n"
    duration=510 if hooded_counter_spar else 300
    route+=f"@press B until frames {duration} every 13 hold 3 timeout {duration+50}\n"+press("RSTICK")+"@wait frames 35\n"
elif cpu_recovery:
    route+="@wait hp-at-most 28 timeout 550\n@wait frames 25\n"
elif defense_replay:
    for key in ("LB+X","RT+X"):
        route+="@wait frames 2\n"+press("LT+B")
        route+="@wait arena-opponent-windup timeout 240\n"+press(key)+"@wait frames 24\n"
        if key=="LB+X":
            route+=press("RSTICK")
    route+="@expect not menu-open\n"
    if fighter=="Hooded Riku":
        route+=press("RT+B")+"@wait frames 180\n"+press("RT+Y")+"@wait frames 110\n"
elif dark_counter:
    route+="@expect not command-has 4\n@wait frames 2\n"+press("LT+B")+press("RB")
    route+="@wait arena-opponent-windup timeout 240\n"+press("LB+X")
    route+="@wait frames 28\n@wait arena-opponent-windup timeout 240\n"+press("RT+X")
    route+="@wait frames 4\n@press B until frames 65 every 10 hold 3 timeout 110\n@wait frames 60\n"
elif reversal_impact:
    route+="@wait frames 2\n+1 +2 LT+B\n@wait frames 1\n+1 +1 RB\n@wait frames 1\n"
    route+=press("RT+X")+"@press B until frames 58 every 13 hold 3 timeout 100\n@wait frames 110\n"
elif pvp_spar:
    if fighter!="Roxas": route+="@expect not command-has 4\n"
    route+="@wait frames 2\n"+press("LT+B")+press("RB")
    route+="@expect lock-on\n"+press("LB+X")
    if reversal_counter:
        route+="@wait frames 42\n"+press("RT+X")+"@press B until frames 65 every 10 hold 3 timeout 108\n@wait frames 20\n"
    elif fighter=="Roxas":
        route+="@press B until frames 58 every 13 hold 3 timeout 100\n"
        route+=press("RT+X")+"@wait frames 23\n"
        route+="@goto object MP_AXEL_RTN radius 95 stall 180 timeout 500\n"
        route+="@press B until frames 45 every 15 hold 3 timeout 85\n"
        route+=("@goto object MP_AXEL_RTN radius 118 stall 180 timeout 500\n"+press("A")+"@wait frames 136\n")*4
        route+=press("RSTICK")+"@wait frames 25\n"
    else:
        for key in ("RT+X","X"):
            route+=press("RSTICK")+"@wait frames 2\n"+press("LT+B")+"@wait frames 13\n"
            route+=press("LB+X")+"@wait frames 8\n"+press(key)+"@wait frames 5\n"
            aerial=fighter=="Kairi" and key=="X"
            radius=103 if aerial else 94
            interval=14 if fighter=="Kairi" else 12
            attempts=4 if fighter=="Kairi" and key=="RT+X" else 3
            route+=(f"@goto object MP_AXEL_RTN radius {radius} stall 180 timeout 400\n"
                    +(press("A") if aerial else "")
                    +f"@press B until frames 95 every {interval} hold 5 timeout 130\n")*attempts
else:
    if watch_camera:
        route+="@wait frames 45\n@expect lock-on\n"+press("RB")+"@expect not lock-on\n"
        route+=press("RB")+"@expect lock-on\n"
        route+="+1 +15 LSTICK\n@wait frames 65\n@expect lock-on\n"
        route+=press("LSTICK")+"@expect lock-on\n"
    if watch_input:
        spectator_controls=press("RSTICK")+press("START")+"@wait frames 75\n"
        spectator_controls+="@expect not menu-open\n"+press("A")
        spectator_controls+="@press B -32767 0 held LT+LB+A+X+Y until frames 260 every 6 hold 3 timeout 320\n"
        if not watch_camera or render:
            route+="@wait frames 135\n"+spectator_controls
    if watch_auto:
        route+=f"@wait frames {spar_frames} timeout {spar_frames+60}\n"
    else:
        route+=f"@wait frames {spar_frames}\n"
if watch and not render and not watch_auto:
    if watch_set:
        route+=(press("B")+f"@wait frames {spar_frames}\n")*(watch_rounds-1)
    route+=press("B")+"@wait frames 240\n"
    if watch_camera:
        route+="@expect lock-on\n"
    if watch_input:
        if watch_camera:
            route+=spectator_controls
        route+=press("START")+press("B")+"@wait title-screen timeout 900\n"+press("A")+"@wait title-menu timeout 300\n"
if not (watch or pvp_spar or combo_cpu or hard_practice or "--close" in sys.argv):
    route+="@wait hp-at-most 119 timeout 1500\n"
(out/"route").write_text(route)
env=dict(os.environ, KH_APP_HOME=str(out/"home"), KH_TMPDIR=str(out/"tmp"),
         KH_EXE=str(fl/"pc/kh2fm.exe"), KHNMC_DATA=str(fl/"data-full"),
         KHNMC_PKGDIR=str(work/"khnmc-host-assets/pc-out"), KHNMC_TEST_CHEAT_LOG="1",
         KHNMC_HD_MODLIST=str(work/"rmc-title/proof/current/modlist.txt"), KHNMC_HD_PACKAGES="none",
         KHNMC_ROUTE_END="exit", KHNMC_INPUT_SCRIPT=str(out/"route"), KHNMC_ROUTE_TRACE="2",
         KHNMC_ARENA_SPAR="2" if "--close" in sys.argv else "1", KHNMC_GFX="null", KHNMC_CLOCK="frames",
         KHNMC_CLOCK_PACE=os.environ.get("KHNMC_CLOCK_PACE","realtime" if render and defense_replay else "free"),
         KHNMC_GFX_FRAME_LINE_EVERY="20", KH_RUN_SECONDS="245" if watch_auto else "160",
         LD_LIBRARY_PATH="/tmp/rmc-step2/lib")
if watch or pvp_spar or combo_cpu or hard_practice:
    env.pop("KHNMC_ARENA_SPAR")
if render:
    (out/"frames").mkdir()
    env.update(KHNMC_GFX="vkd3dw",KHNMC_GFX_DRIVER="lavapipe",LP_NUM_THREADS="3",
               KHNMC_SCREEN=os.environ.get("KHNMC_SCREEN") or "800x600",
               KHNMC_GFX_DUMP=str(out/"frames"), KHNMC_GFX_DUMP_FROM="410" if watch else "630" if pvp_spar else "736",
               KHNMC_GFX_DUMP_TO="2400" if watch else "1650",
               KHNMC_GFX_DUMP_EVERY="20" if watch else "8", KH_RUN_SECONDS="245")
with (out/"run.log").open("w") as log:
    subprocess.run([fl/"khnmc-iospaths"], cwd=fl, env=env, stdout=log, stderr=subprocess.STDOUT,
                   check=True, timeout=260)
log=(out/"run.log").read_text()
if reset_held_attack:
    assert "steps done" in log
    _,after=log.split("practice reset positions player=1 cpu=1")
    held,fresh=after.split("`@wait frames 19` met",1)
    assert not re.search(r"^combo dummy move=|^roster motion bank=[0-2] ",held,re.MULTILINE), "Attack carried through reset"
    assert len(re.findall(r"^combo dummy move=",fresh,re.MULTILINE))==1, "A fresh Attack must land exactly once"
    print(f"{fighter} stayed idle through the reset and landed one hit after releasing and pressing Attack")
    sys.exit(0)
if saved_facing:
    assert "steps done" in log
    before,after=log.split("combo dummy reset position saved player",1)
    _,ground,air,cleared=after.split("practice reset positions player=1 cpu=1")
    assert "combo dummy air reset frame=" in air and "combo dummy reset position cleared" in air
    heading=r" pos=\S+ facing=(-?\d+\.\d+) camera-yaw="
    headings=re.findall(heading,before.split("arena starts:",1)[1])
    original,saved=float(headings[0]),float(headings[-1])
    restored=[float(re.search(heading,segment)[1]) for segment in (ground,air,cleared)]
    def angle_gap(a,b):
        return abs(math.remainder(a-b,math.tau))
    assert angle_gap(original,saved)>0.5, (original,saved)
    assert all(angle_gap(yaw,target)<0.03 for yaw,target in zip(restored,(saved,saved,original))), (saved,restored)
    print("Ground Reset and Air Reset restored the off-axis heading, and clearing returned the default facing")
    sys.exit(0)
if item_pause:
    before,after=log.split("arena leave cancelled",1)
    assert "steps done" in after
    assert before.split("arena leave prompt",1)[1].count("arena cancelled pending item id=3")==1
    assert "kh: item apply" not in before and len(re.findall(r"^kh: item apply .* id=3 ",after,re.MULTILINE))==1
    print("The leave prompt cancelled the queued Ether, and a fresh Ether refilled MP after resuming")
    sys.exit(0)
if item_reset:
    before,after=log.split("practice reset positions player=1 cpu=1")
    assert "steps done" in after and before.count("arena cancelled pending item id=3")==1
    assert len(re.findall(r"^kh: item apply .* id=3 ",log,re.MULTILINE))==1
    stock=r"^kh: route carry .*item3\(cmd 21\)=(\d+) "
    old=list(map(int,re.findall(stock,before,re.MULTILINE)))
    new=list(map(int,re.findall(stock,after,re.MULTILINE)))
    assert old and new and old[0]==new[0]==new[-1]+1==old[-1]+1, (old,new)
    print("Ground Reset cleared the pending Ether, restored its stock, and let the next Ether refill MP")
    sys.exit(0)
if hard_cpu_hit:
    assert "steps done" in log and "practice player=Kairi cpu=Axel level=3 infinite=0 hp=120,120" in log
    hit=re.search(r"^arena damage target=0 amount=([1-9]\d*) remaining=(\d+)$",log,re.MULTILINE)
    assert hit and int(hit[2])<120
    assert "duel damage from=guest to=host" in log and "duel damage from=other to=guest" not in log
    if hard_jump_response:
        start=re.search(r"^arena CPU aerial attack started frame=(\d+)$",log,re.MULTILINE)
        assert start, "Axel never answered Kairi's jump with an aerial string"
        aerial=log[start.end():].split("duel requested atk_combo_g",1)[0]
        impact=re.search(r"game-frame=(\d+) .*\narena damage target=0 amount=[1-9]\d* ",aerial)
        assert impact and 0<int(impact[1])-int(start[1])<50, "The aerial string did not land"
        print("Hard CPU Axel answered Kairi's jump with a rising aerial hit")
    else:
        assert "arena CPU aerial attack started" not in log
        print("Hard CPU Axel dealt Arena damage to Kairi with his weapon")
    sys.exit(0)
if hard_reset:
    ready="practice player=Kairi cpu=Axel level=3 infinite=1 hp=120,120"
    assert "steps done" in log and log.count(ready)==3
    player_hits=re.findall(r"^kh: cheat HP before=(\d+) delta=-[1-9]\d* protected=([01])$",
                           log.split(ready,1)[1],re.MULTILINE)
    assert player_hits and set(player_hits)=={("120","1")}, ("Infinite HP did not protect the native player sheet",player_hits[:6])
    before, after=log.split("practice reset positions player=1 cpu=1",1)
    idle=after.split("`@select command-row 1`",1)[0]
    assert "arena damage target=1" in before and "arena damage target=1" not in idle
    starts=list(map(int,re.findall(r"^arena round 1 started frame=(\d+)",log,re.MULTILINE)))
    finish=int(re.search(r"^arena round 1 finished .* frame=(\d+)",log,re.MULTILINE)[1])
    assert finish-starts[1]==1800, (starts,finish)
    print("Hard practice cleared the old Fire, restored HP and MP on reset and rematch, and restarted the timer")
    sys.exit(0)
if practice_health:
    assert "steps done" in log
    hp_pair=f"hp={full_hp},{full_hp}"
    mode="Combo Dummy" if combo_cpu else "Master sparring" if master_spar else "Expert sparring" if expert_spar else "PvP sparring"
    assert log.count(f"@expect hp-at-most {full_hp}` met")==2
    if combo_cpu:
        assert re.search(rf"^practice player=Roxas cpu=Riku level=4 .*{hp_pair}$",log,re.MULTILINE)
        assert re.search(rf"^combo dummy recovered hp={full_hp} hits=[1-9]\d* ",log,re.MULTILINE)
        assert re.search(r"^arena damage target=1 amount=[1-9]\d* ",log,re.MULTILINE)
    else:
        assert log.count(f"{mode} player=Roxas cpu=Axel {hp_pair}")==2
        assert re.search(r"^arena damage target=0 amount=[1-9]\d* ",log,re.MULTILINE)
    print(f"{mode} loaded, took damage and reset at {full_hp} HP")
    sys.exit(0)
if native_tech_taps:
    assert "steps done" in log
    dash_trial,reversal_trial,strike_trial,evade_trial=log.split("practice reset positions player=1 cpu=1")
    motion=r"^arena spar motion side=0 slot=(\d+) frame=(\d+) distance=([\d.]+)$"
    dash=int(re.search(r"^arena light dash side=0 frame=(\d+) ",dash_trial,re.MULTILINE)[1])
    strikes=[(int(frame),float(distance)) for slot,frame,distance in re.findall(motion,dash_trial,re.MULTILINE)
             if 600<=int(slot)<688]
    assert len(strikes)==1 and dash+7<=strikes[0][0]<=dash+16 and strikes[0][1]<=220, (dash,strikes)
    reversal=int(re.search(r"^arena reversal side=0 frame=(\d+)$",reversal_trial,re.MULTILINE)[1])
    moves=[(int(slot),int(frame)) for slot,frame,_ in re.findall(motion,reversal_trial,re.MULTILINE) if int(frame)>reversal]
    assert moves and moves[0][0]==696
    after_roll=moves[1:]
    strikes=[frame for slot,frame in after_roll if 600<=slot<688]
    assert len(strikes)==1 and 12<strikes[0]-reversal<=60 and strikes[0]-after_roll[0][1]<=2, (reversal,moves)
    strikes=[(int(slot),int(frame)) for slot,frame,_ in re.findall(motion,strike_trial,re.MULTILINE)
             if 600<=int(slot)<688]
    assert len(strikes)==2 and 12<=strikes[1][1]-strikes[0][1]<=60, strikes
    evade=int(re.search(r"^arena evade side=0 frame=(\d+)$",evade_trial,re.MULTILINE)[1])
    moves=[(int(slot),int(frame)) for slot,frame,_ in re.findall(motion,evade_trial,re.MULTILINE) if int(frame)>evade]
    strikes=[frame for slot,frame in moves if 600<=slot<688]
    assert moves and moves[0][0]==814
    assert len(strikes)==1 and 12<=strikes[0]-evade<=15, ("Expected one Attack after Evade",evade,moves)
    print("Roxas buffered one Attack through Light Dash, Reversal, Evade and an existing strike")
    sys.exit(0)
if leave_pause or watch_input:
    before,prompt=log.split("arena leave prompt\n",1)
    paused,after=prompt.split("arena leave cancelled\n",1)
    assert "arena damage " not in paused and "arena clock round=" not in paused, paused[:2500]
    poses=re.findall(r"^kh: route probe .* pos=(\S+)",paused,re.MULTILINE)
    assert len(poses)>5 and len(set(poses))==1, poses
if leave_pause and pvp_spar:
    assert "steps done" in log
    assert "arena clock round=0/0 time=30" in before
    foe_poses=re.findall(r"^kh: route names .*\[MP_AXEL_RTN (\S+) d\d+\]",paused,re.MULTILINE)
    assert len(foe_poses)>1 and len(set(foe_poses))==1, foe_poses
    assert "arena damage target=0 " in after and "arena clock round=0/0 time=29" in after
    print("The leave dialog held the sparring position, HP and clock until Cancel resumed the fight")
    sys.exit(0)
if round_clock:
    assert "steps done" in log
    starts=[int(frame) for frame in re.findall(r"^arena round 1 started frame=(\d+)$",log,re.MULTILINE)]
    clock=[tuple(map(int,m)) for m in re.findall(r"^arena clock round=0/0 time=(\d+) .* frame=(\d+)$",log,re.MULTILINE)]
    if untimed:
        assert not clock and "arena round 1 finished" not in log, "Untimed sparring used the round timer"
        assert len(starts)==3 and starts[2]>starts[1]+1800, starts
        print("Untimed sparring stayed active past 30 seconds and R3 reset the fighters")
        sys.exit(0)
    first,started=starts
    expected=[(30,first),(29,first+60),(28,first+120)]
    expected.extend((seconds,started+(30-seconds)*60) for seconds in range(30,0,-1))
    assert clock==expected, (clock,expected)
    ended=re.search(r"^arena round 1 finished result=4 hp=40,40 score=0,0 frame=(\d+)$",log,re.MULTILINE)
    assert ended and int(ended[1])==started+1800
    print("R3 restored the sparring clock, and the 30-second round ended after exactly 1,800 combat frames")
    sys.exit(0)
if cpu_recovery:
    assert "PvP sparring player=Hooded Riku cpu=Axel hp=40,40" in log and "steps done" in log
    _,recovery,after=log.partition("arena CPU repositioned side=1")
    hits=re.findall(r"^arena damage target=0 amount=[1-9]\d* remaining=(\d+)$",after,re.MULTILINE)
    assert recovery and any(int(hp)<=28 for hp in hits), hits
    assert len(re.findall(r"^arena round 1 started",log,re.MULTILINE))==1
    reset=int(re.match(r" frame=(\d+)",after)[1])
    detours=[(int(frame),int(heading)) for frame,heading in re.findall(
        r"^arena CPU detour side=1 frame=(\d+) direction=(\d+) ",log,re.MULTILINE) if int(frame)<reset]
    assert len(detours)==2 and 7<=(detours[1][1]-detours[0][1])%16<=9, detours
    movement=[(int(frame),int(key,16)) for frame,key in re.findall(
        r"^coop sample frame=(\d+) slot=1 actor=\w+ input=(\w+) ",log,re.MULTILINE)]
    for frame,heading in detours:
        assert any(frame<=step<frame+32 and key==0x80+heading for step,key in movement), (frame,heading)
    probes=[(int(frame),float(x),float(z)) for frame,x,z in re.findall(
        r"^kh: route probe game-frame=(\d+) .*?pos=(-?[\d.]+),-?[\d.]+,(-?[\d.]+)",log,re.MULTILINE)]
    before=max(p for p in probes if p[0]<reset)
    after=min(p for p in probes if p[0]>=reset)
    assert before[1:]==after[1:], (before,after)
    print("Axel ran two detours before using the safe spawn, then hit Hooded Riku without resetting the round")
    sys.exit(0)
aerial_moves=("724|728|732","204|205|206")
def aerial_hit(side,text):
    trigger="CPU jump side=0" if side==0 else "CPU aerial attack started"
    starts=[int(frame) for frame in re.findall(rf"^arena {trigger} frame=(\d+)",text,re.MULTILINE)]
    hits=[int(frame) for frame in re.findall(rf"^arena strike side={side} motion=(?:{aerial_moves[side]}) frame=(\d+)",text,re.MULTILINE)]
    return any(0<hit-start<=95 for start in starts for hit in hits)

if practice_cpu:
    assert "steps done" in log
    if combo_cpu:
        assert f"practice player={fighter} cpu={practice_cpu} level={combo_level}" in log
        if combo_swap:
            starts=re.findall(r"^arena starts: player (.+) opponent (.+)$",log,re.MULTILINE)
            saved=re.findall(r"^combo dummy reset position saved player (.+) opponent (.+)$",log,re.MULTILINE)
            assert saved==[starts[2]], (saved,starts)
            initial,swapped,retry,cleared=[tuple(tuple(map(float,p.split())) for p in pair) for pair in starts]
            assert initial==cleared
            assert abs(swapped[0][0]-initial[1][0])<15 and swapped[1][0]<-1900, swapped
            assert math.dist(swapped[1],retry[1])<2 and math.dist(*retry)<125, (swapped,retry)
            _,first,second,_=log.split("practice reset positions player=1 cpu=1")
            first_moves,second_moves=[re.findall(r"^combo dummy move=(\d+) ",attempt,re.MULTILINE) for attempt in (first,second)]
            assert first_moves==second_moves and len(first_moves)>=2, (first_moves,second_moves)
            print("Kairi placed Riku at the Sandlot wall, repeated the same hits after resetting, and restored the default spacing")
            sys.exit(0)
        if combo_anchor:
            assert "combo dummy move=" in log, "Kairi missed the dummy after approaching"
            idle,hit=log.split("combo dummy move=",1)
            x,z=map(float,re.search(r"^arena starts: .* opponent (-?[\d.]+) -?[\d.]+ (-?[\d.]+)$",idle,re.MULTILINE).groups())
            coords=r"^coop sample frame=\d+ slot=1 .* input=2e xyz=\((-?[\d.]+),-?[\d.]+,(-?[\d.]+)\)"
            before=[math.hypot(float(px)-x,float(pz)-z) for px,pz in re.findall(coords,idle,re.MULTILINE)]
            after=[math.hypot(float(px)-x,float(pz)-z) for px,pz in re.findall(coords,hit,re.MULTILINE)]
            assert len(before)>=5 and max(before)<2, ("Idle dummy moved from its starting point",before)
            assert after and max(after)>8, ("The dummy did not move after the hit",after)
            print("Riku held his starting position under pressure and moved when Kairi hit him")
            sys.exit(0)
        if combo_hooded_air:
            assert log.count("combo dummy air reset frame=")==1, "Air Reset did not launch the dummy"
            flight=log.split("combo dummy air reset frame=",1)[1].split("practice reset positions",1)[0]
            opening=flight.split("combo dummy ended",1)[0]
            juggle=sum(float(y)<-1 for y in re.findall(r"^combo dummy move=.* air=\d,1 y=[^,]+,(-[\d.]+)$",
                                                       opening,re.MULTILINE))
            assert juggle and re.search(rf"^combo dummy juggle={juggle} best={juggle} ",flight,re.MULTILINE)
            assert log.count("practice reset positions player=1 cpu=1")==2
            starts=re.findall(r"^arena starts: player (.+) opponent (.+)$",log,re.MULTILINE)
            assert len(starts)==3 and starts[0]==starts[2]!=starts[1], starts
            print(f"{fighter} landed {juggle} juggle hit(s) against {practice_cpu} after Air Reset")
            sys.exit(0)
        if combo_dash_tap:
            first,finisher,cancel,reset=log.split("practice reset positions player=1 cpu=1")
            for attempt in (first,finisher,cancel):
                dash=re.search(r"^arena light dash side=0 frame=(\d+) distance=520\.0$",attempt,re.MULTILINE)
                assert dash, "Hooded Riku did not Light Dash from the selected starting gap"
                run=re.search(r"^roster motion bank=10 frame=(\d+) ",attempt,re.MULTILINE)
                assert run and int(run[1])==int(dash[1]), "Light Dash did not use the run animation"
            for attempt,expected_bank,damage in ((first,0,4),(finisher,3,7)):
                dash=int(re.search(r"^arena light dash side=0 frame=(\d+) ",attempt,re.MULTILINE)[1])
                moves=[tuple(map(int,m)) for m in re.findall(r"^roster motion bank=([0-3]) frame=(\d+) ",
                                                             attempt,re.MULTILINE)]
                assert len(moves)==1 and moves[0][0]==expected_bank and 7<=moves[0][1]-dash<=12, (dash,moves)
                assert re.search(rf"^combo dummy move={65536+expected_bank} .*",attempt,re.MULTILINE)
                assert re.search(rf"^arena damage target=1 amount={damage} ",attempt,re.MULTILINE)
            assert not re.search(r"^roster motion bank=[0-3] ",cancel+reset,re.MULTILINE), "Reset let the queued finisher through"
            print("Hooded Riku landed one buffered normal attack and one R2 finisher after Light Dash. Reset cleared the queued finisher.")
            sys.exit(0)
        assert "practice reset positions" in log and "combo dummy HUD last hits=" in log
        assert re.search(r"^combo dummy best hits=[1-9]\d* damage=[1-9]\d*",log,re.MULTILINE)
        lengths=list(map(int,re.findall(r"^combo dummy longest hits=(\d+) frame=\d+$",log,re.MULTILINE)))
        assert lengths and lengths==sorted(set(lengths)), ("Longest combo reset or repeated",lengths)
        if combo_taps:
            linked,cancelled,reset,*extra=log.split("practice reset positions player=1 cpu=1")
            hits=[(int(move),int(frame)) for move,frame in re.findall(r"^combo dummy move=(\d+) .* frame=(\d+) ",
                                                                    linked,re.MULTILINE)]
            assert len(hits)==2, hits
            if fighter=="Hooded Riku":
                swings=re.findall(r"^roster motion bank=([0-2]) frame=(\d+) ",linked,re.MULTILINE)
                duration=int.from_bytes((root/"docs/rmc/roster/N_EX940_BTL.bin").read_bytes()[6:8],"little")
                assert [bank for bank,_ in swings]==["0","1"] and [move for move,_ in hits]==[65536,65537]
                assert hits[0][1]<int(swings[1][1])<int(swings[0][1])+duration, (swings,hits)
                assert "combo dummy ended hits=2 damage=8" in linked
                assert re.findall(r"^roster motion bank=([0-2]) ",cancelled,re.MULTILINE)==["0"], \
                    "The first reset did not restore the opener"
                idle,fresh=reset.split("`@goto object MP_RIKU_RTN",1)
                assert "combo dummy move=" not in idle and not re.search(r"^roster motion bank=[0-2] ",idle,re.MULTILINE), \
                    "An Attack tap survived the reset"
                fresh_swings=re.findall(r"^roster motion bank=([0-2]) frame=(\d+) ",fresh,re.MULTILINE)
                fresh_hits=re.findall(r"^combo dummy move=(\d+) .* frame=(\d+) ",fresh,re.MULTILINE)
                assert [bank for bank,_ in fresh_swings]==["0","1","2"], fresh_swings
                assert [move for move,_ in fresh_hits]==["65536","65537","65538"], fresh_hits
                assert 0<int(fresh_swings[2][1])-int(fresh_hits[1][1])<=18, (fresh_swings,fresh_hits)
                assert "combo dummy ended hits=3 damage=12" in fresh, "The dummy recovered before the finisher"
                whiff,=extra
                missed=re.findall(r"^roster motion bank=([0-2]) frame=(\d+) ",whiff,re.MULTILINE)
                assert "combo dummy move=65536 " not in whiff and [bank for bank,_ in missed]==["0","1"]
                assert int(missed[1][1])-int(missed[0][1])==duration, missed
                print("Hooded Riku landed a three-hit combo for 12 damage, and a whiff kept full recovery")
            else:
                assert not extra
                assert 10<=hits[1][1]-hits[0][1]<=60, hits
                assert "combo dummy move=" not in reset, "An Attack tap survived the reset"
            print(f"{fighter} linked two single Attack taps in Combo Dummy and reset cleared the pending tap")
        elif dummy_response:
            switches=re.split(r"^combo dummy response=(\d+) frame=\d+$",log,flags=re.MULTILINE)
            assert switches[1::2]==["6","7","8","11","4"], switches[1::2]
            assert "combo dummy gap blocked" in switches[2]
            assert "combo dummy gap reversed" in switches[4]
            assert re.search(r"^combo dummy gap (blocked|reversed) ",switches[6],re.MULTILINE)
            assert "combo dummy recovery guard " in switches[8]
            assert "combo dummy move=" in switches[10] and "combo dummy gap " not in switches[10]
            starts=re.findall(r"^arena starts: player (.+) opponent (.+)$",log,re.MULTILINE)
            saved=re.findall(r"^combo dummy reset position saved player (.+) opponent (.+)$",log,re.MULTILINE)
            assert len(saved)==1 and len(starts)==6 and starts[0]!=saved[0] and starts[1:]==saved*5, (starts,saved)
            print("The dummy cycled Guard, Reversal, Mixed, Recovery Guard and Passive at the saved reset point")
        elif saved_reset:
            saved=re.findall(r"^combo dummy reset position saved player (.+) opponent (.+)$",log,re.MULTILINE)
            assert len(saved)==1 and log.count("combo dummy reset position cleared")==1
            starts=re.findall(r"^arena starts: player (.+) opponent (.+)$",log,re.MULTILINE)
            assert len(starts)==5 and starts[0]==starts[4] and starts[1]==starts[3]==saved[0]!=starts[0], (starts,saved)
            assert starts[2]==saved[0], ("Air Reset ignored the saved positions",starts[2],saved[0])
            assert log.count("combo dummy air reset frame=")==1
            for attempt in log.split("practice reset positions")[:2]:
                assert re.search(r"^combo dummy move=\d+",attempt,re.MULTILINE)
            if fighter=="Roxas":
                flight=log.split("combo dummy air reset frame=",1)[1].split("practice reset positions",1)[0]
                assert re.search(r"^combo dummy move=.* air=\d,1 y=",flight,re.MULTILINE), "The saved launch did not yield an aerial hit"
                first,reset=log.split("practice reset positions",1)
                damage=list(map(int,re.findall(r"^arena damage target=1 amount=(\d+) ",first,re.MULTILINE)))
                assert damage[:3]==[6,5,12], f"Training damage differs from the Versus ground string: {damage}"
                hits=list(map(int,re.findall(r"^combo dummy move=.* frame=(\d+) ",first,re.MULTILINE)))
                shown=re.findall(r"^combo dummy HUD gaps=([0-9a-f]{8})$",first,re.MULTILINE)
                assert len(hits)>=3 and len(shown)==len(hits)-1, (hits,shown)
                expected=0
                for gap,value in zip((b-a for a,b in zip(hits,hits[1:])),shown):
                    expected=((expected<<8)|(gap+1))&0xffffffff
                    assert int(value,16)==expected, (gap,value)
                recap=re.search(r"^combo dummy HUD last .* gaps=([0-9a-f]{8})$",reset,re.MULTILINE)
                assert recap and int(recap[1],16)==expected, expected
                print("Live hit gaps match the landed-hit frames and carried into the reset recap")
            print(f"{fighter} repeated the saved drill on the ground and in the air, then restored the original spacing")
        elif combo_timed_guard:
            hits=list(map(int,re.findall(r"^combo dummy move=.* frame=(\d+) ",log,re.MULTILINE)))
            opened=[(int(frame),int(window)) for frame,window in re.findall(
                    r"^combo dummy recovery guard frame=(\d+) window=(\d+)$",log,re.MULTILINE)]
            assert len(hits)==len(opened)==2, (hits,opened)
            (first_guard,window),(second_guard,second_window)=opened
            assert window==second_window==(12 if practice_cpu=="KH2 Riku" else 8), opened
            assert hits[0]<first_guard<first_guard+window<=hits[1]<second_guard, (hits,opened)
            assert "combo dummy gap " not in log
            print(f"Recovery Guard opened for {window} frames, and the late follow-up started a new combo")
        elif combo_mixed:
            locks=re.findall(r"^arena host lock on target=([89a-f][\da-f]+) camera=\1 reticle=1$",log,re.MULTILINE)
            assert len(locks)==1 and log.count("arena host lock off\n")==1, locks
            responses=[]
            for trial in log.split("practice reset positions player=1 cpu=1"):
                gaps=list(re.finditer(r"^combo dummy gap (blocked|reversed) hp=(\d+) frame=(\d+) gap=(\d+)$",
                                      trial,re.MULTILINE))
                assert gaps, "The dummy never responded"
                assert "combo dummy move=" in trial[gaps[0].end():], "The next combo did not connect after the response"
                for gap in gaps:
                    responses.append(gap[1])
                    assert int(gap[2])==40 and int(gap[4])>0
                    if gap[1]=="reversed":
                        after=trial[gap.end():]
                        finish=re.search(r"^combo dummy reversal ended frame=(\d+) distance=([\d.]+)$",after,re.MULTILINE)
                        assert finish and int(finish[1])-int(gap[3])==12 and float(finish[2])>20
                        assert "arena damage target=1" not in after[:finish.start()]
            assert set(responses)=={"blocked","reversed"}, responses
            print("Mixed defense used both responses across resets and allowed a fresh combo after each")
        elif combo_reversal:
            segments=log.split("practice reset positions")
            assert len(segments)==2
            for segment in segments:
                escaped=re.search(r"^combo dummy gap reversed hp=(\d+) frame=(\d+) gap=(\d+)$",segment,re.MULTILINE)
                assert escaped and int(escaped[1])==40 and int(escaped[3])>0
                finished=re.search(r"^combo dummy reversal ended frame=(\d+) distance=([\d.]+)$",segment,re.MULTILINE)
                assert finished and int(finished[1])-int(escaped[2])==12 and float(finished[2])>20
                assert "arena damage target=1" not in segment[escaped.end():finished.start()]
                hit=re.search(r"^combo dummy move=.+ frame=(\d+) ",segment[finished.end():],re.MULTILINE)
                assert hit and int(hit[1])>=int(finished[1]), "The next combo did not connect after the Reversal"
        elif combo_guard:
            segments=log.split("practice reset positions")
            assert len(segments)==2 and all("combo dummy gap blocked" in s for s in segments)
            ended=re.findall(r"^combo dummy ended (hits=\d+ damage=\d+ frame=\d+) air=0$",log,re.MULTILINE)
            refilled=re.findall(r"^combo dummy recovered hp=40 (hits=\d+ damage=\d+ frame=\d+)$",log,re.MULTILINE)
            assert len(ended)>=2 and ended==refilled, (ended,refilled)
            print("Guard dummy refilled on the recovery frame and blocked the follow-up")
            if leave_pause:
                assert "combo dummy HUD timed out" not in segments[0]
                assert re.search(r"^combo dummy HUD ready after=[1-9]\d*f$",segments[0],re.MULTILINE)
                ended=re.search(r"^combo dummy ended .* frame=(\d+) ",segments[1],re.MULTILINE)
                blocked=re.search(r"^combo dummy gap blocked .* frame=(\d+) gap=(\d+)$",segments[1],re.MULTILINE)
                assert ended and blocked
                paused_frames=int(blocked[1])-int(ended[1])-int(blocked[2])
                assert 180<=paused_frames<=195, (ended[0],blocked[0],paused_frames)
                print("Combo Dummy recovery and Guard gap skipped time in the leave dialog")
        elif practice_cpu!="Hooded Riku" and fighter!="Hooded Riku":
            assert "combo dummy air reset frame=" in log
            if practice_cpu=="Kairi" and fighter=="Roxas":
                ground,air=log.split("combo dummy air reset frame=",1)
                for trial,airborne in ((ground,False),(air,True)):
                    attempted=re.search(r"^combo dummy juggle=(\d+) best=(\d+) frame=\d+$",trial,re.MULTILINE)
                    assert attempted, "The combo recap did not record juggle hits"
                    hits=re.findall(r"^combo dummy move=.* air=\d,(\d) ",trial[:attempted.start()],re.MULTILINE)
                    assert int(attempted[1])==int(attempted[2])==hits.count("1"), (attempted[0],hits)
                    assert bool(int(attempted[1]))==airborne, attempted[0]
                assert "combo dummy juggle=0 best=1 " in air
                assert "combo dummy best hits=" not in air, "The juggle scenario must have a higher-damage ground combo"
                print("Ground hits and juggle hits matched the dummy's state across Air Reset")
        if combo_reversal:
            print(f"{practice_cpu} reversed a late hit, moved during the 12-frame evade, and took a new combo afterward")
        else:
            print(f"Combo Dummy {practice_cpu} recorded hits and damage across practice resets")
    else:
        mode="Master sparring" if master_spar else "Expert sparring" if expert_spar else "PvP sparring"
        assert f"{mode} player={fighter} cpu={practice_cpu} hp=40,40" in log
        assert "arena light dash side=1" in log and "practice reset positions" in log
        for side in (0,1):
            assert re.search(rf"^arena damage target={side} amount=[1-9]\d*",log,re.MULTILINE),side
        if practice_cpu=="Hooded Riku":
            assert "roster hit fighter=N_EX940_BTL side=1" in log
            if hooded_counter_spar:
                bout=log.split("practice reset positions",1)[0]
                rolls=[int(frame) for frame in re.findall(r"^arena reversal side=1 frame=(\d+)$",bout,re.M)]
                avoided={int(frame) for frame in re.findall(r"^arena reversal avoided hit side=1 frame=(\d+)$",bout,re.M)}
                specials={int(frame) for frame in re.findall(r"^roster motion bank=3 frame=(\d+) ",bout,re.M)}
                tries=[tuple(map(int,pair)) for pair in re.findall(
                    r"^arena CPU counter try side=1 opened=(\d+) frame=(\d+) distance=",bout,re.M)]
                early={opened for opened,frame in tries if opened in avoided and frame in specials and
                       any(roll<=opened<roll+12 and 12<=frame-roll<24 for roll in rolls)}
                assert early, ("Hooded Riku waited for Reversal recharge",rolls,avoided,specials,tries)
                landed=[tuple(map(int,pair)) for pair in re.findall(
                    r"^arena CPU counter landed side=1 kind=2 damage=[1-9]\d* frame=(\d+) delay=(\d+)$",bout,re.M)]
                assert any(frame-delay in early for frame,delay in landed), (early,landed)
                print("Hooded Riku started R2 + Attack during Reversal recharge and landed the counter")
        if practice_cpu=="Dark Riku":
            assert "arena Shadow Counter ready side=1" in log and "arena Shadow Counter HUD you=0 foe=1" in log
        print(f"{practice_cpu} used Light Dash and traded hits in {mode}")
    sys.exit(0)

if reversal_impact:
    assert "PvP sparring player=Roxas cpu=Axel hp=40,40" in log and "steps done" in log
    sidestep=int(re.search(r"^arena reversal side=0 frame=(\d+)",log,re.MULTILINE)[1])
    protected=[int(frame) for frame in re.findall(r"^arena reversal avoided hit side=0 frame=(\d+)",log,re.MULTILINE)]
    assert any(sidestep<=frame<sidestep+12 for frame in protected), "The test missed the hit window"
    motions=[(int(slot),int(frame)) for slot,frame in re.findall(r"^arena spar motion side=0 slot=(\d+) frame=(\d+)",log,re.MULTILINE)]
    flinches=[(slot,frame) for slot,frame in motions if sidestep<=frame<sidestep+12 and (42<=slot<=70 or slot==168 or slot==180)]
    assert not flinches, f"Reversal avoided the hit but still triggered a damage motion: {flinches}"
    print("Rendered Reversal avoided contact without a damage motion")
    sys.exit(0)
if dark_counter:
    assert "PvP sparring player=Dark Riku cpu=Axel hp=40,40" in log and "steps done" in log
    armed=int(re.search(r"^arena Shadow Counter ready side=0 frame=(\d+)$",log,re.MULTILINE)[1])
    assert f"arena reversal avoided hit side=0 frame={armed}" in log
    base,bonus,landed=map(int,re.search(r"^arena Shadow Counter landed side=0 base=(\d+) bonus=(\d+) frame=(\d+)$",log,re.MULTILINE).groups())
    assert 0<landed-armed<90 and bonus==base//2
    assert f"arena damage target=1 amount={base+bonus} " in log
    assert "arena Shadow Counter HUD you=1 foe=0" in log and "arena Shadow Counter HUD you=2 foe=0" in log
    print(f"Dark Riku reversed Axel's attack and spent Shadow Counter for {base}+{bonus} damage")
    sys.exit(0)
if reversal_counter:
    assert "steps done" in log
    avoided=int(re.search(r"^arena reversal avoided hit side=0 frame=(\d+)$",log,re.MULTILINE)[1])
    counter=re.search(r"^arena spar counter reversal damage=(\d+) frame=(\d+) delay=(\d+)$",log,re.MULTILINE)
    assert counter and int(counter[1])>0 and 0<int(counter[3])==int(counter[2])-avoided<60
    print("Roxas reversed the end of Axel's string and landed a counter within the opening")
    sys.exit(0)
if spar_saved_reset:
    assert "steps done" in log
    saved=re.findall(r"^sparring reset position saved player (.+) opponent (.+)$",log,re.MULTILINE)
    starts=re.findall(r"^arena starts: player (.+) opponent (.+)$",log,re.MULTILINE)
    assert len(saved)==1 and log.count("sparring reset position cleared")==1, "Sparring ignored the reset point"
    assert len(starts)==3 and starts[0]==starts[2]!=starts[1]==saved[0], (starts,saved)
    assert "arena damage target=0" in log
    print("Sparring used the saved positions and restored the spawn spacing after clearing them")
    sys.exit(0)
if round_end_item:
    assert "steps done" in log and "practice player=Kairi cpu=Axel level=0" in log
    before,_=log.split("arena round 1 finished",1)
    assert "cheat MP delta=-12" in before
    assert "kh: item apply" not in log
    print("Time up cancelled the Ether queued at the end of the round")
    sys.exit(0)
if spell_pause:
    assert "steps done" in log
    before,paused=log.split("arena leave prompt\n",1)
    paused,after=paused.split("arena leave cancelled\n",1)
    old_cast,fresh=after.split("`@select command-row 1`",1)
    assert "cheat MP delta=-12" in before and "arena damage " not in paused
    assert "arena damage target=1 " not in old_cast, "Fire kept hitting after the leave prompt was cancelled"
    assert "cheat MP delta=-12" in fresh and "arena damage target=1 " in fresh
    print("The leave prompt retired the old Fire, and a fresh cast landed later in practice")
    sys.exit(0)
if spell_reset or spell_rematch:
    assert "steps done" in log and log.count("PvP sparring player=Kairi cpu=Axel hp=40,40")==2
    before, after=log.split("arena round 1 finished" if spell_rematch else "practice reset positions player=1 cpu=1",1)
    assert "cheat MP delta=-12" in before and "arena damage target=1" in before
    idle, fresh=after.split("`@select command-row 1`",1)
    assert "cheat MP delta=-12" in fresh and "arena damage target=1" in fresh, "The fresh Fire cast did not reach Axel"
    assert "arena damage target=1" not in idle, "Fire carried damage through the sparring reset"
    for cast in (before,fresh):
        hits=list(map(int,re.findall(r"^arena damage target=1 amount=(\d+) ",cast,re.MULTILINE)))
        assert hits and set(hits)<={3,9}, ("Fire was not normalized to Versus contact power",hits)
    print("Kairi entered the sparring rematch at full MP and landed a fresh Fire cast" if spell_rematch else
          "Kairi reset the sparring round, cleared the old Fire, and damaged Axel with a fresh cast")
    sys.exit(0)
if pvp_spar:
    ready=f"PvP sparring player={fighter} cpu=Axel hp=40,40"
    if defense_replay:
        _,guard,reversal=log.split(ready)
        assert "steps done" in log and "arena round 1 finished" not in log
        if fighter in ("KH2 Riku","Hooded Riku"):
            assert "arena light dash side=0 " in guard
        if fighter=="Hooded Riku":
            for bank in (3,5):
                assert re.search(rf"^roster motion bank={bank} .*slot={1024+bank} ",reversal,re.MULTILINE)
        for part,action,outcome,window in ((guard,"guard","guard blocked",8),(reversal,"reversal","reversal avoided hit",12)):
            windup=int(re.search(r"`@wait arena-opponent-windup timeout 240` met at game frame (\d+)",part)[1])
            used=int(re.search(rf"^arena {action} side=0 frame=(\d+)",part,re.MULTILINE)[1])
            hit=re.search(rf"^arena {outcome} side=0 frame=(\d+)",part,re.MULTILINE)
            assert hit, f"{fighter} started {action} at frame {used} without a confirmed defense"
            contact=int(hit[1])
            assert 0<used-windup<=3 and 0<=contact-used<window, (action,windup,used,contact)
        print(f"{fighter} guarded one attack and reversed another after reading Axel's live wind-up")
        sys.exit(0)
    if fighter!="Roxas":
        _,drill=log.split(ready,1)
        opening,reversal,evade=drill.split(f"practice reset positions player=1 cpu=1\n{ready}")
        assert "steps done" in log and "arena host lock on" in opening
        assert "arena light dash side=0" in opening and "arena guard blocked side=0" in opening
        assert "arena reversal avoided hit side=0" in reversal
        for technique,part in (("reversal",reversal),("evade",evade)):
            used=re.search(rf"^arena {technique} side=0 frame=(\d+)",part,re.MULTILINE)
            assert used, technique
            following=part[used.end():]
            if fighter=="Kairi":
                dodge=re.search(r"^arena spar motion side=0 slot=814 frame=(\d+) ",following,re.MULTILINE)
                assert dodge and 0<=int(dodge[1])-int(used[1])<=3, technique
            movement=re.findall(r"^arena spar motion side=0 slot=[47] frame=(\d+)",following,re.MULTILINE)
            assert any(12<int(frame)-int(used[1])<=50 for frame in movement), (technique,movement)
            assert re.search(r"^arena damage target=1 amount=[1-9]\d*",following,re.MULTILINE), technique
        if fighter=="Kairi":
            assert re.search(rf"^arena strike side=0 motion=(?:{aerial_moves[0]}) ",evade,re.MULTILINE)
        print(f"{fighter} used Light Dash and Guard, then moved and landed attacks after Reversal and Evade.")
        sys.exit(0)
    assert log.count(ready)==2 and "steps done" in log
    assert "arena host lock on" in log
    defended=int(re.search(r"^arena guard blocked side=0 frame=(\d+)",log,re.MULTILINE)[1])
    positions=[(int(tick),float(x),float(z)) for tick,x,z in re.findall(
        r"^kh: route probe game-frame=(\d+) .*?pos=(-?[\d.]+),-?[\d.]+,(-?[\d.]+)",log,re.MULTILINE)]
    before=max(row for row in positions if row[0]<=defended)
    after=min(row for row in positions if row[0]>defended)
    assert math.dist(before[1:],after[1:])<=12, "A guarded hit knocked the player back"
    for technique in ("light dash","guard","reversal"):
        assert re.search(rf"^arena {technique} side=0 ",log,re.MULTILINE), technique
    assert re.search(r"^arena light dash side=1 ",log,re.MULTILINE)
    first=log.split(ready)[1].split("practice reset positions")[0]
    for side in (0,1):
        assert re.search(rf"arena damage target={side} amount=[1-9]\d*",first), side
    counter=re.search(r"^arena strike side=0 motion=\d+ frame=(\d+)",first,re.MULTILINE)
    assert counter and 0<int(counter[1])-defended<=100, "The player could not punish the CPU's string"
    if not render:
        followup=re.search(r"^arena spar counter guard damage=(\d+) frame=(\d+) delay=(\d+)$",first,re.MULTILINE)
        assert followup and int(followup[1])>0 and int(followup[2])==int(counter[1])
        assert 0<int(followup[3])==int(followup[2])-defended<60
    assert aerial_hit(1,first), "Axel did not land a counter against the player's jumps"
    print("Roxas punished a guarded string. Axel landed an aerial punish and practice reset at full HP.")
    sys.exit(0)
pair=" vs ".join(watch_pair) if watch_pair else {"host":"Kairi vs Roxas","guest":"Xion vs Kairi"}.get(watch_kairi,"Xion vs Roxas" if venue else "Roxas vs Axel")
watch_mode=f"{watch_label} CPU match"
entry_marker=f"{watch_mode} {pair} hp={watch_hp},{watch_hp}" if watch else "practice player=Roxas cpu=Axel (Boss) level=3"
assert entry_marker in log and "steps done" in log, f"Expected {entry_marker}"
if watch:
    tiers=re.findall(r"^arena CPU tiers first=(\w+) second=(\w+)$",log,re.MULTILINE)
    assert tiers and all(tier==(watch_label,second_watch_label) for tier in tiers), tiers
    if mixed_watch_ai:
        master_side="0" if watch_master else "1" if second_ai=="Master" else None
        punishers=re.findall(r"^arena CPU recovery punish side=([01]) ",log,re.MULTILINE)
        assert all(side==master_side for side in punishers), punishers
if watch_auto:
    starts=re.findall(r"^arena round (\d+) started frame=(\d+)$",log,re.MULTILINE)
    ends=re.findall(r"^arena round (\d+) finished .* frame=(\d+)$",log,re.MULTILINE)
    rounds=list(range(1,watch_rounds+1))
    assert [int(round_) for round_,_ in starts]==[int(round_) for round_,_ in ends]==rounds, (starts,ends)
    assert all(int(start)-int(end)==180 for (_,end),(_,start) in zip(ends,starts[1:])), (starts,ends)
    completed=re.search(r"^kh: route: all \d+ steps done at game frame (\d+) ",log,re.MULTILINE)
    assert completed and int(completed[1])-int(ends[-1][1])>=180, "The replay did not wait at the final result"
    print(f"CPU Match ({watch_label} vs {second_watch_label}) auto-advanced {watch_rounds} rounds and stopped at the final score")
    sys.exit(0)
if watch_counter:
    first=log.split(entry_marker)[1]
    attempts=[tuple(map(int,m)) for m in re.findall(r"^arena CPU counter try side=(\d) opened=(\d+) frame=(\d+) distance=",first,re.MULTILINE)]
    assert len({(side,opened) for side,opened,_ in attempts})==len(attempts), attempts
    assert all(opened<frame<opened+60 for _,opened,frame in attempts), attempts
    landed=[tuple(map(int,m)) for m in re.findall(r"^arena CPU counter landed side=(\d) kind=(\d) damage=(\d+) frame=(\d+) delay=(\d+)$",
                                                first,re.MULTILINE)]
    for kind,defense in ((1,"guard blocked"),(2,"reversal avoided hit")):
        openings={tuple(map(int,m)) for m in re.findall(rf"^arena {defense} side=(\d) frame=(\d+)$",first,re.MULTILINE)}
        counters=[(side,opened,frame) for side,opened,frame in attempts if (side,opened) in openings]
        landed_sides={side for side,cue,damage,frame,delay in landed
                      if cue==kind and damage>0 and (side,frame-delay) in openings}
        assert {side for side,_,_ in counters}|landed_sides=={0,1}, (defense,counters,landed_sides)
        assert landed_sides, (defense,landed)
    if watch_pair==["Hooded Riku","KH2 Riku"]:
        reversals=list(map(int,re.findall(r"^arena reversal side=0 frame=(\d+)$",first,re.MULTILINE)))
        confirmed=set(map(int,re.findall(r"^arena reversal avoided hit side=0 frame=(\d+)$",first,re.MULTILINE)))
        delays=[frame-start for side,opened,frame in attempts if side==0 and opened in confirmed
                for start in reversals if start<=opened<start+12]
        assert any(12<=delay<24 for delay in delays), ("Hooded Riku waited for Reversal to rearm",delays)
    print("Both CPUs followed up after confirmed Guards and Reversals, and landed counters from both defenses")
if watch and (watch_hp!=120 or watch_difficulty or second_ai_steps):
    matches=log.split(entry_marker)[1:]
    expected_rounds=[1] if render else [*range(1,watch_rounds+1),1]
    assert [int(r) for r in re.findall(r"^arena round (\d+) started ",log,re.MULTILINE)]==expected_rounds
    assert len(matches)==len(expected_rounds), "A round did not start at the selected HP"
    for segment in matches if render else matches[:-1]:
        assert re.search(r"^arena damage target=[01] amount=[1-9]\d* ",segment,re.MULTILINE)
    if watch_master and not mixed_watch_ai and watch_pair==["Roxas","Roxas"] and not render:
        defenses=[int(frame) for frame in re.findall(r"^arena (?:guard|reversal) side=0 frame=(\d+)$",
                                                     matches[0],re.MULTILINE)]
        contacts=[int(frame) for frame in re.findall(r"^arena (?:guard blocked|reversal avoided hit) side=0 frame=(\d+)$",
                                                     matches[0],re.MULTILINE)]
        assert any(24<=b-a<32 and any(b<=hit<b+12 for hit in contacts)
                   for a,b in zip(defenses,defenses[1:])), "Master missed the fast follow-up"
    if watch_master and not mixed_watch_ai and not watch_pair and not watch_kairi and not venue:
        counters=re.findall(r"^arena CPU counter try side=\d opened=\d+ frame=\d+ distance=([\d.]+)$",
                            matches[0],re.MULTILINE)
        assert counters and all(float(distance)<=135 for distance in counters), counters
    if watch_master and not mixed_watch_ai and watch_hp==80 and not render:
        if watch_pair==["Kairi","Riku"]:
            motions=re.split(r"^arena spar motion side=0 slot=(\d+) frame=\d+ .*\n",matches[0],flags=re.MULTILINE)
            assert any(slot=="612" and "arena guard blocked side=1 " in exchange
                       for slot,exchange in zip(motions[1::2],motions[2::2])), \
                "Master Riku's Guard never caught Kairi's slower slash"
        if watch_pair==["Xion","Roxas"]:
            deferred=list(map(int,re.findall(r"^arena CPU defers counter side=1 frame=(\d+)$",matches[0],re.MULTILINE)))
            blocks=set(map(int,re.findall(r"^arena guard blocked side=1 frame=(\d+)$",matches[0],re.MULTILINE)))
            avoided=set(map(int,re.findall(r"^arena reversal avoided hit side=1 frame=(\d+)$",matches[0],re.MULTILINE)))
            tried=set(map(int,re.findall(r"^arena CPU counter try side=1 opened=(\d+) ",matches[0],re.MULTILINE)))
            assert any(0<=opened-frame<window for contacts,window in ((blocks,8),(avoided,12))
                       for opened in contacts & tried for frame in deferred), \
                "Master did not defend against Xion's follow-up and try a counter"
            landed={int(frame)-int(delay) for frame,delay in re.findall(
                r"^arena CPU counter landed side=1 kind=1 damage=[1-9]\d* frame=(\d+) delay=(\d+)$",matches[0],re.MULTILINE)}
            assert blocks & (tried | landed), "Master did not follow up a confirmed Guard"
        if watch_pair==["Axel","Roxas"]:
            attempted={int(frame) for frame in re.findall(r"^arena CPU recovery punish side=1 frame=(\d+)$",
                                                           matches[0],re.MULTILINE)}
            dispatched={int(frame) for frame in re.findall(r"^duel requested atk_combo_g tick=(\d+) ",
                                                           matches[0],re.MULTILINE)}
            started=[int(frame) for frame in re.findall(r"^arena spar motion side=1 slot=20[123] frame=(\d+) distance=",
                                                         matches[0],re.MULTILINE)]
            assert any(1<=motion-request<=8 for request in attempted & dispatched for motion in started), \
                "Master did not start a recovery punish"
    if watch_difficulty or second_ai_steps>1:
        for technique in ("light dash","guard","reversal"):
            assert re.search(rf"^arena {technique} side=[01] ",log,re.MULTILINE), technique
        if not render:
            assert "arena CPU counter try side=" in log
        if watch_expert and not mixed_watch_ai and watch_set and watch_hp==80:
            for index, segment in enumerate(matches):
                for side in (0,1):
                    defense=re.search(rf"^arena (guard|reversal) side={side} ",segment,re.MULTILINE)
                    expected="reversal" if (index+side)%2 else "guard"
                    assert defense and defense[1]==expected, (index,side,defense,expected)
            opening=re.search(r"^arena guard blocked side=0 frame=(\d+)$",matches[0],re.MULTILINE)
            assert opening, "Roxas did not confirm the opening Guard"
            counter=re.search(rf"^arena CPU counter try side=0 opened={opening[1]} frame=(\d+) distance=",matches[0],re.MULTILINE)
            assert counter, "Roxas did not try to punish the opening Guard"
            attempted=int(counter[1])
            started=re.search(rf"^arena CPU buffered counter started opened={opening[1]} frame=(\d+)$",
                              matches[0],re.MULTILINE)
            assert started and attempted<int(started[1])<int(opening[1])+60, "Native recoil swallowed the counter"
            for kind in (1,2):
                assert re.search(rf"^arena CPU counter landed side=[01] kind={kind} damage=[1-9]\d* ",log,re.MULTILINE)
    print(f"CPU Match ({watch_label} vs {second_watch_label}) verified {len(matches)} starts at {watch_hp} HP per fighter")
    sys.exit(0)
for side in (0,1):
    assert f"arena spar motion side={side}" in log
    assert re.search(rf"arena damage target={side} amount=[1-9]\d*",log)
assert "SettingMenu" not in log.split("arena round 1 started",1)[1]
if watch:
    matches=log.split(entry_marker)
    first=matches[1]
    assert "practice reset positions" not in first, "The spectator reset the fighters"
    if watch_camera:
        events=re.findall(r"^arena host lock (on|off)\b",first,re.MULTILINE)
        assert events[:3]==["on","off","on"], events
        assert re.search(r"^arena host lock on target=([89a-f][\da-f]+) camera=\1 reticle=1$",first,re.MULTILINE)
        followed=re.findall(r"^arena spectator follows fighter ([12])$",log,re.MULTILINE)
        assert followed==["2","1"], followed
        if not render:
            assert "arena host lock off" in first and "arena host lock on" in matches[-1]
            print("The spectator camera tracked the opponent, toggled with R1 and resumed on rematch")
    if watch_input:
        input_rematch=watch_camera and not render
        input_round=matches[-1] if input_rematch else first
        events=re.findall(r"^arena leave (prompt|cancelled|confirmed)$",input_round,re.MULTILINE)
        expected=["prompt","cancelled","prompt","confirmed"] if input_rematch else ["prompt","cancelled"]
        assert events==expected, events
    for line in first.splitlines():
        if line.startswith("duel requested atk_combo_"):
            assert " prior_combo=0 " in line, f"CPU restarted an active native string: {line}"
    for side in (0,1):
        assert re.search(rf"arena damage target={side} amount=[1-9]\d*",first)
    for technique in ("light dash","guard","reversal"):
        for side in (0,1):
            assert re.search(rf"^arena {technique} side={side} ",first,re.MULTILINE), (technique,side)
    if watch_set:
        assert len(matches)==watch_rounds+2, len(matches)-1
        assert re.findall(r"^arena round (\d+) started ",log,re.MULTILINE)==[
            *(str(round_id) for round_id in range(1,watch_rounds+1)),"1"]
        score=[0,0]
        for round_id,segment in enumerate(matches[1:-1],1):
            assert f"arena clock round={round_id}/{watch_rounds} time=60 you={score[0]} foe={score[1]} " in segment
            result,home,away=map(int,re.search(
                rf"^arena round {round_id} finished result=(\d+) hp=\d+,\d+ score=(\d+),(\d+) ",
                segment,re.MULTILINE).groups())
            if result in (2,3):
                score[result-2]+=1
            assert score==[home,away], (round_id,score,home,away)
        assert f"arena clock round=1/{watch_rounds} time=60 you=0 foe=0 " in matches[-1]
        print(f"{watch_rounds} CPU rounds carried the score forward, then restored 120 HP and zero score for the rematch")
        sys.exit(0)
    if watch_camera and render:
        print("Rendered the camera toggles and live combat from both fighters")
        sys.exit(0)
    if not watch_pair and not watch_kairi and (venue=="struggle" or (not venue and not watch_camera and not watch_input)):
        slot=0
        defended_finisher=False
        for line in first.splitlines():
            move=re.match(r"^arena spar motion side=0 slot=(\d+) ",line)
            if move:
                slot=int(move[1])
            if slot==620 and line.startswith(("arena guard blocked side=1 ","arena reversal avoided hit side=1 ")):
                defended_finisher=True
                break
        assert defended_finisher, f"{pair}: Fighter 2 never defended the native ground finisher"
        assert "arena guard blocked side=1 " in first, f"{pair}: Fighter 2 never confirmed a Guard"
    if watch_pair==["Roxas","Roxas"] and not (venue or render or watch_camera or watch_input):
        rolls=[int(frame) for frame in re.findall(r"^arena reversal side=1 frame=(\d+)$",first,re.MULTILINE)]
        confirmed={int(frame) for frame in re.findall(r"^arena reversal avoided hit side=1 frame=(\d+)$",first,re.MULTILINE)}
        attacks={int(frame) for frame in re.findall(r"^duel requested atk_combo_g tick=(\d+) .* prior_combo=0 ",first,re.MULTILINE)}
        attempts=[tuple(map(int,m)) for m in re.findall(
            r"^arena CPU counter try side=1 opened=(\d+) frame=(\d+) distance=",first,re.MULTILINE)]
        early={opened for opened,attack in attempts if opened in confirmed and attack in attacks and
               any(start<=opened<start+12 and 12<=attack-start<24 for start in rolls)}
        assert early, "Fighter 2 waited for Reversal to recharge before attacking"
        hits=re.findall(r"^arena CPU counter landed side=1 kind=2 damage=[1-9]\d* frame=(\d+) delay=(\d+)$",first,re.MULTILINE)
        assert any(int(frame)-int(delay) in early for frame,delay in hits), "An early Reversal follow-up never landed"
        print("Fighter 2 started a native follow-up during Reversal recharge and landed a counter")
    if watch_pair:
        if hooded_interrupt:
            attack=hit=-1
            followups=0
            for line in first.splitlines():
                if start:=re.match(r"^roster motion bank=[0-5] frame=(\d+) ",line):
                    attack=int(start[1])
                if strike:=re.match(r"^arena strike side=([01]) motion=\d+ frame=(\d+)$",line):
                    side,frame=map(int,strike.groups())
                    if side==1:
                        hit=frame
                    elif hit>=0:
                        assert attack>=hit, (f"Interrupted swing from {attack} hit at {frame}",hit)
                        followups+=1
            assert followups, "Hooded Riku never landed a fresh attack after recovery"
            print("Hooded Riku landed fresh attacks after knockback and never hit with an interrupted swing")
        if "Hooded Riku" in watch_pair:
            for side,fighter in enumerate(watch_pair):
                if fighter=="Hooded Riku":
                    assert f"roster hit fighter=N_EX940_BTL side={side}" in first
        if not render:
            assert len(matches)==3 and "arena round 1 started" in matches[2]
        print(f"{pair} both landed hits and used Light Dash, Guard and Reversal in {venue_name}")
        sys.exit(0)
    if venue:
        look=5 if watch_kairi=="host" else 1
        assert f"arena depart role=host place={area:02x}{world:02x} look={look}" in log
        peer="MP_KAIRI_RTN" if watch_kairi=="guest" else "HM_ROX_RTN"
        actors=re.findall(rf"^kh: route names .*\[P_EX100 .*\[{peer} .*",first,re.MULTILINE)
        assert actors
        if cleared_map:
            assert not any(re.search(r"\[[MB]_",line) for line in actors), "Campaign enemies entered the duel"
        if not render:
            assert len(matches)==3 and "arena round 1 started" in matches[2]
        print(f"{pair} used Light Dash, Guard and Reversal and both landed hits in {venue_name}")
        sys.exit(0)
    for defense in ("guard blocked", "reversal avoided hit"):
        for side in (0,1):
            assert re.search(rf"^arena {defense} side={side} ",first,re.MULTILINE), (defense,side)
    assert re.search(r"^kh: route names .*\[P_EX100 .*\[MP_AXEL_RTN ",log,re.MULTILINE)
    if render:
        for side,moves in enumerate(aerial_moves):
            assert re.search(rf"^arena spar motion side={side} slot=(?:{moves}) ",first,re.MULTILINE), side
        print("Rendered both CPUs using aerial attacks, Light Dash, Guard and Reversal")
    else:
        for side in (0,1):
            assert aerial_hit(side,first), (side,"No aerial hit after a CPU-initiated jump or aerial attack")
        if not watch_input:
            for kind in (1,2):
                assert re.search(rf"^arena CPU counter landed side=[01] kind={kind} damage=[1-9]\d* ",first,re.MULTILINE)
        assert len(matches)==3 and "arena round 1 started" in matches[2], "The rematch did not start at full HP"
        result=re.search(r"^arena round 1 finished result=[234] hp=(\d+),(\d+)",first,re.MULTILINE)
        assert result and max(map(int,result.groups()))<=60, "One CPU ran away with the match"
        if watch_input:
            assert "arena leave confirmed" in matches[2] and "`@wait title-menu timeout 300` met" in matches[2]
            print("Spectator could cancel or return to title without resetting the fighters or opening camp")
        print("Both CPUs landed aerial attacks, used Light Dash, Guard and Reversal, and rematched at full HP")
elif "--close" in sys.argv:
    assert re.search(r"^kh: route names .*\[P_EX020 .*\[B_EX110 ",log,re.MULTILINE)
    guard=re.search(r"arena spar input=Guard frame=(\d+)",log)
    assert guard and f"arena spar motion side=0 slot=692 frame={int(guard[1])+1} " in log
    print("Native Guard played and both fighters landed hits with no Settings interruption")
else:
    assert re.search(r"^kh: route names .*\[P_EX020 .*\[B_EX110 ",log,re.MULTILINE)
    assert "arena spar motion side=0 slot=656 " in log
    reversal_frames={int(frame) for frame in re.findall(r"arena spar input=Reversal input frame=(\d+)",log)}
    assert any(int(frame)-1 in reversal_frames for frame in re.findall(
        r"arena spar motion side=0 slot=(?:696|700|704|708|752|756|760|764) frame=(\d+)",log))
    print("Native Light Dash and Reversal played and both fighters landed hits with no Settings interruption")
