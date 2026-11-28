# Status — Melodrum

**2026-11-28: v0.1 built.** Real JieLi build produced `melodrum-0.1.fwsc`
(identity FM-1_31411 — stem changed 2026-11-28, see below; code 60/567 KiB, RAM 13/96 KiB). Host tests all pass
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

**2026-11-28 (design): colours / icon / boot / info brief landed.**
Settled RGB565 palette proposed (v0.2 core unchanged, new MID grey +
per-page accents for v0.3), three icon concepts generated in
`docs/design/` (A piano-roll, B tile-M, C DrumMap path), boot splash
specified for rect/line primitives (foma has no bitmap API), ABOUT view +
hub listing text drafted. Awaiting Yakov's pick — brief:
docs/briefs/2026-11-28-design-colours-icon-boot.md.
Hub card image DECIDED 2026-11-28 (Yakov): a screen screenshot, matching
the hub majority — captured from the real v0.3 firmware framebuffer
(playing, RANDOM, seed 42) as docs/design/hub-card-screen.png.

**2026-11-28 (later): v0.3 built.** GEN + DRUM parameter pages and settings
load-on-boot, per Yakov's pick. EDIT cycles MAIN → GEN → DRUM, HOME returns.
GEN page knobs follow the generator (Euclid: pulses/steps/rotate/pitch mode;
Markov: order/source/density/gate; Contour: direction/octaves/density/gate;
Random: density/gate/velocity/octave). DRUM page: FILL A, FILL B, CHAOS,
pattern SET (Grids2/Classic) on knobs; SEL cycles channel A part
(kick/snare/hat), ARP cycles channel B (snare/hat/kick/accent) — this also
makes the hat reachable, which it wasn't in v0.1/v0.2 (modes were fixed
kick+snare). OCT ± shifts the octave window on any page. Settings now load
on boot (magic-tagged "ME03" record covering all parameters; SAVE writes
it). firmware.json version 0.3 → identity FM-1_31413; fwsc code 65/567 KiB;
host tests pass; emulator redeployed. Note: with CHAOS > 0 the drum lane is
the base pattern, not an exact preview (chaos re-rolls per loop on-device).
main.c is 361 lines — splitting the pages into a ui.c is the next tidy-up
candidate if it grows again.

