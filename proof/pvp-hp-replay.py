"""Replay Arena PvP through the title menu and paired local clients.

Use --station-hud to capture both seats and verify the HP stacks and damage trail.
"""
import errno
import math
import os
import re
import select
import signal
import socket
import struct
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, "/home/alex/work/rmc-coop/net")
from relay import PORT, Relay

job=Path(sys.argv[1]).resolve()
run=Path(sys.argv[2]).resolve()
run.mkdir()
check_udp="--udp" in sys.argv
check_style="--style" in sys.argv
check_reversal="--reversal" in sys.argv
check_counter_feedback="--counter-feedback" in sys.argv
check_reversal_feedback="--reversal-feedback" in sys.argv or check_counter_feedback
check_shadow_counter="--shadow-counter" in sys.argv
check_guard="--guard" in sys.argv
check_dash="--dash" in sys.argv
check_rounds="--rounds" in sys.argv
check_round_mp="--round-mp-reset" in sys.argv
check_round_input="--round-input-release" in sys.argv
check_round_intro="--round-intro" in sys.argv
capture_intro=check_round_intro and "--capture-intro" in sys.argv
rematch_first=next((arg.split("=",1)[1] for arg in sys.argv if arg.startswith("--rematch-first=")),None)
check_next_round="--next-round" in sys.argv
legacy_rematch="--legacy-rematch" in sys.argv
rematch_exit="--rematch-exit" in sys.argv
assert rematch_first in (None,"host","guest") and (not (legacy_rematch or rematch_exit) or rematch_first)
assert not (legacy_rematch and rematch_exit)
assert not check_next_round or (rematch_first and not check_round_intro)
check_station_hud="--station-hud" in sys.argv
check_station=check_station_hud or "--station" in sys.argv
guest_render="--guest-render" in sys.argv and "--headless" not in sys.argv
check_portrait_states="--portrait-states" in sys.argv
assert not check_portrait_states or check_station
check_camera="--camera" in sys.argv
check_guest_lock="--guest-lock" in sys.argv
check_host_lock="--host-lock" in sys.argv
check_jump="--jump" in sys.argv
check_attack_tap="--attack-tap" in sys.argv
check_guest_blizzard="--guest-blizzard" in sys.argv
buffer_blizzard="--buffer-blizzard" in sys.argv
charge_blizzard="--blizzard-charge" in sys.argv
assert not buffer_blizzard or check_guest_blizzard
assert not charge_blizzard or (check_guest_blizzard and not buffer_blizzard)
check_guest_stick="--guest-stick" in sys.argv
check_guest_evade="--guest-evade" in sys.argv
evade_attack_tap="--evade-attack-tap" in sys.argv
assert not evade_attack_tap or check_guest_evade
check_guest_light_recovery="--guest-light-hit-recovery" in sys.argv
check_guest_recovery="--guest-hit-recovery" in sys.argv or check_guest_light_recovery
check_host_recovery="--host-hit-recovery" in sys.argv
check_early_attack_tap="--early-attack-tap" in sys.argv
check_hooded_dash_tap="--hooded-dash-tap" in sys.argv
check_hooded_host_tap="--hooded-host-tap" in sys.argv
hooded_special_tap="--hooded-special-tap" in sys.argv
check_hooded_recovery_tap="--hooded-recovery-tap" in sys.argv
check_native_host_tap="--native-host-tap" in sys.argv
check_dash_attack_tap="--dash-attack-tap" in sys.argv
buffer_taps=check_attack_tap or check_early_attack_tap or check_hooded_dash_tap or check_dash_attack_tap or evade_attack_tap
check_motion="--live-motion" in sys.argv
legacy_motion="--legacy-motion" in sys.argv
legacy_clock="--legacy-clock" in sys.argv
assert not check_guest_stick or (check_station and not legacy_motion)
disconnect=next((arg.split("=",1)[1] for arg in sys.argv[3:] if arg.startswith("--disconnect=")),None)
assert disconnect in (None,"host","guest")
gap_role=next((arg.split("=",1)[1] for arg in sys.argv[3:] if arg.startswith("--gap=")),None)
assert gap_role in (None,"host","guest") and not (disconnect and gap_role)
sparse_host="--sparse-host-snapshots" in sys.argv
air_gap="--air-gap" in sys.argv
assert not air_gap or (gap_role and not check_jump and not check_station)
leave_role=next((arg.split("=",1)[1] for arg in sys.argv[3:] if arg.startswith("--leave=")),None)
result_leave=next((arg.split("=",1)[1] for arg in sys.argv[3:] if arg.startswith("--leave-after-round=")),None)
loading_leave=next((arg.split("=",1)[1] for arg in sys.argv[3:] if arg.startswith("--leave-before-round=")),None)
assert sum(role is not None for role in (leave_role,result_leave,loading_leave))<=1
leave_role=result_leave or loading_leave or leave_role
assert leave_role in (None,"host","guest") and not (leave_role and disconnect)
check_stage_exit=leave_role=="host" and not result_leave and not loading_leave and not check_station
check_rounds=check_rounds or result_leave is not None
retry_join="--retry-join" in sys.argv
stall_start="--stall-start" in sys.argv
drop_quick_input="--drop-quick-input" in sys.argv
delay_first_guard="--delay-first-guard" in sys.argv
assert not delay_first_guard or (check_guard and drop_quick_input)
swap_station="--swap" in sys.argv
axel_mirror="--axel-mirror" in sys.argv
kairi=next((arg.split("=",1)[1] for arg in sys.argv if arg.startswith("--kairi=")),None)
assert kairi is None or (check_station and kairi in ("host","guest"))
check_cure="--cure" in sys.argv
check_potion="--potion" in sys.argv
potion_rematch="--potion-rematch" in sys.argv
check_heal=check_cure or check_potion
assert not (check_cure and check_potion) and (not check_heal or kairi=="host")
assert not potion_rematch or check_potion
spell_gap="--spell-gap" in sys.argv
item_gap="--item-gap" in sys.argv
assert not (spell_gap and item_gap)
assert not (spell_gap or item_gap) or (gap_role=="guest" and kairi=="host" and not (air_gap or check_heal))
riku=next((arg.split("=",1)[1] for arg in sys.argv if arg.startswith("--riku=")),None)
assert riku is None or (check_station and riku in ("host","guest") and riku!=kairi)
assert not check_guest_blizzard or (kairi=="guest" and riku=="host" and not legacy_clock)
kh2_riku=next((arg.split("=",1)[1] for arg in sys.argv if arg.startswith("--kh2-riku=")),None)
assert kh2_riku is None or (check_station and kh2_riku in ("host","guest") and kh2_riku not in (riku,kairi))
hooded_riku=next((arg.split("=",1)[1] for arg in sys.argv if arg.startswith("--hooded-riku=")),None)
assert hooded_riku is None or (check_station and hooded_riku in ("host","guest") and hooded_riku not in (riku,kairi,kh2_riku))
hooded_side={"host":0,"guest":1}.get(hooded_riku)
assert not check_hooded_dash_tap or (hooded_side==1 and not check_attack_tap)
assert not check_hooded_host_tap or (hooded_side==0 and not buffer_taps)
assert not hooded_special_tap or (check_hooded_host_tap or check_hooded_dash_tap)
assert not check_hooded_recovery_tap or (hooded_side==0 and not check_hooded_host_tap)
assert not check_native_host_tap or (not check_station and not buffer_taps)
assert not check_dash_attack_tap or (hooded_side is None and not check_attack_tap)
assert not check_early_attack_tap or (not check_attack_tap and hooded_side in (None,1) and
                                     not check_dash_attack_tap and not check_hooded_dash_tap)
dark_riku=next((arg.split("=",1)[1] for arg in sys.argv if arg.startswith("--dark-riku=")),None)
assert dark_riku is None or (check_station and dark_riku in ("host","guest") and dark_riku not in (riku,kairi,kh2_riku,hooded_riku))
assert not check_shadow_counter or dark_riku
dark_side={"host":0,"guest":1}.get(dark_riku)
kairi_tech=kairi=="host" and not check_rounds and (check_dash or check_guard or check_reversal)
station_host=7 if dark_riku=="host" else 6 if hooded_riku=="host" else 5 if kh2_riku=="host" else 4 if riku=="host" else 3 if kairi=="host" else 2 if swap_station else 1
station_guest=7 if dark_riku=="guest" else 6 if hooded_riku=="guest" else 5 if kh2_riku=="guest" else 4 if riku=="guest" else 3 if kairi=="guest" else 1 if swap_station else 2
if axel_mirror:
    assert check_station and not swap_station and not any((kairi,riku,kh2_riku,hooded_riku,dark_riku))
    station_host=station_guest=2
work=Path("/home/alex/work")
start=(work/"rmc-kairi/proof/practice.route").read_text().split("@select title-choice 3")[0]
start+="@select title-choice 3\n"
def press(button):
    return f"+1 +3 {button}\n@wait frames 9\n"
lock_cycle="+1 +12 RB\n@wait frames 20\n@expect lock-on\n@wait frames 14\n@expect lock-on\n"+press("RB")+"@expect not lock-on\n"
def pick(index):
    return press("B")+press("DPAD_RIGHT")*index+press("B")
setup=start+press("A")+press("DPAD_DOWN")+press("B")
host_or_join=press("DPAD_UP")+press("B")
rules=press("DPAD_DOWN")*2+press("B")
if check_round_intro or check_next_round or potion_rematch:
    rules+=press("B")+press("DPAD_DOWN")*3+press("B")
elif rematch_first or check_portrait_states:
    rules+=press("DPAD_DOWN")*3+press("B")  # One round, 40 HP, 30 seconds
elif check_rounds or check_round_mp or check_round_input:
    rules+=press("B")+press("DPAD_DOWN")*3+press("B")  # Two rounds, 40 HP, 30 seconds
else:
    rules+=press("DPAD_DOWN")+press("B")*2+press("DPAD_DOWN")+press("B")*2+press("DPAD_DOWN")+press("B")
field=f"@wait field timeout 5500\n@expect world 2\n@expect area {8 if check_station else 4}\n"
def reversal_exchange(defend):
    approach="@wait frames 16\n"+press("LT+B")+"@wait frames 90\n"
    action="@wait frames 11\n"+press("RT+X") if defend else press("B")
    if check_counter_feedback and defend:
        action+="@wait frames 8\n@press B until frames 72 every 12 hold 4 timeout 120\n"
    return approach+action+"@wait frames 130\n"
def shadow_exchange(role):
    approach="@wait frames 16\n"+press("LT+B")
    if role!=dark_riku:
        if role=="host":
            approach+=("@wait frames 30\n@goto object MP_RIKU_DARK_RTN radius 70 stall 140 timeout 240\n"
                       +press("RB")+"@expect lock-on\n@wait frames 52\n")
        else:
            approach+="@wait frames 90\n"
        return approach+press("B")+"@wait frames 265\n"
    windup="@wait arena-opponent-windup timeout 220\n"
    action=windup
    if role=="guest":
        # Let the mirrored swing close before the sidestep moves Dark Riku out of reach.
        action+="@wait frames 12\n"
    action+=press("RT+X")
    if role=="host":
        # The companion follows its opener with a second swing. Guard it to keep the charge.
        action+=windup+press("LB+X")
    return approach+action+"@press B until frames 68 every 12 hold 4 timeout 125\n@wait frames 120\n"
leave_lost_match="@wait frames 875\n"+press("B")+"@expect field\n"+press("A")+"@wait title-screen timeout 900\n"
leave_arena="@wait frames 140\n"+press("START")+press("B")+"@wait title-screen timeout 900\n"+press("A")+"@wait title-menu timeout 300\n"
def leave_route(role):
    if not result_leave:
        return leave_arena if role==leave_role else leave_lost_match
    # Let the first round time out, then try Confirm on the remaining seat before going back.
    before="@wait frames 2500\n" if role==leave_role else "@wait frames 2850\n"+press("B")
    return before+press("A")+"@wait title-screen timeout 900\n"
def rematch_route(role):
    first=role==rematch_first
    route="@wait arena-result timeout 2250\n+2 +4 B\n"
    route+=f"@wait frames {30 if first else 200}\n"
    if rematch_exit and not first:
        return route+press("A")+"@wait title-screen timeout 900\n"
    route+=press("B")+f"@wait frames {375 if first else 185}\n"
    return route+(press("B")+press("A")+"@wait title-screen timeout 900\n" if rematch_exit else "")
advance_for_items=("@wait arena-result timeout 2600\n@wait frames 16\n"+press("B")+
                   "@wait not arena-result timeout 700\n")*2+"@wait frames 250\n" if potion_rematch else ""
def intro_route(role):
    stick=32767 if role=="host" else -32767
    opening=f"+1 +220 B {stick} 0\n@wait frames 235\n"
    if capture_intro:
        return opening+f"@wait frames {650 if role=='host' else 70}\n"
    if role=="host": opening+="@goto object HM_ROX_RTN radius 105 stall 300 timeout 800\n"
    # Allow two complete sets even when all four rounds use the full clock.
    frames=4*(180+30*60+45)
    return opening+f"@press B until frames {frames} every 14 hold 4 timeout {frames+130}\n@wait frames 70\n"
