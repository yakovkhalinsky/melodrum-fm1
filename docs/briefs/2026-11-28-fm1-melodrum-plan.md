# Brief — FM-1 firmware: Melogen + DrumMap ("Melodrum")

Date: 2026-11-28 · Status: v0.1 built — host tests pass AND a real `.fwsc` was produced
(see Update at the end; the Docker route below is still the canonical one)

## What the source apps are (verified from this repo)

- **Melogen** (`apps/melogen/`, ~1,400 lines of JS): a melody *generator + piano-roll
  editor*. Four deterministic generators — Random-in-scale, Markov (order 1–3, from the
  current pattern or a built-in 8-motif bank), Euclidean (Bjorklund pulses/steps/rotate,
  pitch walk/cycle/random), Contour/arp (up/down/up-down/down-up/random) — over 12 scales,
  with a Mulberry32 seeded PRNG: *same seed → same notes*. Notes are
  `{pitch, start (beats, float), duration, velocity}`. Host-bound parts: piano-roll canvas,
  Web Audio synth, Web MIDI, localStorage. Portable core: `notes.js` + `scales.js` +
  `generators.js` (~475 lines).
- **DrumMap** (`apps/drummap/`, engine 179 lines + 382 lines of tables): a faithful JS port
  of the Phazerville/O_C Hemisphere `DrumMap.h`, itself Mutable Instruments **Grids**:
  two drum channels traverse a 5×5 map of rhythm nodes, bilinearly faded
  (`U8Mix = (b*mix + a*(255-mix)) >> 8`, incl. the `uint8_t x<<2` truncation quirk);
  fire when `level > ~fill`; per-part chaos re-rolled at step 0; channel B can be an
  *accent* gate on channel A's part (fires only above level 192); 32 steps; Grids2 table
  by default, classic Grids selectable; outputs GM drums 36/38/42. The JS engine is
  already a 1:1 transliteration of the C++ original, so a C port can be bit-exact.
  Pattern data is GPL-3.0 (Mutable) — see Licensing.

## FM-1 hardware / firmware path (researched 2026-11-28)

- The FM-1 is **not** a foot controller: it's a pocket FM synth / groovebox
  (~27 velocity keys F3–G5, 7 encoders + master knob, 14 buttons, 240×240 colour screen,
  key/button LEDs, internal battery).
- **MCU: JieLi AC791N (WL82)**, dual-core `pi32v2`. Treat as **integer-only**: no FPU /
  float lib, no 64-bit division, no libc (`printf`/`malloc`/`sin`) in the foma rules —
  one source claims an FPU, foma's build *refuses* floats, so integer-only is the safe rule.
  ~96 KiB RAM for app variables + ~200 KiB pool; `audio()` budget 5.8 ms / 256 frames.
- **MIDI I/O — important correction to the original assumption:** USB MIDI in/out,
  **TRS jack is MIDI IN only (there is no TRS/DIN MIDI out)**, optional BLE MIDI.
  So driving a eurorack needs USB (computer, USB host, or a USB-MIDI→CV/DIN bridge
  such as the RK-006 Yakov already owns), not a DIN cable out of the FM-1.
- **Tessera** (github.com/Rastapopolix/tessera, GPL-3.0, v3.7.6 at research time) is
  Yakov's current firmware: a generative sequencer (13 generators incl. Markov, Euclid
  and "Atlas", a Grids drum map) forked from Melodee ← **Felucca**. It proves the whole
  path — and notably already contains cousins of both apps. Melodrum's point is
  *Yakov's own* Melogen generators + the faithful DrumMap, in a small, hackable build.
- **Build/flash path:** firmware is a `.fwsc` package (JieLi UFW container), flashed over
  USB via a Chrome/Edge Web-MIDI installer, or `fm1_install.py`, or foma's `./fm1 flash`.
  Recovery is well-trodden: hold OCT− at power-on for USB rescue; two failed boots enter
  rescue automatically; stock V15 can always be reinstalled (hash-checked by installers).
  Known risk: newer units with UC25HQ80 flash (JEDEC `0xB36014`) broke some older
  firmwares — recent foma/Felucca platforms accept it; check before flashing.
- **Base platform chosen: foma** (github.com/konsumer/foma, GPL-3.0) — "Dinghy made
  smaller": the proven Felucca platform (via SLOOP) under an Arduino-style API
  (`setup()` / `loop()` / `audio()` in `platform/fm1.h`), a Docker toolchain
  (`konsumer/foma-toolchain`, the *only* install needed), a browser emulator (the same
  code compiled to Wasm — test without hardware), and installer+rescue pages.
  Alternatives considered: building directly on Tessera/Felucca (huge codebase, wrong
  shape for a small two-engine firmware); fm1-base (MPL-2.0, cleaner licence, but a
  younger, lower-level API — a possible later port); M-VAVE's official fm1_open SDK
  (binary lib eats most of flash on the foma `mvave` platform, ~46 KiB left).

## Where the project lives

Originally planned as `firmware/melodrum/` inside the midi repo; **superseded
2026-11-28: Yakov moved both firmwares to their own repositories** — this project
is now `github.com/yakovkhalinsky/melodrum-fm1`. The C port still tracks the JS
originals in the midi repo's `apps/`; the generators read them from a sibling
`../midi` checkout or `$MIDI_REPO`.

## Architecture

