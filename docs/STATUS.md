# Status — Melodrum

**2026-11-28: v0.1 built.** Real JieLi build produced `melodrum-0.1.fwsc`
(identity FM-1_941; code 60/567 KiB, RAM 13/96 KiB). Host tests all pass
(JS golden vectors for Melogen Random/Euclidean/Contour + DrumMap, Markov
determinism, stub-platform smoke test of main.c).

**2026-11-28 (later): v0.2 UI implemented.** Yakov reviewed v0.1 in the foma
emulator (chunky mirrored-screen copy hosted on pizzabox :8000) and chose a
true mini piano-roll over chunky step blocks. draw() rewritten: header
(play block, generator, BPM), scale/seed line, piano roll (rows = the
scale's own pitches via mg_scale_pitches, 32 16th-step columns, note width
= duration, playhead column shaded + accent-green notes), 3-row DrumMap
dot lane (precomputed from a cloned dm_t — exact while chaos is 0), and
DENS/DM X/DM Y bar tiles; encoder changes pop the new name up big for 1 s.
Host tests pass; rebuilt .fwsc (code 61/567 KiB) + emulator wasm (130 KiB);
emulator redeployed for review. Brief: docs/briefs/2026-11-28-ui-layout.md.

Not done yet:
- [ ] First flash + on-device check (Yakov) — MIDI out over USB, screen, controls.
- [x] Emulator session to polish screen layout (v0.2 piano-roll, above).
- [ ] Confirm identity FM-1_94 is unclaimed on the FM-1 Firmware Hub before sharing builds.
- [ ] v0.2 candidates: Markov from the live pattern, generator parameter pages
      (pulses/steps, fills, chaos on encoders), BLE MIDI option, settings load on boot
      (currently save-only), note-off edge cases from hardware testing.
