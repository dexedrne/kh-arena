# KH2 Arena backlog

The goal is for each fighter to feel like the same character in Friends Are Everything and Arena. Cover Roxas, Xion, Sora, Kairi, Riku, and Axel wherever they are playable. Track each result by fighter, mode, seat, and build so a pass for one version never stands in for another.

## P0 — Verify fighters and keep matches playable

- [ ] **Model scale and collision.** Compare the six fighters in the same room, camera, idle stance, and ground plane. Use Roxas and Xion as the scale reference for Axel in Friends Are Everything. Check Kairi’s boots and ankles from the front and side. Measure where each fighter can hit and be hit at the same spacing in Arena. Include the compact Riku and Dark Riku opponent meshes in the visual pass.
- [ ] **Rigging and weapon grip.** Check shoulder, elbow, wrist, finger, hip, knee, and foot deformation in idle, run, jump, landing, stagger, and knockdown. Verify the weapon grip and alignment through the full swing. Check hand changes and second weapons on fighters that dual-wield. Repeat when entering or leaving a supported Drive Form.
- [ ] **Animation and hit timing.** Replay ground and air strings, finishers, Jump, Guard, Reversal, Light Dash, and recovery. Confirm the expected clip plays, hits align with visible contact, and a whiff leaves the intended recovery. Check Kairi’s idle and battle voice and Axel’s ground and air follow-ups. Audit every Riku appearance against the shared move timings and its own rig.
- [ ] **Campaign and Arena input parity.** Verify B confirms and attacks, and A cancels and jumps. Compare tap timing, combo buffering, direction changes, movement, lock-on, Guard, Reversal, and Light Dash across campaign, Arena Practice, and both Network Versus seats. Identify differences caused by the guest companion rig. Check the campaign-only Axel chakram path and decide how to support that loadout in Arena.
- [ ] **Match state.** Run a full Versus match at 360 HP and a Critical match. Check health against actual damage, healing, Once More, KO, and timeout. Confirm rematch, reconnect, and Gauntlet Level 1 start, end, and reset correctly. Check that the Arena match HUD shows health without combat-stat overlays.

## P1 — Tune gameplay feel and close roster gaps

- [ ] **Same matchup, both seats.** Run three games per seat with the same two fighters. Note openings that feel unreliable, dropped inputs, pushback, hitstun, camera behavior, and fight length. Compare those notes with the replay before changing frame data or damage.
- [ ] **Practice and CPU sparring.** Check passive dummy, air reset, saved positions, and Guard and Reversal responses. Verify Hard, Expert, and Master use the same move rules as a player and leave punishable openings. Use Practice for combo measurements.
- [ ] **Riku roster and forms.** Verify selection exposes one Riku moveset with an appearance choice. Keep Drive Forms disabled for Riku and Kairi. Test the supported Drive and dual-wield transitions for the other fighters. Identify what is needed for a standalone Sora slot and verify Sora’s existing actions wherever he is playable.
- [ ] **Device pass.** Repeat the short controller and gameplay checks on an iPhone. Check the bottom-right portrait and HP/MP readability, the opponent HP at the top, and the inputs needed to complete a match.

## Verification notes

Use a short replay or log for every pass. Capture a front and side view for model and rig checks. Record the build, arena, fighter and appearance, mode, seat, controller, and expected versus observed result. For gameplay changes, test a hit, a whiff, and a defensive response before marking the item done.

| Verified so far | Still open |
| --- | --- |
| Xion, Kairi, and Axel share the primary move-binding path across Friends and Arena. | Full move-by-move campaign comparison and Network Versus guest parity. |
| Desktop CPU Watch loaded and rendered Kairi against both compact opponent models. Riku and Dark Riku each retained the same 227-joint skeleton and material slots. These lighter meshes resolved the desktop load crash against Kairi and keep their collision and move data. The compact and previous silhouettes overlapped 97.5–98.1% across front and side idle, Crosscut contact, and Guard samples. | Full-clip rigging, grip, and recovery review across all appearances, plus Network Versus and iPhone runs. |
| Riku and Dark Riku retained identical baked weapon geometry, weighting, and 227-joint skeletons. All 12 shared clips decoded, with 336 poses per appearance. | Judge hand contact and clipping through each move for the rest of the roster. |
| On Kairi, reviewed idle and run boots and hand close-ups in four attack clips. Applied a closed right-hand grip to 344 poses across nine attack clips. The weapon track and attack events were byte-identical. The Friends fixture loaded both versions of the pack. | Review the stock idle stance and compare weapon contact in live campaign, both Versus seats, and on iPhone. |