**2026-11-28 (later still): v0.4 built.** MIDI clock + input, on foma's
clock helper (firmware.json midi_clock: true). The sequencer is now driven
by clock_events() in audio() (24 ticks/beat, 3 ticks = a 32nd) instead of
its own sample counter; events apply at block start (<= 1 block jitter).
New SYS page (EDIT cycles MAIN/GEN/DRUM/SYS): CLOCK INT/EXT (follow USB or
TRS clock + transport; header shows the followed BPM, EXT until one is
seen), LENGTH 4/8/16 beats (melody pattern; drums keep their 32-step loop;
the roll window follows the playhead, window number at the roll's right),
SYNC OUT (clock + transport over USB), NOTES IN (MIDI notes thru; when
stopped, a played note also sets the root, like the keys). PLAY in EXT
mode just shows "EXT CLOCK" — transport belongs to the source. Settings
record bumped to "ME04" with the new fields. Identity FM-1_31414; fwsc
code 66/567 KiB; host tests pass (stub platform gained a 120 BPM clock);
emulator redeployed.

**2026-11-28 (v0.5): design brief implemented.** Palette per brief s1:
MID grey (empty drum-lane cells now show as small MID dots), per-page
accents (MELO amber on GEN, DRUM cyan on DRUM, GEN violet on SYS) on tile
values/bars and page-title blocks; green stays transport-only (the page
titles no longer use it). Boot splash per brief s3.3 (concept A redraw,
1,600 ms, any input dismisses) with version/identity centred via
text_width; identity comes from build.py's FELUCCA_ID on device and is
reconstructed (stem + version digit) in the emulator build, which does
not get that define. ABOUT view per s4.1: HOME on the main page opens it
(name, version, reported identity, live seed, channels, credits/GPL);
any input exits. Also fixed: the v0.4 pattern LENGTH was not windowed in
the piano roll (notes past step 32 were clipped) — the roll now follows
the playhead window. Identity FM-1_31415; code 68/567 KiB; tests pass.

**2026-11-28 (v0.6): BLE MIDI.** firmware.json bluetooth: true; **GLO**
toggles BLE MIDI (bt_enable(BT_MIDI) applied in loop, so a settings-loaded
ON state also takes effect at boot). BLE flows through the same
midi_read/midi_send/clock paths as USB (clock follow MIDI_ANY includes
BLE). Persisted in the ME04 record's pad bit 0 — no format bump needed.
State shown on the SYS page. Cost: code 68 -> 100 KiB, RAM 14 -> 21 KiB
(the BLE stack); still comfortable. Identity FM-1_31416; tests pass;
emulator redeployed (BLE itself is hardware-only to verify).

**2026-11-28 (phases complete): ui.c split + flash pack.** The screen
and page editors moved out of main.c into src/ui.c (shared state in
src/ui.h); main.c is 219 lines, device build identical in size, tests
pass — no behaviour change. docs/FLASHING.md is the first-flash
checklist (Tessera backup, chip note, three install routes, 10-minute
device checks, rescue paths) and docs/hub-listing.md holds the hub
submission pack (text updated for clock/BLE; identity FM-1_31416).
Everything in the original plan brief is now built: engines, piano-roll
UI, per-generator pages, settings load-on-boot, MIDI clock in/out +
notes in, BLE MIDI, design palette/splash/ABOUT.

**2026-11-28 (v0.7): synth sound control.** The placeholder sine preview
is now a real little synth (Yakov's call: filter, env, filter env). Mono
voice: oscillator (SINE/TRI/SAW/SQUARE) -> resonant lowpass (integer SVF,
coefficients per block) -> ADSR; a separate filter envelope (fast attack,
adjustable decay + amount) sweeps the cutoff. New SYNTH page (EDIT cycle
is now MAIN/GEN/DRUM/SYNTH/SYS): FILTER bank on the knobs (CUTOFF, RESO,
FILT ENV, ENV DECAY), **ENV** button switches to the AMP ENV bank
(ATTACK/DECAY/SUSTAIN/RELEASE), **ALGORITHM** encoder picks the wave.
Note-off (gate end or transport stop) now runs the release stage instead
of cutting. All nine parameters persist (settings record ME05; pre-v0.7
saves are ignored). Defaults are SAW through a fairly open filter, so it
sounds alive out of the box. Smoke test now also asserts audible output.
Identity FM-1_31417; code 102/567 KiB, RAM 21/96 KiB; emulator redeployed
— the synth is hearable there (Switch on, PLAY).

**2026-11-28 (v0.8, after Yakov's first flash of v0.7 — "looks good"):
more drum control.** The DRUM page gains banks, cycled with **ENV** like
the SYNTH page: MAP (fills/chaos/set, as before), MIX (kick/snare/hat
levels — a level of 0 mutes the part entirely, MIDI included — plus
accent velocity), SOUND (kick tune + kick/snare/hat decay for the
preview voices). **Swing** is on the ALGORITHM encoder (DRUM page):
tick-level, odd 16ths pushed late, loop length preserved; it grooves
the melody too, since both share the step grid. All of it persists
(settings ME06). Also recorded: Yakov's unit is an original FM-1, and
he flashed v0.7 himself via the web installer from Windows.
Identity FM-1_31418; code 103/567 KiB; emulator redeployed.

**2026-11-28 (v0.9): key mutes.** The group of three black keys in the
upper octave — F#4 / G#4 / A#4 (keys 13/15/17, the top row) — now toggle
kick / snare / hat mutes instead of playing notes: the key's LED lights
while its part is muted, a popup confirms, the drum-lane row greys out,
and the state persists (ME06 spare bits, no format bump). The upper
group was chosen so the bottom octave's root-setting keys are untouched.
Identity FM-1_31419; code 103/567 KiB; emulator redeployed.

**Panel reservations (Yakov, 28 Nov 2026):** the FX button is RESERVED
for future effects work — do not assign it. (An earlier note here named
LFO as the XOX home; Yakov then chose ARP instead — see v1.0.)

**2026-11-28 (v1.0, FM-1_31410): XOX step sequencer + mute move.** ARP
now opens a STEP page (sixth page in the EDIT cycle): two XOX channels
(kick, snare), 16 steps edited with the 16 white keys — press cycles
off → on → accent → off, key LEDs mirror the selected channel's steps,
SEL flips channel, ARP (on the page) cycles DrumMap channel B as
before, ALGORITHM is swing, knobs are levels + accent velocity. A
channel with any step set replaces DrumMap for that part (the 16 steps
loop twice over the 32-step cycle); clear all its steps and DrumMap
takes over again. Hat always stays on DrumMap. Mutes moved to the
first (leftmost) group of three black keys (F#3/G#3/A#3) as Yakov
asked, and a v0.9 bug is fixed: its key handling only ran while
stopped, so mutes were dead during playback — v1.0 handles mutes and
STEP editing live. Settings ME07 (XOX patterns saved; older saves do
not carry over). Code 104/567 KiB; emulator redeployed.

**2026-11-28 (v1.1, FM-1_31411): key backlight.** At Yakov's request,
setup() now calls the platform's led_backlight(1): every key and
button glows dimly, so unselected keys stay readable; selected steps
and active mutes still light at full brightness on top of it. One
functional line; settings stay ME07, so v1.0 saves carry over.

**2026-11-28 (v1.2, FM-1_31412): beat markers on the STEP grid.** At
Yakov's request, steps 1/5/9/13 now carry a small marker tick above
the grid and a brighter frame when empty, so the beats are easy to
find while tapping patterns in. Draw-only change; ME07 saves carry.

**2026-11-28 (v1.3, FM-1_31413): the layout proposal, adopted in
full.** EDIT order is now MAIN → DRUM → STEP → GEN → SYNTH → SYS;
ALGORITHM sets swing on MAIN and the octave range on GEN; SEL cycles
the generator on GEN; the keys play along during playback; SYS knobs
are direction-aware (cw = EXT/ON); settings autosave ~2 s after the
last panel change (SAVE still saves immediately); PLAY and ARP button
LEDs show state. FX and LFO remain reserved (effects / a future synth
LFO). ME07 saves carry over.

**2026-11-28 (v1.4, FM-1_31414): kick fix + memorability pack.**
Kick voice was inaudible on Yakov's hardware: the old drum voice was
a single shared voice (hats cut the kick) with a ~21 ms decay at half
level. Now each part has its own voice, the kick renders at full
level, and decays use a per-part exponential law (env -= env>>dsh;
kick tau ~90 ms at the default decay, SOUND-bank decays now span
roughly 10-370 ms across the three parts). Memorability pack (from
the layout review): GEN knobs re-gridded to MANY/LONG/FLAVOUR/WIDE
for Markov and Contour (Random/Euclidean already fit; Random's K4
tile renamed WIDTH), GEN header teaches "SEL:GEN ALGO:WIDTH", the
OCT popup is now SHIFT (vs WIDTH), and ABOUT carries a two-line
controls cheat-sheet above the credits.

**2026-11-28 (v1.5, FM-1_31415): kick sidechain.** Every kick hit
now ducks the synth voice: instant drop to ~38% level, exponential
release over ~190 ms — the classic pump, timed by DrumMap and XOX
kicks alike (muted or zero-level kicks don't duck). Fixed depth and
release for now; a control can follow if Yakov wants one.

Not done yet (all need the hardware / Yakov):
- [x] First flash — done by Yakov 2026-11-28 (v0.7, web installer from Windows; "looks good"). Remaining device checks (EXT clock, BLE, note-offs) continue on v0.8 — docs/FLASHING.md.
- [x] Hub card screenshot re-captured from v0.8 after the flash
      (tools/capture_hub_card.mjs drives the emulator wasm headless —
      same canonical state as the original capture).
- [ ] Submit docs/hub-listing.md to the Firmware Hub (Yakov's step).
- [ ] Note-off edge cases from hardware testing (plan brief risk 6).
- [x] Emulator session to polish screen layout (v0.2 piano-roll, above).
- [x] Identity settled 2026-11-28: the provisional FM-1_94 stem was claimed
      (Bytemania holds FM-1_94[1-9] on the Firmware Hub, sloopDX FM-1_940);
      Yakov picked the free stem **FM-1_3141** (v0.1 reports FM-1_31411).
      foma's build.py forces exactly-3-digit products by convention; the
      package format allows 20 chars and the device identity field is 27
      bytes, so the build uses the recorded patch tools/foma-identity.patch.
      Rebuilt + emulator redeployed with identity FM-1_31411.
- [x] v0.2 candidates, all since landed: Markov live-pattern source (v0.3 GEN
      page), generator parameter pages (v0.3), settings load on boot (v0.3).
      BLE MIDI and note-off edge cases remain — see below.
