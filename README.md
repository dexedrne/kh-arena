# KH2 PvP Arena

Friends May Cry Arena is a work-in-progress PvP and practice mode for Kingdom Hearts II Final Mix. Open **Arena** from the title menu. **B** confirms and attacks. **A** cancels and jumps.

For Steam KH2 on Windows, download [OpenKH Arena Preview 48](https://github.com/dexedrne/friends-may-cry/releases/tag/v0.1.6-preview.48) and follow the [install guide](https://github.com/dexedrne/friends-may-cry#install-with-openkh). For Network Versus, both players use the same ZIP and the host runs the relay from that build. The Windows mod source is in the [Friends May Cry repository](https://github.com/dexedrne/friends-may-cry/tree/main/pc/native).

## Play modes

- **Network Versus** supports one-on-one matches with configurable HP up to 360, round timers, and rematches.
- **Practice** has a combo dummy with saved positions, air resets, and configurable defensive responses.
- **Watch CPU Match** lets you pick two fighters and watch their Guard, Reversal, and Light Dash decisions at different difficulties.
- **Level 1 Gauntlet** and **Solo Riku** are single-player challenge ladders.

## Current work

The goal is consistent movesets and input timing across Friends Are Everything and Arena. Xion, Kairi, and Axel share the primary fighter’s moveset binding across the two modes. Riku's shared kit uses appearance choices, and Riku and Kairi have Drive Forms disabled.

Kairi’s right-hand grip was corrected across nine ground and air attacks. The weapon track and hit events are byte-identical to the previous pack. Lighter Riku and Dark Riku opponent meshes resolved the desktop load crash against Kairi while retaining their skeleton, collision, and move data.

The latest Linux build passed **114 Arena checks**. Desktop replays loaded the corrected Kairi pack in campaign and Arena. Full online guest parity, Axel’s Arena chakram loadout, and iPhone testing are still open. See the [Arena backlog](BACKLOG.md) for the verification checklist.

## Build and contribute

This repo contains the Arena runtime source and build and replay scripts. Building requires a matching KH2 runtime workspace and generated inputs. Running requires your own supported KH2 Final Mix game files. Game data, compiled builds, and raw captures stay outside the repository. Start with the build instructions and standalone checks in the [contributor and agent handoff](AGENTS.md). The [controls and prototype notes](FORMS.md) document the drills and earlier Drive experiments.

## Related KH projects

- [NMC Recomp / KH2 runtime](https://github.com/dexedrne/nmc-recomp)
- [Roxas May Cry / Campaign mod](https://github.com/dexedrne/roxas-may-cry)
- [Nobody May Cry, decomposed](https://github.com/dexedrne/nmc-decomposed)
- [NMC Fixed](https://github.com/dexedrne/NMC-Fixed)
- [KH2 progress flag compiler](https://github.com/dexedrne/KH2-Progress-Flag-Compiler)
- [KH2 save converter](https://github.com/dexedrne/kh2fm-save-converter)
- [KH 358/2 Days runtime](https://github.com/dexedrne/khdays-port)