station=pick(station_host)+press("DPAD_DOWN")+press("B")*3+press("DPAD_UP") if check_station else ""
host=setup+station+rules+host_or_join+press("B")+press("DPAD_DOWN")+press("B")+field
if "host" in (kairi,riku,kh2_riku,hooded_riku,dark_riku):
    host+="@expect not command-has 4\n"
if check_dash:
    host+="@wait frames 8\n+1 +30 LT+B\n@wait frames 75\n"
# Let the opening movement settle before measuring the sidestep angle.
reversal_settle=145 if kh2_riku=="host" or hooded_riku=="host" else 40
reversal=f"@wait frames {reversal_settle}\n+1 +36 RT+X\n@wait frames 55\n" if check_reversal else ""
host+=reversal
if check_guard:
    host+="@wait frames 40\n+1 +36 LB+X\n@wait frames 55\n"
opponent={1:"N_PO010_RTN",2:"MP_AXEL_RTN",3:"MP_KAIRI_RTN",4:"MP_RIKU_RTN",5:"MP_RIKU_KH2_RTN",
          6:"AG_N_EX940_BTL",7:"MP_RIKU_DARK_RTN"}[station_guest] if check_station else "HM_ROX_RTN"
if check_jump:
    host+=f"@goto object {opponent} radius 100 stall 300 timeout 800\n@wait frames 175\n"
elif check_host_lock:
    host+="@wait frames 22\n"+lock_cycle+"@wait frames 35\n"
else:
    host+="@wait frames 100\n"
duration=4100 if check_rounds else 330
short_dash_approach=check_dash and not (check_station or check_jump or air_gap or check_rounds)
dash_style_exchange=check_style and short_dash_approach
style_settle=360 if dash_style_exchange else 175
if dash_style_exchange:
    # Give each fighter an open turn to land hits after the techniques.
    approach=f"@goto object {opponent} radius 88 stall 300 timeout 800\n"
    host+=press("RB")+"@expect lock-on\n"+approach
    host+="@press B until hits 1 every 14 hold 4 timeout 180\n@wait frames 85\n"
    host+=approach+"@wait frames 470\n"
elif not check_station_hud and (kairi_tech or (hooded_side==1 and not check_rounds)):
    # Sidesteps and knockback can carry the opponent beyond the starting reach.
    host+=(f"@goto object {opponent} radius 88 stall 300 timeout 800\n"
           "@press B until frames 110 every 14 hold 4 timeout 240\n")*3
elif check_station and not check_rounds:
    # Reacquire range after knockback and wait for the guest's reply before exiting.
    if check_station_hud:
        host+=press("RB")+"@expect lock-on\n"
    host+=(f"@goto object {opponent} radius 88 stall 300 timeout 800\n"
           "@press B until frames 90 every 14 hold 4 timeout 220\n")*(2 if check_station_hud else 3)
    if check_station_hud:
        host+=f"@goto object {opponent} radius 88 until hp-below-max stall 300 timeout 800\n"
    host+="@wait hp-below-max timeout 1800\n"
    if check_station_hud:
        # Hold after the exchange to capture the trail clearing on both HUDs.
        host+="@wait frames 100\n"
else:
    approach=f"@goto object {opponent} radius {120 if check_dash or check_rounds or check_station else 92} stall 300 timeout 800\n"
    if (kh2_riku=="host" and check_reversal) or hooded_riku=="host":
        host+=approach+"@wait frames 110\n"+approach
    else:
        host+=approach+"@wait frames 52\n"
    host+=f"@press B until frames {duration} every 14 hold 4 timeout {duration+130}\n"
host+="@wait frames 55\n"
if check_style:
    host+=f"@wait frames {style_settle}\n"
if check_attack_tap or check_early_attack_tap:
    host=host.split(field)[0]+field+f"@goto object {opponent} radius 95 stall 300 timeout 800\n@wait frames 395\n"
if check_hooded_dash_tap:
    host=host.split(field)[0]+field+f"@goto object {opponent} radius 650 stall 300 timeout 800\n@wait frames 575\n"
hooded_followup="RT+B" if hooded_special_tap else "B"
if check_hooded_host_tap:
    close_for_special=f"@goto object {opponent} radius 84 stall 300 timeout 800\n" if hooded_special_tap else ""
    host=host.split(field)[0]+field+("@wait frames 35\n+1 +1 LT+B\n@wait frames 3\n+1 +1 B\n@wait frames 26\n+1 +1 B\n"
                                   f"@wait frames 22\n+1 +1 B\n@wait frames 201\n{close_for_special}"
                                   f"+1 +1 RT+X\n@wait frames 2\n+1 +1 {hooded_followup}\n"
                                   "@wait frames 120\n")
if check_native_host_tap:
    host=host.split(field)[0]+field+("@wait frames 34\n+1 +1 LT+B\n@wait frames 1\n+1 +1 B\n@wait frames 125\n"
                                   "+1 +1 RT+X\n@wait frames 2\n+1 +1 B\n@wait frames 110\n"
                                   "+1 +1 B\n@wait frames 4\n+1 +1 B\n@wait frames 135\n"
                                   "+1 +1 B\n@wait frames 22\n+1 +1 B\n@wait frames 120\n")
if check_dash_attack_tap:
    host=host.split(field)[0]+field+"@wait frames 340\n"
if check_reversal_feedback:
    host=host.split(field)[0]+field+reversal_exchange(False)
if check_shadow_counter:
    host=host.split(field)[0]+field+shadow_exchange("host")
if disconnect:
    host=host.split(field)[0]+field+leave_lost_match
if leave_role:
    host=host.split(field)[0]+field
    if check_stage_exit:
        host+="@wait frames 30\n+1 +145 - 0 -32767\n@wait frames 20\n@expect area 4\n"
    host+=leave_route("host")
leave_stalled_start="@wait frames 1350\n"+press("A")+"@wait title-screen timeout 900\n"
if stall_start:
    host=host.split(field)[0]+field+leave_stalled_start
if check_round_mp:
    magic="@select command-row 1\n"+press("B")+"@wait command-depth 2 timeout 150\n"
    advance="@press B until frames 400 every 14 hold 4 timeout 530\n@expect not mp-below-max\n"
    host=host.split(field)[0]+field+"@wait frames 70\n@expect not mp-below-max\n"
    host+=magic+"@select command-id 119\n"+press("B")+"@wait mp-below-max timeout 180\n"
    host+="@wait frames 1500\n@expect mp-below-max\n"+advance
    host+="@wait frames 960\n"+magic+"@select command-id 52\n"+press("B")
    host+="@wait command-depth 3 timeout 150\n"+press("B")+"@wait mp-at-most 0 timeout 180\n"
    host+="@wait frames 470\n@expect mp-below-max\n"+advance
if check_round_input:
    host=host.split(field)[0]+field+"@wait frames 1940\n+1 +110 B\n@wait frames 18\n"
    host+="+1 +32 B\n@wait frames 130\n"
if rematch_first:
    host=host.split(field)[0]+field+rematch_route("host")
if check_round_intro:
    host=host.split(field)[0]+field+intro_route("host")
if check_portrait_states:
    host=host.split(field)[0]+field+"@wait frames 30\n"
    radius=84 if hooded_riku=="host" else 90
    approach=f"@goto object {opponent} radius {radius} until arena-result stall 220 timeout 450\n"
    if hooded_riku=="host":
        # Approach again after knockback so the smaller hits reach the low-HP threshold.
        host+=(approach+"@press B until frames 125 every 14 hold 4 timeout 210\n@wait frames 35\n")*5
    else:
        host+=approach+"@press B until frames 165 every 14 hold 4 timeout 210\n"
        host+=approach+"@press B until frames 125 every 14 hold 4 timeout 210\n"
    host+="@wait frames 240\n"
if check_guest_blizzard:
    host=host.split(field,1)[0]+field+"@wait frames 22\n"
    radius,wait=(380,2450) if charge_blizzard else (265,780)
    host+=f"@goto object {opponent} radius {radius} stall 300 timeout 800\n@wait frames {wait}\n"
if check_guest_stick:
    host=host.split(field,1)[0]+field+"@wait frames 780\n"
if check_guest_evade:
    host=host.split(field,1)[0]+field+f"@wait frames {1450 if guest_render else 550}\n"
if check_guest_recovery:
    approach=f"@goto object {opponent} radius 100 stall 300 timeout 800\n"
    host=host.split(field,1)[0]+field+"@wait frames 3\n"+press("LT+B")+approach+press("RB")
    host+="@press B until frames 145 every 14 hold 4 timeout 250\n@wait frames 490\n"
if check_hooded_recovery_tap:
    host=host.split(field,1)[0]+field+f"@goto object {opponent} radius 88 stall 360 timeout 900\n"
    host+="@wait hp-below-max timeout 780\n@wait frames 65\n+1 +1 B\n@wait frames 230\n"
elif check_host_recovery:
    host=host.split(field,1)[0]+field+f"@goto object {opponent} radius 85 stall 300 timeout 800\n"
    host+="@wait hp-below-max timeout 900\n+1 +1 LB+X\n@wait frames 5\n+1 +1 B\n@wait frames 220\n"
    host+=press("LB+X")+"@wait frames 180\n"
if check_heal:
    host=host.split(field,1)[0]+field+f"@goto object {opponent} radius 87 stall 300 timeout 800\n"
    host+="@wait hp-below-max timeout 780\n@wait frames 110\n"
    row,command=(2,23) if check_potion else (1,52)
    host+=f"@select command-row {row}\n"+press("B")+"@wait command-depth 2 timeout 150\n"
    host+=f"@select command-id {command}\n"+press("B")+"@wait command-depth 3 timeout 150\n"+press("B")
    host+="@wait item-heal timeout 180\n" if check_potion else "@wait mp-at-most 0 timeout 180\n"
    host+="@wait not hp-below-max timeout 120\n@wait frames 125\n"+advance_for_items
elif spell_gap or item_gap:
    fire="@select command-row 1\n"+press("B")+"@wait command-depth 2 timeout 150\n"
    fire+="@select command-id 119\n"+press("B")
    host=host.split(field,1)[0]+field
    if item_gap:
        ether="@select command-row 2\n"+press("B")+"@wait command-depth 2 timeout 120\n"
        ether+="@select command-id 21\n"+press("B")+"@wait command-depth 3 timeout 120\n"
        host+="@wait frames 110\n"+fire+"@wait mp-below-max timeout 180\n@wait frames 90\n"
        host+=ether+"+1 +1 B\n@wait frames 10\n@wait frames 230\n@expect mp-below-max\n"
        host+=ether+press("B")+"@wait item-heal timeout 180\n@expect not mp-below-max\n@wait frames 55\n"
    else:
        host+="@wait frames 24\n"+f"@goto object {opponent} radius 440 stall 300 timeout 800\n"
        host+=press("RB")+"@expect lock-on\n"+fire+"@wait mp-below-max timeout 180\n@wait frames 190\n"
        host+=f"@goto object {opponent} radius 140 stall 300 timeout 800\n"+fire+"@wait frames 175\n"
elif air_gap:
    # Let the guest land first, then close the distance again after the knockback.
    approach=f"@goto object {opponent} radius 85 stall 300 timeout 800\n"
    host=host.split(field,1)[0]+field+approach+"@wait frames 175\n"+approach
    host+="@wait hp-below-max timeout 450\n"+approach
    host+="@press B until hits 1 every 14 hold 4 timeout 260\n@wait frames 225\n"
elif gap_role:
    host+="@wait frames 220\n"
