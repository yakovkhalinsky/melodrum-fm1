# Status — Melodrum

**2026-11-28: v0.1 built.** Real JieLi build produced `melodrum-0.1.fwsc`
(identity FM-1_941; code 60/567 KiB, RAM 13/96 KiB). Host tests all pass
(JS golden vectors for Melogen Random/Euclidean/Contour + DrumMap, Markov
determinism, stub-platform smoke test of main.c).

Not done yet:
- [ ] First flash + on-device check (Yakov) — MIDI out over USB, screen, controls.
- [ ] Emulator session (`./fm1 dev`) to polish screen layout.
- [ ] Confirm identity FM-1_94 is unclaimed on the FM-1 Firmware Hub before sharing builds.
- [ ] v0.2 candidates: Markov from the live pattern, generator parameter pages
      (pulses/steps, fills, chaos on encoders), BLE MIDI option, settings load on boot
      (currently save-only), note-off edge cases from hardware testing.
