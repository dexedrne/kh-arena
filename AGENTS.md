# KH2 Arena contributor handoff

The design target is for Roxas, Xion, Sora, Kairi, Riku, and Axel to feel and play the same in campaign and Arena wherever those fighters are supported. Match settings can change starting HP, time, and competitive damage. Keep the core move timings, input behavior, and animation identity consistent. Riku appearances are meant to share one moveset. Kairi and Riku have no Drive Forms. Roster availability varies by mode and installed packs.

## Start here

| Area | Source |
| --- | --- |
| Arena menus and mode state, Friends campaign integration, controller mapping | [settings.c](fl/runtime/settings.c), [multiplayer.h](fl/runtime/multiplayer.h) |
| Rounds, HP, CPU opponents, Guard, Reversal, Light Dash, Practice and challenges | [arena.inc](fl/runtime/arena.inc) |
| Network input, companion actions, host authority and round synchronization | [coop.inc](fl/runtime/coop.inc) |
| Character action banks, shared Riku kit and contact data | [roster.inc](fl/runtime/roster.inc), [arena_roster.h](fl/runtime/arena_roster.h) |
| Xion, Kairi and Axel moveset binding plus existing regression fixture | [friends.inc](fl/runtime/friends.inc), [friends_test.inc](fl/runtime/friends_test.inc) |
| HUD rendering and health portrait timing | [aspect.c](fl/runtime/aspect.c), [arena.inc](fl/runtime/arena.inc) |
| Replay and asset-building source scripts | [proof/](proof/) |

## Current limits and verification

- The primary fighter shares the Xion, Kairi and Axel move binding across campaign and Arena. The online guest still runs on a companion rig with a separate action path. Test both seats when changing PvP.
- Axel can equip chakrams in the campaign. Arena Axel uses the Keyblade. Sora does not have a dedicated Arena slot in this snapshot.
- At this snapshot, the Linux iOS-paths build and Friends fixture passed, the Arena self-test passed 114 checks, and Xion's campaign and Arena runs loaded the same moveset. The Arena run was a short desktop smoke test. This snapshot was not installed on iPhone.
- Preserve wire compatibility and host-authoritative health. Check that the HUD reflects actual HP, the match only ends when the rules call for it, and rematch/reset clears old hits and queued input.
- The replay scripts under `proof/` are source examples. Some require other local project inputs and paths. Raw captures and local test output are stored outside this GitHub snapshot.

## Building

Run the following from a workspace with the runtime dependencies, prebuilt lifted library, and generated build inputs available. The snapshot does not include those prerequisites. See [fl/Makefile](fl/Makefile) for the configurable paths. The binary also needs its game executable and data paths at runtime.

```sh
make -C fl -j4 IOS_PATHS=1 GFX_VKD3D=1 GEN_PREBUILT=1 LIFTLIB=/path/to/libkh2lifted.a
KH_EXE=/path/to/kh2fm.exe KHNMC_DATA=/path/to/data ./fl/khnmc-iospaths --selftest
```

Keep game files, binaries, signing material, private machine handoffs, and raw captures out of Git. Use a fresh clone for work that refers to the rewritten `dexedrne` GitHub histories.