def guest(code):
    text=setup+(pick(station_guest) if check_station else "")+host_or_join+press("DPAD_DOWN")+press("B")
    for c in code:
        for row in divmod(int(c,16),4):
            text+=press("DPAD_DOWN")*row+press("B")
    text+=press("DPAD_DOWN")+press("B")
    if retry_join:
        text+="@wait frames 790\n"+press("B")
    text+=field
    if check_heal:
        return text+"@wait frames 500\n"+press("B")+"@wait frames 390\n"+advance_for_items
    if spell_gap:
        return text+"@wait frames 740\n"
    if item_gap:
        return text+"@wait frames 975\n"
    if check_hooded_recovery_tap:
        return text+"@wait frames 510\n"+press("B")+"@wait frames 345\n"
    if check_host_recovery:
        return text+"@wait frames 290\n+1 +1 B\n@wait frames 550\n"
    if check_guest_recovery:
        return text+"@wait frames 760\n"
    if check_guest_evade:
        text+="@wait frames 115\n+1 +1 X\n"
        if evade_attack_tap:
            text+="+5 +5 B\n"
        return text+"@wait frames 280\n"
    if check_guest_stick:
        return text+"@wait frames 200\n+1 +100 - -32767 0\n@wait frames 240\n"
    if check_guest_blizzard:
        if charge_blizzard:
            cast=press("RT+B")
            return (text+"@wait frames 320\n"+(cast+"@wait frames 88\n")*9+"@wait mp-at-most 0 timeout 120\n"
                    +cast+"@wait not mp-below-max timeout 1300\n"+cast+"@wait mp-at-most 88 timeout 160\n@wait frames 95\n")
        text+="@wait frames 280\n"
        text+="+1 +1 B\n@wait frames 11\n+1 +1 RT+B\n+2 +2 LB+X\n" if buffer_blizzard else "+1 +140 RT+B\n"
        text+="@wait mp-below-max timeout 180\n@expect mp-at-most 88\n"
        if buffer_blizzard:
            text+="+1 +1 B\n"
        return text+"@wait frames 440\n"
    if check_portrait_states:
        return text+f"@wait frames {1550 if hooded_riku=='host' else 900}\n"
    if "guest" in (kairi,riku,kh2_riku,hooded_riku,dark_riku):
        text+="@expect not command-has 4\n"
    if rematch_first:
        return text+rematch_route("guest")
    if check_round_intro:
        return text+intro_route("guest")
    if check_round_mp:
        return text+"@wait frames 3670\n"+press("B")+"@wait frames 437\n"
    if check_round_input:
        return text+"@wait frames 1890\n+1 +210 B\n@wait frames 18\n+1 +32 B\n@wait frames 95\n"
    if check_reversal_feedback:
        return text+reversal_exchange(True)
    if check_shadow_counter:
        return text+shadow_exchange("guest")
    if leave_role:
        return text+leave_route("guest")
    if disconnect:
        return text+leave_lost_match
    if stall_start:
        return text+leave_stalled_start
    if check_attack_tap:
        return text+"@wait frames 150\n+1 +1 B\n@wait frames 37\n+1 +1 B\n@wait frames 120\n+1 +24 - -32767 0\n@wait frames 50\n"
    if check_early_attack_tap:
        return text+"@wait frames 150\n+1 +4 B\n@wait frames 2\n+1 +1 B\n@wait frames 120\n+1 +24 - -32767 0\n@wait frames 50\n"
    if check_hooded_dash_tap:
        return text+("@wait frames 80\n+1 +1 LT+B\n@wait frames 4\n+1 +1 B\n@wait frames 25\n+1 +1 B\n"
                     f"@wait frames 22\n+1 +1 B\n@wait frames 201\n+1 +1 RT+X\n@wait frames 2\n+1 +1 {hooded_followup}\n"
                     "@wait frames 30\n"
                     "+1 +24 - -32767 0\n@wait frames 75\n")
    if check_hooded_host_tap:
        return text+f"@wait frames {620 if hooded_special_tap else 460}\n"
    if check_native_host_tap:
        return text+"@wait frames 635\n"
    if check_dash_attack_tap:
        return text+"@wait frames 10\n+1 +1 LT+B\n@wait frames 3\n+1 +1 B\n@wait frames 95\n+1 +24 - -32767 0\n@wait frames 100\n"
    if check_dash:
        text+=f"@wait frames 8\n+1 +{1 if drop_quick_input else 30} LT+B\n@wait frames 112\n"
    text+=reversal
    if check_reversal:
        text+="+1 +1 RT+X\n@wait frames 20\n"
    if check_guard:
        text+="@wait frames 40\n+1 +1 LB+X\n"
        if delay_first_guard:
            text+="@wait frames 74\n+1 +1 LB+X\n"
        text+="@wait frames 90\n"
    duration=4200 if check_rounds else 550 if check_station_hud else 340
    if check_guest_lock:
        text+="@wait frames 35\n"+lock_cycle
    elif air_gap:
        return (text+"@wait frames 150\n+1 +1 A\n@wait frames 10\n+1 +15 B\n@wait frames 170\n"
                "@press B until frames 185 every 14 hold 4 timeout 260\n@wait frames 300\n")
    elif check_jump:
        text+="@wait frames 150\n+1 +1 A\n@wait frames 10\n+1 +15 B\n@wait frames 70\n"
    else:
        text+=f"@wait frames {185 if check_station and not check_rounds and not guest_render else 55}\n"
    # Light Dash already closes the gap. Send enough stick input to verify its
    # acknowledgment, then hold position while the host walks into range.
    walk=6 if short_dash_approach else 68
    text+=f"+1 +{walk} - -32767 0\n@wait frames 20\n"
    if dash_style_exchange:
        text+="@wait frames 185\n"
    if hooded_side==1 and not check_rounds:
        # Give the host a chance to approach after the guest's opening pressure.
        return text+"@press B until frames 160 every 14 hold 4 timeout 290\n@wait frames 500\n"
    settle=450 if check_station and not check_rounds else 90
    if gap_role:
        settle+=220
    text+=f"@press B until frames {duration} every 14 hold 4 timeout {duration+130}\n@wait frames {settle}\n"
    return text+f"@wait frames {style_settle}\n" if check_style else text

games={};links={}; logs={}; readers={}
def launch(role,route):
    root=run/role
    doc=root/"home/Documents"
    doc.mkdir(parents=True)
    for name in ["logos","looks","rmc"]:
        (doc/name).symlink_to(job/"docs"/name)
    (root/"tmp").mkdir()
    (root/"frames").mkdir()
    path=root/"route";path.write_text(route)
    env=dict(os.environ,TMPDIR="/home/alex/work/tmpdir",KH_APP_HOME=str(root/"home"),KH_TMPDIR=str(root/"tmp"),
             KH_EXE=str(job/"fl/pc/kh2fm.exe"),KHNMC_DATA=str(job/"fl/data-full"),
             KHNMC_PKGDIR="/home/alex/work/khnmc-host-assets/pc-out",KHNMC_TEST_CHEAT_LOG="1",
             KHNMC_HD_MODLIST="/home/alex/work/rmc-title/proof/current/modlist.txt",KHNMC_HD_PACKAGES="none",
             KHNMC_ROUTE_END="idle",KHNMC_INPUT_SCRIPT=str(path),
             KHNMC_ROUTE_TRACE="2",KHNMC_GFX="vkd3dw",KHNMC_GFX_DRIVER="lavapipe",KHNMC_SCREEN="800x600",
             LP_NUM_THREADS="3",
             KHNMC_GFX_DUMP=str(root/"frames"),KHNMC_GFX_DUMP_FROM="700",KHNMC_GFX_DUMP_TO="5500",
             KHNMC_GFX_DUMP_EVERY="10",KHNMC_GFX_FRAME_LINE_EVERY="15",KHNMC_CLOCK="frames",KHNMC_FRAME_MS="2",KH_RUN_SECONDS="360",
             LD_LIBRARY_PATH="/tmp/rmc-step2/lib")
    if "--headless" in sys.argv or (guest_render and role=="host"):
        env["KHNMC_GFX"]="null"
    if check_udp:
        for key in ("KHNMC_COOP_FD","KHNMC_COOP_INVITE","KHNMC_COOP_RELAY"):
            env.pop(key,None)
        (doc/"khnmc.conf").write_text("env KHNMC_COOP_RELAY=127.0.0.1\n")
        sock=None
    else:
        sock,links[role]=socket.socketpair(type=socket.SOCK_DGRAM)
        env["KHNMC_COOP_FD"]=str(sock.fileno())
    logs[role]=(root/"run.log").open("w")
    readers[role]=(root/"run.log").open()
    try:
        games[role]=subprocess.Popen([job/"fl/khnmc-iospaths"],cwd=job/"fl",env=env,
            pass_fds=(sock.fileno(),) if sock else (),stdout=logs[role],stderr=subprocess.STDOUT)
    finally:
        if sock:
            sock.close()
relay=Relay(); inputs={}; accepted=set()
udp=None

def send(data,dest):
    if udp is None:
        dest.send(data)
    else:
        udp.sendto(data,dest)

