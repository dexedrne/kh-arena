"""Render a local Sandlot duel until both clients have seen damage to the guest fighter."""
import errno
import os
import re
import select
import socket
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, "/home/alex/work/rmc-coop/net")
from relay import Relay

job=Path(sys.argv[1]).resolve()
run=Path(sys.argv[2]).resolve()
run.mkdir()
work=Path("/home/alex/work")
start=(work/"rmc-kairi/proof/practice.route").read_text().split("@select title-choice 3")[0]
start+="@select title-choice 3\n"
def press(button):
    return f"+1 +3 {button}\n@wait frames 9\n"
setup=start+press("A")+press("DPAD_DOWN")+press("B")
host_or_join=press("DPAD_UP")+press("B")
rules=press("DPAD_DOWN")*2+press("B")+press("DPAD_DOWN")
rules+=press("B")*2+press("DPAD_DOWN")+press("B")*2+press("DPAD_DOWN")+press("B")  # 120 HP, 120 seconds
field="@wait field timeout 5500\n@expect world 2\n@expect area 4\n"
host=setup+rules+host_or_join+press("B")+press("DPAD_DOWN")+press("B")+field
host+="@wait frames 80\n@goto object HM_ROX_RTN radius 92 stall 300 timeout 800\n"
host+="+1 +3 RB\n+5 +9 B\n@wait frames 18\n"
host+="@press B until frames 155 every 14 hold 4 timeout 220\n@wait frames 230\n"
def guest(code):
    text=setup+host_or_join+press("DPAD_DOWN")+press("B")
    for c in code:
        for row in divmod(int(c,16),4):
            text+=press("DPAD_DOWN")*row+press("B")
    return text+press("DPAD_DOWN")+press("B")+field+"@wait frames 55\n+1 +68 - -32767 0\n@wait frames 415\n"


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
    sock,link=socket.socketpair(type=socket.SOCK_DGRAM)
    links[role]=link
    env=dict(os.environ,TMPDIR="/home/alex/work/tmpdir",KH_APP_HOME=str(root/"home"),KH_TMPDIR=str(root/"tmp"),
             KH_EXE=str(job/"fl/pc/kh2fm.exe"),KHNMC_DATA=str(job/"fl/data-full"),
             KHNMC_PKGDIR="/home/alex/work/khnmc-host-assets/pc-out",KHNMC_TEST_CHEAT_LOG="1",
             KHNMC_HD_MODLIST="/home/alex/work/rmc-title/proof/current/modlist.txt",KHNMC_HD_PACKAGES="none",
             KHNMC_ROUTE_END="exit",KHNMC_INPUT_SCRIPT=str(path),KHNMC_COOP_FD=str(sock.fileno()),
             KHNMC_ROUTE_TRACE="2",KHNMC_GFX="vkd3dw",KHNMC_GFX_DRIVER="lavapipe",KHNMC_SCREEN="800x600",
             LP_NUM_THREADS="3",
             KHNMC_GFX_DUMP=str(root/"frames"),KHNMC_GFX_DUMP_FROM="700",KHNMC_GFX_DUMP_TO="5500",
             KHNMC_GFX_DUMP_EVERY="10",KHNMC_GFX_FRAME_LINE_EVERY="15",KHNMC_CLOCK="frames",KHNMC_FRAME_MS="2",KH_RUN_SECONDS="360",
             LD_LIBRARY_PATH="/tmp/rmc-step2/lib")
    if role=="host":
        env["KHNMC_GFX"]="null"
    logs[role]=(root/"run.log").open("w")
    readers[role]=(root/"run.log").open()
    games[role]=subprocess.Popen([job/"fl/khnmc-iospaths"],cwd=job/"fl",env=env,pass_fds=(sock.fileno(),),stdout=logs[role],stderr=subprocess.STDOUT)
    sock.close()
relay=Relay(); inputs={}; accepted=set()
try:
    launch("host",host)
    end=time.monotonic()+330
    while any(p.poll() is None for p in games.values()):
        assert time.monotonic()<end,"pair deadline"
        for role in list(games):
            for line in readers[role].readlines():
                code=re.match(r"arena invite ([0-9a-f]{16})",line)
                if code and "guest" not in games:
                    launch("guest",guest(code[1]))
                if "fatal:" in line.lower(): raise RuntimeError(role+" "+line[-450:])
        for link in select.select(list(links.values()),[],[],0.02)[0]:
            data=link.recv(128)
            dest=relay.route(data,link,time.monotonic())
            if dest:
                if data.startswith(b'G1'):
                    inputs[int.from_bytes(data[22:26], "big")]=data[30:31]
                elif data.startswith(b'H1') and data[32]==1:
                    accepted.add(int.from_bytes(data[26:30], "big"))
                try: os.write(dest.fileno(),data)
                except OSError as e:
                    if e.errno not in (errno.ECONNREFUSED,errno.ENOTCONN):raise
    assert len(games)==2 and all(p.returncode==0 for p in games.values())
    assert b"." in {inputs.get(seq) for seq in accepted}, "Host did not acknowledge guest idle input"
    for role in games:
        log=(run/role/"run.log").read_text()
        assert "destination=Arena" in log and "steps done" in log 
        assert "arena depart role="+role in log
        if role=="host":
            assert "duel damage from=guest to=guest" not in log
            assert re.search(r"arena damage target=1 amount=[1-9][0-9]*",log)
        else:
            assert re.search(r"guest mirror frame=.*ack=[1-9][0-9]* ", log)
    print("Verified both Arena title routes, guest input acknowledgments, and damage to the guest fighter")
finally:
    for p in games.values():
        if p.poll() is None:p.kill()
        p.wait()
    for stream in [*logs.values(),*readers.values(),*links.values()]:stream.close()
