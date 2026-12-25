# KH2 PvP Arena

One-on-one fights, practice and solo challenges in Kingdom Hearts II Final Mix. Arena is part of [Friends May Cry](https://dexedrne.github.io/friends-may-cry/), sits in the title menu and is still being worked on. This repo holds its source.

## play it

You need the Steam KH 1.5+2.5 collection and [OpenKH Mods Manager](https://openkh.dev/tool/GUI.ModsManager/), set up for KH2 with Panacea. Back up your saves and play in a fresh slot.

1. Download [Windows Arena Preview 49](https://github.com/dexedrne/dexedrne.github.io/releases/download/v0.1.6-preview.49/friends-may-cry-v0.1.6-preview.49-openkh.zip) (1.4 GiB) and leave it zipped.
2. In Mods Manager press **+**, choose **Select and install Mod Archive** and pick the zip. Enable it, and disable Roxas May Cry, NMC and older Friends builds.
3. Choose **Mod Loader → Build and Run**, then **Arena** in the title menu. **B** attacks and **A** jumps.

It is an early preview. Menus and combat have automated tests. Live play and online matches on Windows still have to be tested by hand.

## modes

- **Practice** and **Combo Dummy**: spar with the CPU or drill combos on a dummy. R3 resets the drill.
- **Level 1 Gauntlet** and **Solo Riku**: three fights in a row, starting with 20 or 40 HP.
- **Network Versus**: one on one against a friend, up to 360 HP, with round timers and rematches.
- **Watch CPU Match**: only in the native build, not in the Windows zip.

## play a friend

Both PCs need the same zip and have to be on the same network.

1. On one PC with Python 3, copy `relay.py` out of the zip and run `py -3 relay.py --bind 192.168.0.10` in PowerShell, with that PC's own address. Keep it running. It uses UDP port 39751.
2. On both PCs close the game and Mods Manager. In PowerShell run `$env:KHNMC_COOP_RELAY = "192.168.0.10"`, start Mods Manager from that window, then Build and Run.
3. One player picks **Network Versus → Host / Join → Host arena** and shares the 16-digit invite. The other picks **Join by code**. Both choose **Enter arena**.

## the source

`fl/runtime` is the C code, `proof` has the replay and asset scripts. It does not build from this repo alone: you also need a KH2 runtime workspace and your own game files, which are not in here. Start with the [contributor notes](AGENTS.md). Controls and drills are in [FORMS.md](FORMS.md), open work is in [BACKLOG.md](BACKLOG.md).

More Kingdom Hearts mods and tools: [vyvanse.beer/kh-mods](https://vyvanse.beer/kh-mods/)