quick_packets={}
early_attack_presses=set()
early_attack_ack=None
quick_drops={}
guest_mp_changes=[]
guest_charge=[]
healing_hp=[]
guest_stick_acks=[]
guest_stick_headings=set()
guest_positions=[]
guest_gait=[]
late_copies=set()
delayed_guard=None
delayed_guard_sent=False
dash_attack_packets={}
dash_attack_release=None
native_host_motion=[]
reversal_positions=[{},{}]
guard_guest_positions=[]
dash_positions=[[],[]]
jump_samples=[]
guest_hit_frame=None
guest_recovered_frame=None
guest_recovery_inputs={}
guest_recovery_attacks=set()
motion_offers=motion_snapshots=0
motion_slots=[set(),set()]
round_attack_ticks=[set(),set()]
first_result_at=None
ready_epochs={}
clock_offers=clock_packets=reversal_feedback_drops=counter_feedback_drops=shadow_feedback_drops=0
rematch_offers=rematch_vote_drops=0
rematch_result_ticks={}
result_epoch=None
result_nonvote_drops=0
intro_packets={}
match_results={}
intro_drops=0
intro_attacks=[]
intro_opened={}
intro_clocks={}
first_shadow_ready_tick=None
first_clock={}
previous_clock_replays=set()
outage_started=None
short_drops=resumed_packets=long_drops=0
gap_clocks=[]
gap_hp=[]
gap_positions=[]
gap_connections={"host":[],"guest":[]}
finished_routes=set()
sparse_tick=None
sparse_drops=0
leave_packets=0
leave_sent_at=None
join_failed=join_retried=False
join_wait_started=None
try:
    if check_udp:
        udp=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
        udp.bind(("127.0.0.1",PORT))
    launch("host",host)
    end=time.monotonic()+330
    while len(finished_routes)<2:
        assert time.monotonic()<end,"pair deadline"
        if retry_join and join_wait_started is not None and not join_retried:
            assert time.monotonic()-join_wait_started<18,"Join did not time out and accept Retry"
        for role,process in list(games.items()):
            for line in readers[role].readlines():
                if re.match(r"^kh: route: all \d+ steps done",line):
                    finished_routes.add(role)
                if gap_role:
                    if role=="host" and outage_started is None:
                        if spell_gap and line.startswith("kh: cheat MP delta=-12 "):
                            outage_started=time.monotonic()
                        # Drop acks so the pause starts between the Ether's queue and application frames.
                        if item_gap and "`@wait frames 10` met" in line:
                            outage_started=time.monotonic()
                    connection=re.match(r"^arena connection (paused|recovering|resumed)",line)
                    if connection:
                        gap_connections[role].append(connection[1])
                code=re.match(r"arena invite ([0-9a-f]{16})",line)
                if code and "guest" not in games:
                    launch("guest",guest(code[1]))
                if disconnect and line.startswith("arena connection lost"):
                    assert outage_started is not None and time.monotonic()-outage_started>=7, role
                if leave_role and line.startswith("arena opponent left"):
                    assert role!=leave_role and leave_sent_at is not None and time.monotonic()-leave_sent_at<3, role
                if retry_join and line.startswith("arena join timed out"):
                    assert role=="guest" and not join_failed and not join_retried
                    join_failed=True
                if retry_join and line.startswith("arena join retry"):
                    assert role=="guest" and join_failed and not join_retried
                    join_retried=True
                if "fatal:" in line.lower():
                    raise RuntimeError(f"{role} {line.strip()}")
            if process.poll() is not None:
                raise RuntimeError(f"{role} exited early with status {process.returncode} while the pair was still replaying")
        if len(finished_routes)==2:
            break
        for sock in select.select([udp] if udp else list(links.values()),[],[],0.02)[0]:
            data,link=sock.recvfrom(128) if udp else (sock.recv(128),sock)
            if udp and data[:2] in (b"H1",b"G1"):
                links["host" if data[0]==ord("H") else "guest"]=link
            dest=relay.route(data,link,time.monotonic())
            if dest:
                if sparse_host and data.startswith(b"H1") and data[32]==1:
                    tick=int.from_bytes(data[22:26],"big")
                    if sparse_tick is not None and tick-sparse_tick<15:
                        sparse_drops+=1
                        continue
                    sparse_tick=tick
                if gap_role:
                    if outage_started is None and data.startswith(b'H1') and data[32]==1:
                        guest_y=struct.unpack_from(">f",data,53)[0]
                        guest_air=int.from_bytes(data[61:65],"big")&(1<<21)
                        if (air_gap and guest_air and guest_y<-30) or (not (air_gap or spell_gap or item_gap) and data[64]<120):
                            outage_started=time.monotonic()
                    if outage_started is not None:
                        elapsed=time.monotonic()-outage_started
                        if data.startswith(b'H1'):
                            if data[32]==5:
                                gap_clocks.append((elapsed,int.from_bytes(data[33:37],"big"),data[42]&1,data[45],
                                                   int.from_bytes(data[22:26],"big")))
                            elif data[32]==1:
                                gap_hp.append((elapsed,data[48],data[64]))
                                gap_positions.append((elapsed,int.from_bytes(data[22:26],"big"),
                                                      struct.unpack_from(">fff",data,33)+struct.unpack_from(">fff",data,49)))
                        if elapsed<1.6 and link==links[gap_role]:
                            short_drops+=1
                            continue
                if leave_role and data[32 if data.startswith(b'H1') else 30]==0xd0:
                    assert link==links[leave_role]
                    leave_packets+=1
                    if leave_packets==1:
                        leave_sent_at=time.monotonic()
                    if leave_packets<=2:
                        continue
                if retry_join and not join_retried:
                    if data.startswith(b'G1') and join_wait_started is None:
                        join_wait_started=time.monotonic()
                    continue
                if (stall_start or loading_leave) and data.startswith(b'G1') and data[30] not in b'012\xd0':
                    continue
                if disconnect:
                    now=time.monotonic()
                    if (data.startswith(b'H1') and data[32]==1 and outage_started is None
                            and struct.unpack_from(">I",data,26)[0]):
                        outage_started=now
                    if outage_started is not None and link==links[disconnect]:
                        elapsed=now-outage_started
                        if elapsed<0.6:
                            short_drops+=1
                            continue
                        if elapsed>=1.2:
                            long_drops+=1
                            continue
                        resumed_packets+=1
                if data.startswith(b'G1'):
                    if data[18:22]==result_epoch and data[30]!=0xd2:
                        result_nonvote_drops+=1
                        continue
                    if check_guest_recovery and guest_hit_frame is not None and data[30:31]==b'.':
                        ack=int.from_bytes(data[26:30],"big")
                        age=ack-guest_hit_frame
                        # Use fresh guest input packets and time the presses against the host's hit pose.
                        presses=[("guard",0,5,ord('G')),("attack",0,8,0xc4)]
                        if guest_recovered_frame is not None:
                            recovered=guest_recovered_frame-guest_hit_frame
                            presses.append(("recovered guard",recovered,recovered+5,ord('G')))
                        for name,first,last,code in presses:
                            if name not in guest_recovery_inputs and first<=age<=last:
                                data=data[:30]+bytes((code,))
                                guest_recovery_inputs[name]=ack
                                break
                    if check_guest_evade and data[30]==ord('E'):
                        continue
                    if data[30]==0xd3 and not check_round_intro:
                        # Preserve the calibrated inputs in replays for the original round start.
                        continue
                    if data[30]==0xd4 and (legacy_rematch or check_round_mp or check_round_input):
                        # These routes exercise a host advancing a round on its own.
                        continue
                    if check_round_intro and data[30] in (ord('F'),0xc4):
                        intro_attacks.append((int.from_bytes(data[18:22],"big"),int.from_bytes(data[26:30],"big")))
                    if data[30]==0xd1:
                        rematch_offers+=1
                        if legacy_rematch:
                            continue
                    elif data[30]==0xd2 and rematch_first and rematch_vote_drops<3:
                        rematch_vote_drops+=1
                        continue
                    if check_guest_stick and 0x80<=data[30]<=0x8f:
                        guest_stick_acks.append(struct.unpack_from(">I",data,26)[0])
                        guest_stick_headings.add(data[30]-0x80)
                    if check_early_attack_tap and data[30]==0xc4:
                        early_attack_presses.add(data[18:26])
                        if early_attack_ack is None:
                            early_attack_ack=data[26:30]
                        # Both presses can be sent before the guest receives another host snapshot.
                        data=data[:26]+early_attack_ack+data[30:]
                    if buffer_taps and data[30]==ord('F') and not (check_early_attack_tap and len(early_attack_presses)==1):
                        continue
                    if hooded_special_tap and check_hooded_dash_tap and data[30]==ord('U'):
                        continue
                    if check_dash_attack_tap and data[30] in (0xc2,0xc4):
                        dash_attack_packets.setdefault(data[30],data)
                        continue
                    if data[30]==0xce:
                        clock_offers+=1
                        # A slow guest can miss its next periodic offer before Fight.
                        if legacy_clock or (check_round_intro and intro_packets and not intro_opened):
                            continue
                    elif data[30]==0xcf:
                        motion_offers+=1
                        if legacy_motion or (check_motion and motion_offers<=2):
                            continue
                    else:
                        inputs[int.from_bytes(data[22:26], "big")]=data[30:31]
                    if delay_first_guard and data[30]==0xc0:
                        if delayed_guard is None:
                            delayed_guard=data
                        if data[18:26]==delayed_guard[18:26]:
                            continue
                    if ((drop_quick_input and data[30] in (*b"GVHJ",0xc0,0xc1,0xc2,0xc3)) or
                        (buffer_taps and data[30]==0xc4) or (check_guest_blizzard and data[30]==0xc5) or
                        (hooded_special_tap and check_hooded_dash_tap and data[30]==0xc7) or
                        (check_guest_evade and data[30]==0xc6)):
                        retry=data[30]>=0xc0
                        key=data[18:26] if retry else data[30:31]
                        if quick_drops.get(key,0)<2:
                            quick_drops[key]=quick_drops.get(key,0)+1
                            continue
                        if retry:
                            # Force Blizzard to need a retry after Guard is already in flight.
                            if buffer_blizzard and data[30]==0xc5 and b"\xc0" not in inputs.values():
                                continue
                            quick_packets.setdefault(key,data)
                elif data.startswith(b'H1') and data[32]==0xd3:
                    epoch,tick=struct.unpack_from(">II",data,18)
                    word=struct.unpack_from(">I",data,45)[0]
                    intro_packets.setdefault(epoch,[]).append((tick,(word>>8)&255,data[48],data[64],data[33:37]+data[41:45]+data[49:53]+data[57:61]))
                    if check_round_intro and intro_drops<4:
                        intro_drops+=1
                        continue
                elif data.startswith(b'H1') and data[32]==5:
                    clock_packets+=1
                    if check_guest_blizzard:
                        amount,maximum=data[50:52]
                        tick=int.from_bytes(data[22:26],"big")
                        if not guest_mp_changes or guest_mp_changes[-1][1:]!=(amount,maximum):
                            guest_mp_changes.append((tick,amount,maximum))
                        if charge_blizzard and amount==0 and maximum:
                            guest_charge.append(struct.unpack_from(">ff",data,52))
                    if check_round_intro:
                        epoch,tick=struct.unpack_from(">II",data,18)
                        intro_clocks.setdefault(epoch,(tick,int.from_bytes(data[33:37],"big")))
                    if check_reversal_feedback and data[41] and reversal_feedback_drops<2:
                        reversal_feedback_drops+=1
                        continue
                    if check_counter_feedback and data[48] and not counter_feedback_drops:
                        counter_feedback_drops+=1
                        continue
                    if check_shadow_counter and 0<data[43+dark_side]<128 and shadow_feedback_drops<1:
                        first_shadow_ready_tick=int.from_bytes(data[22:26],"big")
                        shadow_feedback_drops+=1
                        continue
                    epoch=struct.unpack_from(">I",data,18)[0]
                    if check_rounds and epoch not in first_clock:
                        first_clock[epoch]=data
                        continue
                elif data.startswith(b'H1') and check_round_intro and 2<=data[32]<=4:
                    epoch=struct.unpack_from(">I",data,18)[0]
                    word=struct.unpack_from(">I",data,45)[0]
                    assert not (word&(1<<20)), "Results still advertise retired combat tallies"
                    result=((word>>8)&3,data[32],data[48],data[64],(word>>10)&3,(word>>12)&3)
                    assert match_results.setdefault(epoch,result)==result, (epoch,result)
                elif data.startswith(b'H1') and rematch_first and 2<=data[32]<=4:
                    if not legacy_rematch and not rematch_exit:
                        result_epoch=data[18:22]
                    flags=(struct.unpack_from(">I",data,45)[0]>>17)&7
                    rematch_result_ticks.setdefault(flags,[]).append(int.from_bytes(data[22:26],"big"))
                elif data.startswith(b'H1') and check_rounds and 2<=data[32]<=4:
                    if first_result_at is None:
                        first_result_at=time.monotonic()
                    if time.monotonic()-first_result_at<0.4:
                        continue
                elif data.startswith(b'H1') and data[32]==1:
                    if check_heal:
                        health=(data[48],data[64])
                        if not healing_hp or healing_hp[-1]!=health:
                            healing_hp.append(health)
                    if check_guest_recovery:
                        word=int.from_bytes(data[61:65],"big")
                        motion=(((word>>11)&7)<<8)|(word>>24)
                        if word&(1<<23):
                            tick=int.from_bytes(data[22:26],"big")
                            hit_pose=motion==180 and (word&255)<120 if check_guest_light_recovery else 10<=motion<=13
                            if guest_hit_frame is None and hit_pose:
                                guest_hit_frame=tick
                            if guest_hit_frame is not None and guest_recovered_frame is None and tick>=guest_hit_frame+150 and motion==0:
                                guest_recovered_frame=tick
                            if 201<=motion<=206:
                                guest_recovery_attacks.add(tick)
                    if check_guard and (struct.unpack_from(">I",data,61)[0]>>18)&3==1:
                        guard_guest_positions.append(struct.unpack_from(">fff",data,49)[::2])
                    if check_guest_stick:
                        tick=struct.unpack_from(">I",data,22)[0]
                        guest_positions.append((tick,struct.unpack_from(">fff",data,49)[::2]))
                        word=struct.unpack_from(">I",data,61)[0]
                        if hooded_side!=1 and word&(1<<23):
                            guest_gait.append((tick,(((word>>11)&7)<<8)|(word>>24),(word>>14)&15))
                    if check_round_intro:
                        epoch,tick=struct.unpack_from(">II",data,18)
                        intro_opened.setdefault(epoch,tick)
                    if hooded_side!=0 and struct.unpack_from(">I",data,45)[0]&(1<<23):
                        motion_snapshots+=1
                        if check_round_input or check_round_intro:
                            tick=int.from_bytes(data[22:26],"big")
                            for side,slots in enumerate((range(600,688),range(201,207))):
                                word=struct.unpack_from(">I",data,45+16*side)[0]
                                motion=(((word>>11)&7)<<8)|(word>>24)
                                if word&(1<<23) and motion in slots:
                                    round_attack_ticks[side].add(tick)
                    if check_motion:
                        for side in (0,1):
                            word=struct.unpack_from(">I",data,45+16*side)[0]
                            if side!=hooded_side and word&(1<<23):
                                motion_slots[side].add((((word>>11)&7)<<8)|(word>>24))
                    if check_native_host_tap:
                        word=int.from_bytes(data[45:49],"big")
                        if word&(1<<23):
                            native_host_motion.append((int.from_bytes(data[22:26],"big"),(((word>>11)&7)<<8)|(word>>24)))
                    if check_jump:
                        y,_,word=struct.unpack_from(">ffI",data,53)
                        jump_samples.append((y,word))
                    if drop_quick_input or buffer_taps or check_guest_blizzard or check_guest_evade:
                        host_tick=int.from_bytes(data[22:26],"big")
                        if check_dash_attack_tap and dash_attack_release is None and len(dash_attack_packets)==2:
                            dash,attack=(dash_attack_packets[key] for key in (0xc2,0xc4))
                            dash_age=host_tick-int.from_bytes(dash[26:30],"big")
                            attack_age=host_tick-int.from_bytes(attack[26:30],"big")
                            if dash[18:22]==attack[18:22]==data[18:22] and 8<=attack_age<=dash_age<=15:
                                send(dash,links["host"])
                                send(attack,links["host"])
                                dash_attack_release=(dash_age,attack_age)
                        if delayed_guard is not None and not delayed_guard_sent and delayed_guard[18:22]==data[18:22]:
                            age=host_tick-int.from_bytes(delayed_guard[26:30],"big")
                            if 46<=age<=54:
                                send(delayed_guard,links["host"])
                                delayed_guard_sent=True
                        for key,pulse in quick_packets.items():
                            age=host_tick-int.from_bytes(pulse[26:30],"big")
                            if key not in late_copies and pulse[18:22]==data[18:22] and 46<=age<=54:
                                send(pulse,links["host"])
                                late_copies.add(key)
                    if check_rounds:
                        assert first_result_at is None or time.monotonic()-first_result_at>=0.4, "Host restarted before the guest received the result"
                        epoch=struct.unpack_from(">I",data,18)[0]
                        ready_epochs.setdefault(epoch,(data[48],data[64]))
                    accepted.add(int.from_bytes(data[26:30], "big"))
                    if check_reversal or check_dash:
                        fighters=[struct.unpack_from(">fffI",data,33+16*side) for side in (0,1)]
                        for side,(x,_,z,word) in enumerate(fighters):
                            ox,_,oz,_=fighters[1-side]
                            if check_reversal:
                                sidestepping=bool(word&(1<<23)) if side==hooded_side else not word&(1<<23) and (word>>11)&64
                                if sidestepping:
                                    serial=(word>>12)&7 if side==hooded_side else (word>>11)&63
                                    reversal_positions[side].setdefault(serial,[]).append((x,z,ox,oz))
                            if check_dash and word&(1<<20):
                                dash_positions[side].append((x,z,ox,oz))
                try:
                    send(data,dest)
                    if check_rounds and data.startswith(b'H1') and data[32]==1:
                        epoch=struct.unpack_from(">I",data,18)[0]
                        if epoch not in previous_clock_replays and first_clock and epoch not in first_clock:
                            send(next(reversed(first_clock.values())),dest)
                            previous_clock_replays.add(epoch)
                except OSError as e:
                    if e.errno not in (errno.ECONNREFUSED,errno.ENOTCONN):raise
    # Finished routes hold neutral until their peer is done, then stop both clients together.
    for process in games.values():
        process.terminate()
    for role,process in games.items():
        status=process.wait(timeout=5)
        assert status in (0,-signal.SIGTERM), (role,status)
    if sparse_host:
        assert sparse_drops>30
        for role in games:
            log=(run/role/"run.log").read_text()
            assert "arena connection paused" not in log, f"{role} paused between live host snapshots"
        print("Both seats stayed live with one host snapshot every 15 frames")
    if check_udp:
        assert set(links)=={"host","guest"} and links["host"]!=links["guest"]
        print("Both clients reached the relay from separate IPv4 UDP sockets")
    if check_heal:
        host_log=(run/"host/run.log").read_text()
        guest_log=(run/"guest/run.log").read_text()
        assert "steps done" in host_log and "steps done" in guest_log
        full_hp=40 if potion_rematch else 120
        if check_potion:
            assert re.search(rf"^arena item restored side=0 amount=[1-9]\d* hp={full_hp}$",host_log,re.MULTILINE)
            assert len(re.findall(r"^kh: item apply .* id=1 ",host_log,re.MULTILINE))==1
            assert "kh: item apply" not in guest_log
        else:
            assert re.search(r"^arena Cure side=0 restored=[1-9]\d* hp=120 ",host_log,re.MULTILINE)
        assert len(healing_hp)>=3 and healing_hp[0]==healing_hp[-1]==(full_hp,full_hp), healing_hp
        assert all(0<hp<full_hp and foe==full_hp for hp,foe in healing_hp[1:-1]), healing_hp
        item="Potion" if check_potion else "Cure"
        print(f"Kairi recovered from {min(hp for hp,_ in healing_hp)} to {full_hp} HP with {item} while her opponent held {full_hp} HP")
        if potion_rematch:
            starts=re.findall(r"^arena round (\d+) started",host_log,re.MULTILINE)
            assert starts==["1","2","1"], starts
            before,rematch=host_log.split("arena round 2 finished",1)
            stock=r"^kh: route carry .*item1\(cmd 23\)=(\d+) "
            counts=re.findall(stock,before,re.MULTILINE)
            assert counts and int(counts[-1])+1==int(counts[0]), counts
            assert re.findall(stock,rematch,re.MULTILINE)==counts[:1], "The fresh match kept the spent Potion"
            print("Potion stock carried into round two and returned to the starting count for the rematch")
        sys.exit(0)
    if check_round_intro:
        h=(run/"host/run.log").read_text()
        g=(run/"guest/run.log").read_text()
        rounds=["1"] if capture_intro else ["1","2","1"]
        assert len(intro_packets)>=len(rounds) and intro_drops==4, (len(intro_packets),intro_drops)
        for epoch,packets in list(intro_packets.items())[:len(rounds)]:
            assert packets[0][1]>=176 and packets[-1][1]<=3
            assert all(hp1==hp2==40 and pos==packets[0][4] for _,_,hp1,hp2,pos in packets)
            assert intro_opened[epoch]-packets[0][0]>=176
            assert not any(e==epoch and tick<intro_opened[epoch] for e,tick in intro_attacks)
            tick,remaining=intro_clocks[epoch]
            assert tick==intro_opened[epoch] and 29950<=remaining<=30000,(epoch,tick,intro_opened[epoch],remaining)
        first_epoch=next(iter(intro_packets))
        first_fight=intro_opened[first_epoch]
        assert not any(first_fight<=tick<first_fight+20 for moves in round_attack_ticks for tick in moves)
        assert not any(e==first_epoch and tick<first_fight+20 for e,tick in intro_attacks)
        assert re.findall(r"^arena round (\d) started",h,re.MULTILINE)[:len(rounds)]==rounds
        assert g.count("arena guest round ready hp=40,40")>=len(rounds)
        assert not re.search(r"^kh: route probe .* hp=0/40 ",g.split("arena round intro 0",1)[1],re.MULTILINE)
        for role,log in (("host",h),("guest",g)):
            assert all(f"arena round intro {phase} " in log for phase in (3,2,1,0)),role
        if capture_intro:
            print("Both seats held their positions at full HP through the rendered opening countdown")
        else:
            assert "arena damage target=0" in h and "arena damage target=1" in h
            completed=[tuple(map(int,row)) for row in re.findall(
                r"^arena round ([12]) finished result=(\d) hp=(\d+),(\d+) score=(\d),(\d)",h,re.MULTILINE)]
            assert completed==list(match_results.values()), (completed,match_results)
            assert sum(result[0]==2 for result in completed)>=2, completed
            print("Result packets carried the round outcome, HP and score across both sets")
            print("Both seats held their positions during the countdowns and fought after Fight in both rounds and the rematch")
        sys.exit(0)
    if rematch_first:
        h=(run/"host/run.log").read_text()
        g=(run/"guest/run.log").read_text()
        assert "steps done" in h and "steps done" in g and rematch_offers
        rounds=re.findall(r"^arena round ([12]) started frame=(\d+)$",h,re.MULTILINE)
        starts=[int(frame) for _,frame in rounds]
        round_order=[round for round,_ in rounds]
        advancing="next round" if check_next_round else "rematch"
        timed_out=re.search(r"^arena round 1 finished result=4 hp=40,40 score=0,0 frame=(\d+)$",h,re.MULTILINE)
        assert timed_out and int(timed_out[1])-starts[0]==30*60, "Time up must use 1,800 combat frames"
        assert "arena guest result=4 round=1 hp=40,40 score=0,0" in g
        if legacy_rematch:
            assert len(starts)==2 and set(rematch_result_ticks)=={0} and not rematch_vote_drops
            print(f"Host confirmation still started the {advancing} with a legacy guest")
        else:
            first_side=int(rematch_first=="guest")
            votes=[(int(side),int(frame)) for side,frame in re.findall(rf"^arena {advancing} ready side=(\d) frame=(\d+)$",h,re.MULTILINE)]
            single=1|(2<<first_side)
            assert 1 in rematch_result_ticks and single in rematch_result_ticks, rematch_result_ticks.keys()
            assert rematch_result_ticks[single][-1]-rematch_result_ticks[single][0]>=50
            if rematch_exit:
                assert len(starts)==1 and len(votes)==1 and votes[0][0]==first_side
                remaining=h if first_side==0 else g
                assert "arena opponent left" in remaining
                print(f"Leaving a voted result preserved the score and prevented the {advancing}")
            else:
                assert len(votes)==2 and [v[0] for v in votes]==[first_side,1-first_side], votes
                for role,log,side in (("host",h,0),("guest",g,1)):
                    result_frame=int(re.search(r"`@wait arena-result timeout 2250` met at game frame (\d+)",log)[1])
                    local_vote=int(re.search(rf"^arena {advancing} ready side={side} frame=(\d+)$",log,re.MULTILINE)[1])
                    assert local_vote>=result_frame+(30 if role==rematch_first else 200),(role,result_frame,local_vote)
                assert result_nonvote_drops and len(starts)==2, "Both players confirmed but the result vote did not acknowledge the round"
                assert votes[1][1]<=starts[1] and rematch_vote_drops==3
                assert g.count("arena guest round ready hp=40,40")==2
                print(f"{rematch_first.title()} voted first and the {advancing} started with only Ready votes reaching the host at results")
        assert round_order==(["1"] if rematch_exit else ["1","2" if check_next_round else "1"]), round_order
        sys.exit(0)
    if check_round_mp:
        h=(run/"host/run.log").read_text()
        g=(run/"guest/run.log").read_text()
        assert "steps done" in h and "steps done" in g
        assert re.findall(r"^arena round (\d) started",h,re.MULTILINE)==["1","2","1"]
        assert g.count("arena guest round ready hp=40,40")==3
        print("Spent MP refilled for round two and MP Charge cleared for the rematch")
        sys.exit(0)
    if check_round_input:
        h=(run/"host/run.log").read_text()
        g=(run/"guest/run.log").read_text()
        assert "steps done" in h and "steps done" in g
        assert g.count("arena guest round ready hp=40,40")==2
        started=int(re.search(r"^arena round 2 started frame=(\d+)",h,re.MULTILINE)[1])
        release_frame=lambda log:int(re.search(r"`@wait frames 18` met at game frame (\d+)",log)[1])-18
        guest_release=release_frame(g)
        guest_tick=max(int(tick) for local,tick in re.findall(r"^guest mirror frame=(\d+) host_tick=(\d+)",g,re.MULTILINE)
                       if int(local)<guest_release)
        releases=(release_frame(h),guest_tick)
        assert all(release>=started+90 for release in releases), (started,releases)
        early=[sorted(t for t in ticks if started<=t<release) for ticks,release in zip(round_attack_ticks,releases)]
        assert not any(early), ("Held result input opened an attack",early)
        assert all(any(t>=release for t in ticks) for ticks,release in zip(round_attack_ticks,releases)), round_attack_ticks
        print("Both seats waited for a fresh Attack press after round two opened")
        sys.exit(0)
    if check_guest_evade:
        host_log=(run/"host/run.log").read_text()
        guest_log=(run/"guest/run.log").read_text()
        assert "steps done" in host_log and "steps done" in guest_log
        dodges=re.findall(r"^arena evade side=1 frame=(\d+)",host_log,re.MULTILINE)
        assert len(dodges)==1, "One guest Evade tap should dodge once despite packet loss"
        assert len(quick_packets)==len(late_copies)==1+int(evade_attack_tap) and set(quick_drops.values())=={2}
        assert len(re.findall(r"^arena quick guest input=E seq=",host_log,re.MULTILINE))==1
        start=int(dodges[0])
        motions=[(int(slot),int(tick)) for slot,tick in re.findall(
            r"^arena motion mirrored side=1 motion=(\d+) host_tick=(\d+)",guest_log,re.MULTILINE)]
        assert any(slot==180 and start<=tick<start+12 for slot,tick in motions), "The guest dodged without playing the roll"
        if evade_attack_tap:
            attacks=[int(tick) for tick in re.findall(r"^duel requested atk_combo_g tick=(\d+)",host_log,re.MULTILINE)]
            arrivals=[int(tick) for tick in re.findall(r"^arena quick guest input=F seq=\d+ frame=(\d+)",host_log,re.MULTILINE)]
            assert len(arrivals)==1 and start<arrivals[0]<start+12, (start,arrivals)
            assert attacks==[start+12], ("Expected one Attack after the roll",start,attacks)
            assert any(201<=slot<=206 and start+12<=tick<start+30 for slot,tick in motions), motions
            print("The guest buffered Attack through Evade and swung once when the roll ended")
        else:
            assert any(slot==0 and start+12<=tick<=start+17 for slot,tick in motions), "The guest did not recover after the dodge"
            print("The guest rolled once through packet loss and returned to idle at the end of the dodge")
        sys.exit(0)
    if check_guest_stick:
        assert all("steps done" in (run/role/"run.log").read_text() for role in ("host","guest"))
        assert len(guest_stick_acks)>20, guest_stick_acks
        first,last=min(guest_stick_acks),max(guest_stick_acks)
        opened=guest_positions[0][0]
        idle=[position for tick,position in guest_positions if opened+6<=tick<first-6]
        stopped=[position for tick,position in guest_positions if last+12<=tick<=last+170]
        assert len(idle)>40 and len(stopped)>35, (len(idle),len(stopped))
        assert max(math.dist(idle[0],point) for point in idle)<6, "Guest drifted on a neutral stick"
        assert math.dist(idle[-1],stopped[0])>95, "Guest ignored the stick"
        assert max(math.dist(stopped[0],point) for point in stopped)<6, "Guest drifted after stick release"
        if hooded_side!=1:
            phases=[(opened+35,first-6),(first+12,last-6),(last+12,last+170)]
            gait=[{motion for tick,motion,_ in guest_gait if start<=tick<=end} for start,end in phases]
            assert gait==[{0},{1},{0}], ("Expected idle, walk, idle",gait)
            walking={heading for tick,_,heading in guest_gait if first+12<=tick<=last-6}
            facing={heading for tick,_,heading in guest_gait if last+12<=tick<=last+170}
            assert walking<=guest_stick_headings and len(facing)==1 and facing<=guest_stick_headings, (walking,facing)
            host_log=(run/"host/run.log").read_text()
            host_gait=re.findall(r"^arena host guest gait motion=([01]) ",host_log,re.MULTILINE)
            assert host_gait[-2:]==["1","0"], ("Host did not play the guest's walk-to-idle transition",host_gait)
            guest_log=(run/"guest/run.log").read_text()
            applied=re.findall(r"^arena motion mirrored side=1 motion=([01]) ",guest_log,re.MULTILINE)
            assert applied[-2:]==["1","0"], ("Guest did not play the walk-to-idle transition",applied)
        print(f"Guest stayed still, moved {math.dist(idle[-1],stopped[0]):.1f} units on the stick, and stopped on release.")
        sys.exit(0)
    if check_guest_blizzard:
        host_log=(run/"host/run.log").read_text()
        guest_log=(run/"guest/run.log").read_text()
        assert "steps done" in host_log and "steps done" in guest_log
        casts=list(map(int,re.findall(r"^duel requested atk_blizzard tick=(\d+)",host_log,re.MULTILINE)))
        amounts=[(amount,maximum) for _,amount,maximum in guest_mp_changes]
        if charge_blizzard:
            expected=[100,88,76,64,52,40,28,16,4,0,100,88]
            assert amounts==[(mp,100) for mp in expected], amounts
            assert len(casts)==10, casts
            spend=guest_mp_changes[1:10]+guest_mp_changes[-1:]
            remaining=[left for left,_ in guest_charge]
            assert remaining and remaining[0]>1000 and 0<remaining[-1]<=12
            assert all(0<left<=total for left,total in guest_charge)
            assert all(a>b for a,b in zip(remaining,remaining[1:])), remaining
        else:
            assert len(casts)==1 and amounts==[(100,100),(88,100)], (casts,amounts)
            spend=guest_mp_changes[1:]
        delays=[tick-cast for cast,(tick,_,_) in zip(casts,spend)]
        assert all(0<delay<=3 for delay in delays), delays
        if charge_blizzard:
            print(f"Guest Kairi reached zero MP, could not cast during MP Charge, and cast again after refill. MP costs reached the relay within {max(delays)} host frames.")
            sys.exit(0)
        assert len(quick_packets)==len(late_copies)==1 and set(quick_drops.values())=={2}
        melee=[int(tick) for tick in re.findall(r"^duel requested atk_combo_g tick=(\d+)",host_log,re.MULTILINE)]
        if buffer_blizzard:
            inputs=[int(tick) for tick in re.findall(r"^arena quick guest input=M seq=\d+ frame=(\d+)",host_log,re.MULTILINE)]
            attacks=[int(tick) for tick in re.findall(r"^arena quick guest input=F seq=\d+ frame=(\d+)",host_log,re.MULTILINE)]
            cast_tick,prior=map(int,re.search(r"^duel requested atk_blizzard tick=(\d+) .*prior_motion=(\d+)",
                                             host_log,re.MULTILINE).groups())
            assert len(melee)==len(attacks)==2 and len(inputs)==1, (melee,attacks,inputs)
            assert melee[0]<inputs[0]<melee[0]+45<=cast_tick and prior==0, (melee,inputs,cast_tick,prior)
            assert cast_tick<attacks[1]<=cast_tick+12 and cast_tick+45<=melee[1]<=cast_tick+120, (cast_tick,attacks,melee)
            assert re.search(r"^arena quick guest input=G ",host_log,re.MULTILINE)
            assert "arena motion mirrored side=1 motion=201 " in guest_log.split("arena motion mirrored side=1 motion=212 ",1)[1]
            print("Blizzard survived a following Guard, and a one-frame Attack during the cast started a single melee follow-up.")
        else:
            assert "duel requested atk_combo_" not in host_log
        after_cast=host_log.split("duel requested atk_blizzard ",1)[1]
        assert re.search(r"^arena damage target=0 amount=[1-9]",after_cast,re.MULTILINE)
        cast=guest_log.split("arena motion mirrored side=1 motion=212 ",1)
        assert len(cast)==2 and "arena motion mirrored side=1 motion=0 " in cast[1], "Guest did not return to idle after Blizzard"
        print("Guest Kairi cast Blizzard once through packet loss, damaged the host, and spent 12 MP on both clients.")
        sys.exit(0)
    if check_portrait_states:
        host_log=(run/"host/run.log").read_text()
        guest_log=(run/"guest/run.log").read_text()
        assert "steps done" in host_log and "steps done" in guest_log
        assert "arena guest round ready hp=40,40" in guest_log
        health=[int(hp) for hp in re.findall(r"^arena damage target=1 .* remaining=(\d+)$",host_log,re.MULTILINE)]
        assert health and min(health)<=10, health
        print(f"Authoritative guest HP ran from 40 to {min(health)} for the portrait capture")
        sys.exit(0)
    if check_reversal_feedback:
        assert reversal_feedback_drops==2
        for role,expected in (("host",("0","1")),("guest",("1","0"))):
            log=(run/role/"run.log").read_text()
            states=re.findall(r"^arena PvP Reversal you=(\d) foe=(\d) frame=\d+$",log,re.MULTILINE)
            assert states==[expected,("0","0")], (role,states)
            if role=="host":
                assert len(re.findall(r"^arena reversal avoided hit side=1 ",log,re.MULTILINE))>=1
        if check_counter_feedback:
            host_log=(run/"host/run.log").read_text()
            guest_log=(run/"guest/run.log").read_text()
            counters=re.findall(r"^arena counter side=1 kind=2 damage=(\d+) frame=\d+ delay=(\d+)$",host_log,re.MULTILINE)
            assert len(counters)==1 and counter_feedback_drops==1, (counters,counter_feedback_drops)
            damage,delay=map(int,counters[0])
            assert damage>0 and 0<=delay<60, (damage,delay)
            cue=f"arena counter state side=1 kind=2 damage={damage} delay={delay}"
            assert guest_log.count(cue+" frame=")==1 and cue not in host_log
            print(f"Guest received the Reversal counter state with {damage} damage in {delay} frames after a dropped packet")
        print("Both clients received the confirmed guest Reversal state and cleared it after two dropped notices")
        sys.exit(0)
    if check_shadow_counter:
        host_log=(run/"host/run.log").read_text()
        ready=re.search(rf"^arena Shadow Counter ready side={dark_side} frame=(\d+)$",host_log,re.MULTILINE)
        assert ready, f"{dark_riku} did not confirm a Reversal"
        armed=int(ready[1])
        assert f"arena reversal avoided hit side={dark_side} frame={armed}" in host_log
        hits=re.findall(rf"^arena Shadow Counter landed side={dark_side} base=(\d+) bonus=(\d+) frame=(\d+)$",host_log,re.MULTILINE)
        assert len(hits)==1, hits
        base,bonus,landed=map(int,hits[0])
        assert armed<landed<armed+90 and bonus==base//2 and bonus>0
        assert f"arena damage target={1-dark_side} amount={base+bonus} " in host_log
        assert shadow_feedback_drops==1 and 0<=first_shadow_ready_tick-armed<=3, (armed,first_shadow_ready_tick)
        for role in games:
            log=(run/role/"run.log").read_text()
            assert "steps done" in log
            expected=[("1","0"),("2","0")] if role==dark_riku else [("0","1"),("0","2")]
            states=re.findall(r"^arena Shadow Counter HUD you=(\d) foe=(\d) frame=\d+$",log,re.MULTILINE)
            assert states==expected+[("0","0")], (role,states)
        print(f"Dark Riku confirmed Reversal as {dark_riku}, dealt {base}+{bonus} damage, and synced both HUDs after a dropped notice")
        sys.exit(0)
    if leave_role:
        other="guest" if leave_role=="host" else "host"
        leaver=(run/leave_role/"run.log").read_text()
        remaining=(run/other/"run.log").read_text()
        assert "steps done" in leaver
        assert remaining.count(f"arena opponent left role={other}")==1 and "steps done" in remaining
        assert "arena connection lost" not in remaining
        if result_leave:
            host_log=(run/"host/run.log").read_text()
            guest_log=(run/"guest/run.log").read_text()
            assert host_log.count("arena round 1 finished result=4 hp=40,40 score=0,0")==1
            assert "arena guest result=4 round=1 hp=40,40 score=0,0" in guest_log
            assert "arena round 2 started" not in host_log
        else:
            assert "arena leave confirmed" in leaver and " finished result=" not in remaining
        if loading_leave:
            assert "arena round 1 started" not in leaver+remaining and "arena guest round ready" not in leaver+remaining
            assert "arena start timed out" not in leaver+remaining
        if check_stage_exit:
            assert re.search(r"^arena blocked stage exit frame=\d+ from=0402 to=0302$",leaver,re.MULTILINE)
            print("The Sandlot exit kept the host in the match until Leave was confirmed")
        assert leave_packets>=3
        print(f"The {other} saw the {leave_role} leave despite losing the first two notices, then returned to title")
        sys.exit(0)
    if retry_join:
        assert join_failed and join_retried
        print("Guest timed out, retried the same invite and entered the Arena")
    if stall_start:
        for role in games:
            log=(run/role/"run.log").read_text()
            assert log.count(f"arena start timed out role={role}")==1 and "steps done" in log
            assert "arena round 1 started" not in log and "arena guest round ready" not in log
        print("Both seats returned to title when the round could not start after loading")
        sys.exit(0)
    if disconnect:
        assert short_drops and resumed_packets and long_drops
        for role in games:
            log=(run/role/"run.log").read_text()
            assert log.count(f"arena connection lost role={role}")==1 and "steps done" in log
            assert log.count("arena round 1 started")<=1 and " finished result=" not in log
        print(f"Both seats returned to title after a short packet gap and then sustained loss of {disconnect} traffic")
        sys.exit(0)
    if gap_role:
        paused=[(ms,flag) for at,ms,flag,_,_ in gap_clocks if 0.8<at<1.6]
        assert short_drops and len(paused)>=2, (short_drops,gap_clocks)
        assert len({ms for ms,_ in paused})==1, ("Round clock ran during the outage",paused)
        assert all(flag for _,flag in paused), paused
        hp={(a,b) for at,a,b in gap_hp if 0.8<at<1.6}
        assert len(hp)==1, ("HP changed during the outage",hp)
        positions=[xyz for at,_,xyz in gap_positions if 0.8<at<1.6]
        assert all(max(axis)-min(axis)<8 for axis in zip(*positions)), ("Fighters slid during the outage",positions)
        recovery=[at for at,ms,flag,cue,_ in gap_clocks if flag and cue==1 and ms==paused[0][0]]
        assert recovery, ("Missing get-ready cue",gap_clocks)
        resumed,resumed_tick=next((at,tick) for at,ms,flag,cue,tick in gap_clocks if at>recovery[0] and not flag and not cue)
        assert resumed-recovery[0]>=0.8, (recovery,resumed)
        recovery_hp={(a,b) for at,a,b in gap_hp if recovery[0]<at<resumed}
        assert recovery_hp==hp, ("HP changed during recovery",recovery_hp,hp)
        recovery_positions=[xyz for at,_,xyz in gap_positions if recovery[0]<at<resumed]
        assert recovery_positions and all(max(axis)-min(axis)<8 for axis in zip(*positions,*recovery_positions)), recovery_positions
        assert any(at>resumed and not flag and ms<paused[0][0] for at,ms,flag,_,_ in gap_clocks), gap_clocks
        if air_gap:
            paused_tick=next(tick for _,_,flag,_,tick in gap_clocks if flag)
            held_y=[xyz[4] for _,tick,xyz in gap_positions if paused_tick<=tick<resumed_tick]
            assert len(held_y)>30 and max(held_y)<-70 and max(held_y)-min(held_y)<1, ("Guest fell during pause",held_y)
            assert any(xyz[4]>max(held_y)+70 for _,tick,xyz in gap_positions if tick>resumed_tick)
            guest_log=(run/"guest/run.log").read_text()
            recovering=int(re.search(r"^arena connection recovering role=guest frame=(\d+)$",guest_log,re.MULTILINE)[1])
            released=int(re.search(r"^arena connection resumed role=guest frame=(\d+)$",guest_log,re.MULTILINE)[1])
            guest_heights=[(float(y),int(frame)) for y,frame in re.findall(r"^arena guest paused height y=([-\d.]+) frame=(\d+)$",
                                                                        guest_log,re.MULTILINE)]
            guest_y=[y for y,frame in guest_heights if recovering+3<=frame<released]
            assert len(guest_y)>=3 and all(abs(y-held_y[0])<1 for y in guest_y), (held_y[0],guest_y)
            if gap_role=="host":
                offline_y=[y for y,frame in guest_heights if frame<recovering-6]
                assert len(offline_y)>=3 and max(offline_y)-min(offline_y)<1, offline_y
            print(f"Both clients held the airborne guest at y={held_y[0]:.1f} until combat resumed")
        for role in games:
            log=(run/role/"run.log").read_text()
            assert gap_connections[role]==["paused","recovering","resumed"], (role,gap_connections)
            assert "arena connection lost" not in log and "steps done" in log
        print(f"Both seats paused for loss of {gap_role} traffic, showed Get ready, then resumed with HP and positions held")
        if item_gap:
            host_log=(run/"host/run.log").read_text()
            paused,resumed=host_log.split("arena connection resumed role=host",1)
            assert paused.count("arena cancelled pending item id=3")==1, "The pause never retired a queued Ether"
            assert "kh: item apply" not in paused
            assert len(re.findall(r"^kh: item apply .* id=3 ",resumed,re.MULTILINE))==1
            print("The queued Ether was cancelled and a fresh Ether restored MP after reconnection")
            sys.exit(0)
        if spell_gap:
            host_log=(run/"host/run.log").read_text()
            retired=re.search(r"^arena connection retired [1-9]\d* active attacks on host$",host_log,re.MULTILINE)
            assert retired, "Fire was still in flight when the connection paused and must be retired"
            after=host_log.split("arena connection resumed role=host",1)[1]
            idle,fresh=after.split("kh: cheat MP delta=-12",1)
            assert "arena damage target=1" not in idle and "arena damage target=1" in fresh
            print("The paused Fire was retired, and a fresh spell landed after reconnection")
            sys.exit(0)
        if air_gap:
            host_log=(run/"host/run.log").read_text()
            after=host_log.split("arena connection resumed role=host",1)[1]
            for target in (0,1):
                assert re.search(rf"^arena damage target={target} amount=[1-9]\d* ",after,re.MULTILINE), target
            print("Both fighters landed damage after the airborne reconnect")
            sys.exit(0)
    if check_native_host_tap:
        host_log=(run/"host/run.log").read_text()
        assert "steps done" in host_log and "steps done" in (run/"guest/run.log").read_text()
        dash=int(re.search(r"^arena light dash side=0 frame=(\d+) ",host_log,re.MULTILINE)[1])
        reversal_frame=int(re.search(r"^arena reversal side=0 frame=(\d+)$",host_log,re.MULTILINE)[1])
        attacks=[(tick,slot) for (_,prior_slot),(tick,slot) in zip(native_host_motion,native_host_motion[1:])
                 if 600<=slot<688 and slot!=prior_slot]
        assert attacks and dash+7<=attacks[0][0]<=dash+18, (dash,attacks)
        roll=max(tick for tick,slot in native_host_motion if tick>reversal_frame and slot==696)
        assert roll<attacks[1][0]<=roll+6, (roll,attacks)
        assert len(attacks)==6, attacks
        assert 12<=attacks[3][0]-attacks[2][0]<=60, attacks
        assert [slot for _,slot in attacks[4:]]==[604,612] and attacks[5][0]-attacks[4][0]<=35, attacks
        print("The guest saw the host's single buffered taps after Light Dash, Reversal and a strike, plus an ordinary combo link")
        sys.exit(0)
    if check_hooded_host_tap:
        host_log=(run/"host/run.log").read_text()
        assert "steps done" in host_log and "steps done" in (run/"guest/run.log").read_text()
        dash=int(re.search(r"^arena light dash side=0 frame=(\d+) ",host_log,re.MULTILINE)[1])
        reversal_frame=int(re.search(r"^arena reversal side=0 frame=(\d+)$",host_log,re.MULTILINE)[1])
        swings=[(int(bank),int(frame)) for bank,frame in re.findall(r"^roster motion bank=([0-3]) frame=(\d+)",host_log,re.MULTILINE)]
        assert [bank for bank,_ in swings]==[0,1,2,3 if hooded_special_tap else 0], (dash,reversal_frame,swings)
        first,second,third,after=[frame for _,frame in swings]
        contacts=re.findall(r"^arena strike side=0 motion=(102[456]) frame=(\d+)$",host_log,re.MULTILINE)
        hits=[(int(motion),int(frame)) for motion,frame in contacts if int(frame)<reversal_frame]
        assert [motion for motion,_ in hits]==[1024,1025,1026], (swings,hits)
        opener,link,finisher=[frame for _,frame in hits]
        assert dash+4<first<=dash+19 and first<opener<second<=opener+2, (dash,swings,hits)
        assert second<link<third<=link+2 and third<finisher<link+24, (swings,hits)
        assert "arena damage target=1 amount=4 remaining=108" in host_log
        assert after-reversal_frame in (12,13), (reversal_frame,swings)
        if hooded_special_tap:
            assert "arena damage target=1 amount=7 remaining=101" in host_log
        print(f"Hooded Riku landed all three hits after Light Dash, and {hooded_followup} fired once after Reversal")
        sys.exit(0)
    if check_guest_recovery:
        h=(run/"host/run.log").read_text()
        assert set(guest_recovery_inputs)=={"guard","attack","recovered guard"}, (guest_hit_frame,guest_recovery_inputs)
        guards=[int(frame) for frame in re.findall(r"^arena guard side=1 frame=(\d+)",h,re.M)]
        recovered=guest_recovery_inputs["recovered guard"]
        assert len(guards)==1 and recovered<=guards[0]<=recovered+8, (guest_hit_frame,guest_recovery_inputs,guards)
        queued=[int(frame) for frame in re.findall(r"^arena quick guest input=F seq=\d+ frame=(\d+)",h,re.M)]
        fired=[(int(frame),int(pose)) for frame,pose in re.findall(r"^duel requested atk_combo_[ga] tick=(\d+) .*prior_motion=(\d+)",h,re.M)]
        assert len(queued)==len(fired)==1 and guest_hit_frame<=queued[0]<=guest_hit_frame+12, (guest_hit_frame,queued,fired)
        frame,pose=fired[0]
        assert frame>queued[0] and not (10<=pose<=19 or pose==180), (queued,fired)
        assert any(tick>=frame for tick in guest_recovery_attacks), (fired,guest_recovery_attacks)
        print("Guest Guard waited for recovery and one buffered Attack played after the native hit reaction")
        sys.exit(0)
    if check_hooded_recovery_tap:
        host_log=(run/"host/run.log").read_text()
        guest_log=(run/"guest/run.log").read_text()
        assert "steps done" in host_log and "steps done" in guest_log
        tap=int(re.search(r"`@wait frames 65` met at game frame (\d+)",host_log)[1])+1
        heights=[(int(frame),float(y)) for frame,y in re.findall(
            r"^kh: route probe game-frame=(\d+) .*pos=[-\d.]+,([-\d.]+),",host_log,re.MULTILINE)]
        assert any(abs(frame-tap)<8 and y<-20 for frame,y in heights), "The attack tap missed the airborne recovery"
        attacks=list(map(int,re.findall(r"^roster motion bank=[0-2] frame=(\d+) ",host_log,re.MULTILINE)))
        assert len(attacks)==1 and attacks[0]>=tap+12, (tap,attacks)
        assert any(abs(frame-attacks[0])<8 and abs(y)<1 for frame,y in heights), (attacks,heights[-25:])
        assert "arena motion mirrored side=0 motion=1024 " in guest_log
        print("Hooded Riku's airborne Attack tap fired once after landing and played on both clients")
        sys.exit(0)
    if check_host_recovery:
        h=(run/"host/run.log").read_text()
        g=(run/"guest/run.log").read_text()
        hit=int(re.search(r"`@wait hp-below-max timeout 900` met at game frame (\d+)",h)[1])
        guards=[int(frame) for frame in re.findall(r"^arena guard side=0 frame=(\d+)",h,re.M)]
        motions=[(int(move),int(frame)) for move,frame in re.findall(r"^arena motion mirrored side=0 motion=(\d+) host_tick=(\d+)",g,re.M)]
        assert any((10<=move<=19 or move==42) and hit-3<=frame<=hit+5 for move,frame in motions), (hit,motions)
        attacks=[frame for move,frame in motions if 600<=move<688]
        assert len(guards)==1 and hit+210<guards[0]<hit+260, (hit,guards)
        assert len(attacks)==1 and hit+9<attacks[0]<guards[0], (hit,attacks)
        print("Host Guard waited for recovery and one buffered Attack played after the native hit reaction")
        sys.exit(0)
    acknowledged={inputs[seq] for seq in accepted if seq in inputs}
    heading_limit=0xbf if hooded_riku=="guest" else 0x8f
    assert any(move in (b"W",b"A",b"S",b"D") or 0x80<=move[0]<=heading_limit for move in acknowledged), "Host did not acknowledge guest stick"
    if not buffer_taps:
        assert b"F" in acknowledged, "Host did not acknowledge guest B"
    if check_early_attack_tap:
        host_log=(run/"host/run.log").read_text()
        assert "steps done" in host_log and "steps done" in (run/"guest/run.log").read_text()
        assert len(quick_packets)==len(late_copies)==2 and b"F" in acknowledged
        first,second=sorted(int.from_bytes(p[22:26],"big") for p in quick_packets.values())
        arrivals=[tuple(map(int,row)) for row in re.findall(r"^arena quick guest input=F seq=(\d+) frame=(\d+)",host_log,re.MULTILINE)]
        swing_pattern=r"^roster motion bank=[0-2] frame=(\d+)" if hooded_side==1 else r"^duel requested atk_combo_g tick=(\d+)"
        swings=[int(tick) for tick in re.findall(swing_pattern,host_log,re.MULTILINE)]
        assert len(swings)==2 and len(arrivals)==1 and arrivals[0][0]==second, (first,second,arrivals,swings)
        assert int.from_bytes(early_attack_ack,"big")<=swings[0]<arrivals[0][1]<swings[1], (arrivals,swings)
        print("Two guest presses shared one host snapshot. The first steady attack and the second tap each swung once.")
        sys.exit(0)
    if check_dash_attack_tap:
        assert dash_attack_release, "The relay did not deliver the dash and attack together"
        host_log=(run/"host/run.log").read_text()
        assert "steps done" in host_log and "steps done" in (run/"guest/run.log").read_text()
        dash_entry=re.search(r"^arena light dash side=1 frame=(\d+) distance=([\d.]+)$",host_log,re.MULTILINE)
        assert dash_entry and float(dash_entry[2])>=740, "The dash must have room to run all 14 frames"
        dash=int(dash_entry[1])
        arrivals=[int(tick) for tick in re.findall(r"^arena quick guest input=F seq=\d+ frame=(\d+)",host_log,re.MULTILINE)]
        assert len(arrivals)==1 and dash<=arrivals[0]<dash+14, (dash,arrivals)
        swings=[int(tick) for tick in re.findall(r"^duel requested atk_combo_g tick=(\d+)",host_log,re.MULTILINE)]
        assert swings==[dash+14], (dash,arrivals,swings)
        print("The guest's delayed attack tap fired once when Light Dash ended")
        sys.exit(0)
    if check_hooded_dash_tap:
        host_log=(run/"host/run.log").read_text()
        assert "steps done" in host_log and "steps done" in (run/"guest/run.log").read_text()
        dash=int(re.search(r"^arena light dash side=1 frame=(\d+) ",host_log,re.MULTILINE)[1])
        reversal_frame=int(re.search(r"^arena reversal side=1 frame=(\d+)$",host_log,re.MULTILINE)[1])
        taps=re.findall(r"^arena quick guest input=([FU]) seq=\d+ frame=(\d+)",host_log,re.MULTILINE)
        arrivals=[int(tick) for _,tick in taps]
        swings=[(int(bank),int(frame)) for bank,frame in re.findall(r"^roster motion bank=([0-3]) frame=(\d+)",host_log,re.MULTILINE)]
        assert [key for key,_ in taps]==["F","F","F","U" if hooded_special_tap else "F"], (taps,swings)
        assert [bank for bank,_ in swings]==[0,1,2,3 if hooded_special_tap else 0], (taps,swings)
        first,second,third,after=[frame for _,frame in swings]
        contacts=re.findall(r"^arena strike side=1 motion=(102[456]) frame=(\d+)$",host_log,re.MULTILINE)
        hits=[(int(motion),int(frame)) for motion,frame in contacts if int(frame)<reversal_frame]
        assert [motion for motion,_ in hits]==[1024,1025,1026], (swings,hits)
        opener,link,finisher=[frame for _,frame in hits]
        assert dash<arrivals[0]<first<arrivals[1]<opener<second<=opener+2, (dash,arrivals,swings,hits)
        assert second<arrivals[2]<=third and second<link<third<=link+2 and third<finisher<link+24, (arrivals,swings,hits)
        assert "arena damage target=0 amount=4 remaining=108" in host_log
        assert reversal_frame<arrivals[3]<reversal_frame+12<=after, (reversal_frame,arrivals,swings)
        assert len(quick_packets)==len(late_copies)==4 and all(drops==2 for drops in quick_drops.values())
        if hooded_special_tap:
            assert "arena damage target=0 amount=7 remaining=101" in host_log
        print(f"Hooded Riku landed all three guest hits with packet retries, and {hooded_followup} fired once after Reversal")
        sys.exit(0)
    if check_camera:
        assert any(0x80<=move[0]<=heading_limit for move in acknowledged), "Camera-relative guest input did not reach the host"
    if delay_first_guard:
        assert delayed_guard_sent, "The relay did not deliver the delayed Guard"
        sequence=int.from_bytes(delayed_guard[22:26],"big")
        host_log=(run/"host/run.log").read_text()
        assert not re.search(rf"^arena quick guest input=G seq={sequence} ",host_log,re.MULTILINE), "A stale Guard was accepted on first delivery"
        print("The host dropped a Guard whose first delivery was delayed")
    style_states={}
    for role in games:
        log=(run/role/"run.log").read_text()
        assert "destination=Arena" in log and "steps done" in log 
        assert "arena depart role="+role in log
        if role=="host":
            assert "duel damage from=guest to=guest" not in log
            priors=[int(motion) for motion in re.findall(r"^duel requested atk_combo_[ga] .* prior_motion=(\d+)$",log,re.MULTILINE)]
            if hooded_riku!="guest":
                assert priors and not any(201<=motion<=206 for motion in priors), priors
            target="[01]" if check_reversal or check_guard or check_dash or check_rounds or check_jump else "0"
            assert re.search(rf"arena damage target={target} amount=[1-9][0-9]*",log), "No PvP damage reached the expected fighter"
        else:
            assert re.search(r"guest mirror frame=.*ack=[1-9][0-9]* ", log)
        if check_station:
            host_look={1:1,2:3,3:5,4:0,5:0,6:0,7:0}[station_host]
            assert f"arena depart role={role} place=0802 look={host_look}" in log
            if riku=="host": assert "Arena Riku body" in log
            if kh2_riku=="host": assert "/AR_RIKU_KH2.mdlx" in log and "Arena KH2 Riku motions " in log
            if hooded_riku: assert "obj/AR_N_EX940_BTL_PLY.mset" in log
            if dark_riku=="host": assert "/AR_RIKU_DARK.mdlx" in log
            assert re.search(rf"^kh: route names .*\[{opponent} ",log,re.MULTILINE), role
            if role=="host":
                if hooded_riku=="guest":
                    assert "roster hit fighter=N_EX940_BTL side=1" in log
                else:
                    assert "duel requested atk_combo_g" in log
                if hooded_riku=="host":
                    assert "roster hit fighter=N_EX940_BTL side=0" in log
                for side in (0,1):
                    assert re.search(rf"arena damage target={side} amount=[1-9]\d*",log), side
        if check_style:
            style_states[role]=[(int(you),int(foe)) for you,foe in re.findall(r"arena PvP Style you=(\d+) foe=(\d+)",log)]
            assert style_states[role] and style_states[role][-1]==(0,0), (role,style_states[role])
        if check_reversal:
            event="arena reversal side=" if role=="host" else "arena reversal mirrored side="
            assert sorted(re.findall(rf"^{event}([01]) frame=",log,re.MULTILINE))==["0","1","1"], role
        if check_guard:
            if role=="host":
                assert sorted(re.findall(r"^arena guard side=([01]) frame=",log,re.MULTILINE))==["0","1"]
            guards={(int(you),int(foe)) for you,foe in re.findall(r"arena PvP Guard you=(\d+) foe=(\d+)",log)}
            assert any(you==1 for you,_ in guards) and any(foe==1 for _,foe in guards), (role,guards)
        if check_dash:
            event="arena light dash side=" if role=="host" else "arena light dash mirrored side="
            assert sorted(re.findall(rf"^{event}([01]) frame=",log,re.MULTILINE))==["0","1"], role
            if role=="host":
                opening=log.split("arena round 1 started",1)[1].split("duel requested",1)[0]
                opening=opening.split("`@wait frames 75` met",1)[0]
                assert "duel damage" not in opening, "A dash produced an attack before either player pressed Attack alone"
    if check_style:
        shared=set(style_states["host"]) & {(foe,you) for you,foe in style_states["guest"]}
        assert (20,0) in shared and (0,20) in shared, style_states
        assert any(max(pair)>=40 for pair in shared), style_states
        print("Both clients saw Style from both fighters, move variety, and the reset to zero")
    if check_reversal:
        assert list(map(len,reversal_positions))==[1,2], reversal_positions
        for side in reversal_positions:
            for positions in side.values():
                x,z,ox,oz=positions[0]
                dx,dz=positions[-1][0]-x,positions[-1][1]-z
                toward=(x-ox)*dx+(z-oz)*dz
                sideways=(x-ox)*dz-(z-oz)*dx
                assert math.hypot(dx,dz)>40 and abs(sideways)>abs(toward), positions
        print("Held chords and a one-frame guest tap triggered single sidesteps that synced to the guest")
    if check_guard:
        assert len(guard_guest_positions)>=2, guard_guest_positions
        assert max(math.dist(guard_guest_positions[0],point) for point in guard_guest_positions)<5, guard_guest_positions
        print("A held host chord and one-frame guest tap each activated Guard once and synced to both clients")
    if drop_quick_input or check_attack_tap:
        expected=(2 if check_reversal else 0)+int(check_guard)+int(check_dash)+int(check_jump)+2*check_attack_tap
        assert expected and len(quick_packets)==expected and len(late_copies)==expected, (quick_drops,late_copies)
        assert all(quick_drops[key]==2 for key in quick_packets)
        host_log=(run/"host/run.log").read_text()
        commands="GVHJF" if check_attack_tap else "GVHJ"
        received=re.findall(rf"^arena quick guest input=([{commands}]) seq=(\d+)",host_log,re.MULTILINE)
        sent=[("GVHJF"[p[30]-0xc0],str(int.from_bytes(p[22:26],"big"))) for p in quick_packets.values()]
        assert sorted(received)==sorted(sent), (received,sent)
        print(f"Dropped the first two packets for each of {expected} quick inputs and replayed a late copy of each")
    if check_attack_tap:
        host_log=(run/"host/run.log").read_text()
        arrivals=[int(tick) for tick in re.findall(r"^arena quick guest input=F seq=\d+ frame=(\d+)",host_log,re.MULTILINE)]
        swings=[int(tick) for tick in re.findall(r"^duel requested atk_combo_g tick=(\d+)",host_log,re.MULTILINE)]
        assert len(arrivals)==len(swings)==2, (arrivals,swings)
        assert arrivals[0]<=swings[0]<arrivals[1]<swings[1], (arrivals,swings)
        strikes=[tuple(map(int,hit)) for hit in re.findall(r"^arena strike side=1 motion=(\d+) frame=(\d+)",host_log,re.MULTILINE)]
        assert any(motion==203 and swings[0]<hit<swings[1] for motion,hit in strikes), (swings,strikes)
        assert any(motion==201 and 0<hit-swings[1]<45 for motion,hit in strikes), (swings,strikes)
        print("Both one-frame attack taps survived loss. The second waited for the first string's finisher.")
    if check_dash:
        for positions in dash_positions:
            assert len(positions)>=2, positions
            x,z,ox,oz=positions[0]
            distance=math.hypot(ox-x,oz-z)
            progress=max(((ox-x)*(px-x)+(oz-z)*(pz-z))/distance for px,pz,_,_ in positions[1:])
            assert progress>90, (progress,positions)
            assert all(math.hypot(px-tx,pz-tz)>=95 for px,pz,tx,tz in positions), positions
        print("Both fighters dashed toward the opponent and mirrored the movement to the guest")
    if check_jump:
        air=[i for i,(_,word) in enumerate(jump_samples) if word&(1<<21)]
        assert air and 0<air[0]<=air[-1]<len(jump_samples)-1, "Jump never started or landed"
        assert air==list(range(air[0],air[-1]+1)), "Guest jump state restarted midair"
        peak=min(jump_samples[i][0] for i in air)
        assert jump_samples[air[0]-1][0]-peak>70, "The guest never rose into a jump"
        assert max(y for y,_ in jump_samples[air[-1]+1:])-peak>25, "The guest did not descend"
        moves={jump_samples[i][1]>>24 for i in air}
        host_log=(run/"host/run.log").read_text()
        guest_log=(run/"guest/run.log").read_text()
        assert len(re.findall(r"^arena guest jump frame=",host_log,re.MULTILINE))==1
        assert "arena guest aerial attack started" in host_log, moves
        aerial=host_log.split("arena guest aerial attack started",1)[1].split("\nduel requested ",2)[1]
        assert re.search(r"arena damage target=0 amount=[1-9]\d*",aerial), "The aerial combo dealt no damage"
        mirrored={int(m) for m in re.findall(r"^arena guest air motion=(\d+)",guest_log,re.MULTILINE)}
        assert {3,4}<=moves&mirrored, (moves,mirrored)
        print("Guest Jump and Fall synced, and the aerial combo damaged the host")
    if check_motion:
        assert motion_offers>2 and (motion_snapshots or hooded_side==0 and motion_slots[1])
        host_log=(run/"host/run.log").read_text()
        guest_log=(run/"guest/run.log").read_text()
        hits=[tuple(map(int,m)) for m in re.findall(
            r"^arena strike side=([01]) motion=(\d+) frame=(\d+)",host_log,re.MULTILINE)]
        mirrored=[tuple(map(int,m)) for m in re.findall(
            r"^arena motion mirrored side=([01]) motion=(\d+) host_tick=(\d+)",guest_log,re.MULTILINE)]
        for side in (0,1):
            assert any((side,motion)==(other,clip) and 0<frame-tick<=60
                       for fighter,motion,frame in hits if fighter==side
                       for other,clip,tick in mirrored), (side,hits,motion_slots[side],mirrored[-25:])
        print("The guest displayed each fighter's attack motion before damage landed")
    if legacy_motion:
        assert motion_offers and not motion_snapshots
        print("The duel stayed compatible with the legacy snapshot fields without the motion offer")
    if legacy_clock:
        assert clock_offers and not clock_packets
        assert "arena clock round=" in (run/"host/run.log").read_text()
        assert "arena clock round=" not in (run/"guest/run.log").read_text()
        print("The host displayed its clock without sending clock packets to a legacy guest")
    if check_rounds:
        h=(run/"host/run.log").read_text()
        g=(run/"guest/run.log").read_text()
        host_results=[tuple(map(int,row)) for row in re.findall(
            r"^arena round (\d) finished result=(\d) hp=(\d+),(\d+) score=(\d),(\d)",h,re.MULTILINE)]
        guest_results=[tuple(map(int,(r,o,a,b,x,y))) for o,r,a,b,x,y in re.findall(
            r"^arena guest result=(\d) round=(\d) hp=(\d+),(\d+) score=(\d),(\d)",g,re.MULTILINE)]
        assert len(host_results)>=2 and host_results[:2]==guest_results[:2], (host_results,guest_results)
        assert [r[0] for r in host_results[:2]]==[1,2]
        outcomes=[]
        for _,outcome,_,_,host_score,guest_score in host_results[:2]:
            outcomes.append(outcome)
            assert (host_score,guest_score)==(outcomes.count(2),outcomes.count(3))
        assert any(o in (2,3) for o in outcomes), "No winning round to verify score"
        assert re.findall(r"^arena round (\d) started",h,re.MULTILINE)[:3]==["1","2","1"]
        starts=[int(n) for n in re.findall(r"^arena round \d+ started frame=(\d+)",h,re.MULTILINE)]
        strikes=[int(n) for n in re.findall(r"^arena strike side=\d+ motion=\d+ frame=(\d+)",h,re.MULTILINE)]
        assert not any(0<=strike-start<8 for start in starts[1:] for strike in strikes), "A swing crossed the round boundary"
        assert list(ready_epochs.values())[:3]==[(40,40)]*3, ready_epochs
        assert g.count("arena guest round ready hp=40,40")>=3
        print("Both clients received matching results, scores and HP across two rounds and a fresh rematch")
        assert clock_offers and len(first_clock)>=3 and len(previous_clock_replays)>=2
        for role,log in (("host",h),("guest",g)):
            series=[]
            for values in re.findall(r"^arena clock round=(\d+)/(\d+) time=(\d+) you=(\d+) foe=(\d+)",log,re.MULTILINE):
                round_id,total,seconds,you,foe=map(int,values)
                state=(round_id,total,you,foe)
                if not series or state!=series[-1][0]:
                    series.append((state,[]))
                series[-1][1].append(seconds)
            host_score,guest_score=host_results[0][-2:]
            you,foe=(host_score,guest_score) if role=="host" else (guest_score,host_score)
            assert [state for state,_ in series[:3]]==[(1,2,0,0),(2,2,you,foe),(1,2,0,0)], (role,series[:3])
            assert all(times[0]==30 and times==sorted(times,reverse=True) for _,times in series[:3]), (role,series[:3])
            assert len(series[0][1])>1, (role,series[0])
        print("Both HUDs counted down and showed their own score first after packet loss and a rematch")
    if check_station:
        players=('Roxas','Xion','Axel','Kairi','Riku','KH2 Riku','Hooded Riku','Dark Riku')
        print(f"{players[station_host]} and {players[station_guest]} both landed damage in Station Plaza")
    if check_station_hud and not guest_render and "--headless" not in sys.argv:
        for checker in ("check-pvp-hp.py", "check-arena-damage-trail.py"):
            subprocess.run([sys.executable,job/"proof"/checker,run],check=True)
    if check_guest_lock or check_host_lock:
        for role, check in (("host",check_host_lock),("guest",check_guest_lock)):
            log=(run/role/"run.log").read_text()
            events=re.findall(rf"^arena {role} lock (on|off)\b",log,re.MULTILINE)
            assert events==(["on","off"] if check else []), (role,events)
            if check:
                assert re.search(rf"^arena {role} lock on target=([89a-f][\da-f]+) camera=\1 reticle=1$",log,re.MULTILINE)
                print(f"The {role}'s held R1 input engaged lock-on once and the next press released it")
            else:
                assert not re.search(r"lock-on=yes|lock-on yes",log)
    if check_camera:
        guest_log=(run/"guest/run.log").read_text()
        views=[tuple(map(float,row)) for row in re.findall(
            r"^arena guest camera frame=\d+ separation=([\d.]+) host=([\d.]+) guest=([\d.]+)",
            guest_log,re.MULTILINE)]
        independent=[(gap,host,guest) for gap,host,guest in views if gap>300 and guest<100 and host>guest*2]
        assert len(independent)>=3, views[:24]
        print("The native guest camera tracked the guest while the fighters were separated")
    print("Verified both Arena title routes, guest movement and attacks, and damage in the duel")
finally:
    for p in games.values():
        if p.poll() is None:p.kill()
        p.wait()
    for stream in [*logs.values(),*readers.values()]:stream.close()
    if udp:
        udp.close()
    else:
        for link in links.values():link.close()
