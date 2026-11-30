# KH2 Arena contributor handoff

The design target is for Roxas, Xion, Sora, Kairi, Riku, and Axel to feel and play the same in campaign and Arena wherever those fighters are supported. Match settings can change starting HP, time, and competitive damage. Keep the core move timings, input behavior, and animation identity consistent. Riku appearances are meant to share one moveset. Kairi and Riku have no Drive Forms. Roster availability varies by mode and installed packs.

See the [Arena backlog](BACKLOG.md) for the verification checklist and open gameplay work.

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
- A fresh clone built on Linux with the inputs below and passed the full runtime self-test, including all 114 Arena checks. The Friends fixture passed in the development workspace, and Xion's campaign and Arena runs loaded the same moveset. The Arena run was a short desktop smoke test. This snapshot was not installed on iPhone.
- Preserve wire compatibility and host-authoritative health. Check that the HUD reflects actual HP, the match only ends when the rules call for it, and rematch/reset clears old hits and queued input.
- The replay scripts under `proof/` are source examples. Some require other local project inputs and paths. Raw captures and local test output are stored outside this GitHub snapshot.

## Checks you can run from this clone

The rules fixtures need only a C compiler. The Drive fixture covers the historical prototypes documented in FORMS.md. The Shadow Counter fixture covers timing and wire expiry used by Arena.

```sh
checks=$(mktemp -d)
for test in drive-rules shadow-counter-rules; do
    cc -std=c11 -Wall -Wextra -I fl/runtime "proof/$test.c" -o "$checks/$test" || exit
    "$checks/$test" || exit
done
```

## Building

Use a matching KH2 runtime workspace for `fl/tools/`, `fl/lifter-rt/`, `fl/lifted/`, and `fl/gen/`, plus the `libkh2lifted.a` archive. The prebuilt build uses the generated source and tables in `fl/gen/`. The Linux graphics build also needs vkd3d and Vulkan headers, which can be set with `VKD3D_PREFIX` and `VKHEADERS_PREFIX`. See [fl/Makefile](fl/Makefile) for path overrides. The binary needs the matching game executable and your own game data at runtime.

```sh
make -C fl -j4 IOS_PATHS=1 GFX_VKD3D=1 GEN_PREBUILT=1 LIFTLIB=/path/to/libkh2lifted.a
run=$(mktemp -d)
mkdir -p "$run/home/Documents" "$run/tmp"
KH_APP_HOME="$run/home" KH_TMPDIR="$run/tmp" \
    KH_EXE=/path/to/kh2fm.exe KHNMC_DATA=/path/to/data ./fl/khnmc-iospaths --selftest
```

Keep game files, binaries, signing material, private machine handoffs, and raw captures out of Git. Use a fresh clone for work that refers to the rewritten `dexedrne` GitHub histories.