```
(repo root)
  firmware.json        foma manifest: name MELODRUM, identity FM-1_94 (provisional)
  src/
    melogen.h/.c       integer port of notes/scales/generators (beats in 1/64 units)
    drummap.h/.c       bit-exact port of apps/drummap/js/engine.js
    drummap_data.h     GENERATED from apps/drummap/js/data.js (tools/gen_drummap_data.js)
    main.c             foma glue: panel, screen, clock, step sequencer, MIDI out, preview voice
  tests/               host tests (plain gcc): C logic vs golden vectors from the JS
  tools/               golden-vector + table generators (node)
```

- **Everything runs on the FM-1's own MCU.** No companion. Sequencing is driven from
  `audio()` via foma's MIDI-clock helper (24 ppqn; a 16th = 6 ticks): on each 16th,
  DrumMap advances one step (it expects 8 ppqn-style edges in the original; here one
  16th = one DrumMap step, 32 steps = 2 bars) and Melogen plays the notes scheduled
  at that step from its generated 32-step pattern (regenerated on demand, not per-step).
- **MIDI out (USB, + BLE if enabled later):** Melogen on ch 1, DrumMap on ch 10
  (GM 36/38/42, accent = velocity boost, matching the web app). Clock out optional.
- **Preview voice on-device** (so it makes sound standalone, like Tessera does):
  deliberately tiny — one decaying sine/triangle voice for melody, sine-drop kick /
  noise snare / noise hat. This is a placeholder, not an FM engine.
- **Controls (v0.1 mapping):**
  - PLAY: start/stop + clock start/stop · SEQ button: regenerate melody (new seed
    variation) · REC: regenerate with a fresh random seed
  - KNOB1..4 (encoders): Melogen density, DrumMap X, DrumMap Y, tempo (when internal)
  - SELECT encoder: choose parameter page (MELO / DRUM / GLOBAL), push via SEL button
  - Keys: transpose root (C..B in the bottom octave) / play notes manually when stopped
  - Screen: two mini level-charts (DrumMap), current generator/scale/seed, step LEDs
- **Persistence:** settings (seed, scale, fills, X/Y, tempo) via `settings_load/save`,
  saved only on explicit SAVE button (flash wear + 50 ms audio stall — never per-change).

## Porting rules (JS → C)

- Beats as integers in 1/64-beat units; step/gate options are all binary fractions, so
  the conversion is exact. Density/velocity jitter use fixed-point forms of the JS
  float maths (documented per-call in `melogen.c`); the PRNG is Mulberry32 on `uint32_t`,
  identical to the JS. DrumMap is bit-exact by construction (all-integer original).
- No floats, no 64-bit division, no malloc, static buffers only
  (max 128 generated notes — bounded, checked).

## Build & flash (Yakov runs these)

```sh
# one-time: clone foma next to this repo, copy our src in (see firmware README)
# build + emulator + installer:
./fm1 dev        # Docker only requirement; open http://localhost:8000
./fm1 build      # -> build/MELODRUM-0.1.fwsc
./fm1 flash      # or use the Install tab of the dev page (Chrome/Edge, USB)
```
Before flashing: back up the FM-1 from Tessera's web editor, check the flash-chip
warning above, keep the unit charged and plugged straight into the computer.

## Risks / unknowns

1. **Not yet run on hardware / in the emulator UI** — the `.fwsc` built cleanly with
   the real JieLi toolchain (see Update), and the logic is host-verified, but nobody
   has flashed it or played it yet. First flash is Yakov's, with a Tessera backup first.
2. **Identity — resolved 2026-11-28:** the original `FM-1_94` stem was claimed on the Firmware Hub (Bytemania FM-1_94[1-9]); Yakov picked the free stem `FM-1_3141` (v0.1 reports FM-1_31411). ~~confirm it's unclaimed on the FM-1 Firmware~~
   Hub before sharing a build.
3. **Flash-chip variant** (UC25HQ80) on Yakov's specific unit is unknown.
4. **Second-core defect** noted by fm1-base docs: foma's standard build is fine for
   Tessera-class firmwares; if a unit crashes, Tessera ships a single-core variant —
   Melodrum may need the same fallback (foma platform option, not yet exercised).
5. **Licence mix:** Grids pattern data GPL-3.0, foma platform GPL-3.0, DrumMap applet
   MIT, Melogen is Yakov's own. Net: ship Melodrum as GPL-3.0 (see LICENSING note in
   the firmware README). fm1-base (MPL-2.0) is the escape hatch if that ever matters.
6. Manual key playing + sequencer note-off bookkeeping is v0.1-simple (fixed gate
   lengths); hanging-note edge cases need a hardware session to shake out.

## Next steps

- [ ] Flash v0.1, verify MIDI out over USB into Bitwig / RK-006 → eurorack.
- [ ] Try it in the foma emulator (`./fm1 dev`) and tune the screen/controls.
- [ ] Then: Markov source = live pattern, per-generator pages, BLE MIDI option.

## Update — 2026-11-28, first build

The build VM had no Docker, so the foma toolchain was replicated directly:
JieLi's official Linux toolchain tarball (`pkgman.jieliapp.com/s/linux-toolchain`,
clang 4.0.1 for pi32v2) + foma's `tools/build.py` run natively, with `zig cc`
(pip `ziglang`) shimming the `clang --target=wasm32` emulator build. One real
platform nit found and fixed: `rng_jitter()` used a 64-bit division, which the
FM-1 build refuses (no libgcc) — now a 64-bit multiply + arithmetic shift.

Result: **build OK** — emulator `firmware.wasm` 116 KiB; **`melodrum-0.1.fwsc`,
identity `FM-1_941`, code 60 of 567 KiB, RAM 13 of 96 KiB, pool 127 of 336 KiB.**
The `.fwsc` is a build artifact (gitignored); rebuild with the steps in the
firmware README.
