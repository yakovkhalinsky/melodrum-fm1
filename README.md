# Melodrum — Melogen + DrumMap firmware for the M-Vave FM-1

A small custom FM-1 firmware that runs this repo's own **Melogen** melody
generators and the **DrumMap** (Grids) drum pattern generator on the device
itself, sending MIDI out over USB (melody ch 1, drums ch 10, GM 36/38/42),
with a tiny preview voice so it also makes sound on its own.

Design brief: [docs/briefs/2026-11-28-fm1-melodrum-plan.md](docs/briefs/2026-11-28-fm1-melodrum-plan.md) ·
Status: [docs/STATUS.md](docs/STATUS.md)

> The FM-1's TRS jack is MIDI **in** only — there is no DIN/TRS MIDI out.
> For eurorack, route USB MIDI via a computer or a USB-MIDI bridge (e.g. RK-006).

## Controls (v1.5)

Six pages: **EDIT** cycles MAIN → DRUM → STEP → GEN → SYNTH → SYS
(performance pages first), **HOME** returns to MAIN — and **HOME** on
the main page opens the ABOUT screen (version, identity, live seed,
credits). A boot splash shows for ~1.6 s at power-on; any input
dismisses it. All keys and buttons glow dimly (backlight); the PLAY
button lights while playing and ARP lights on the STEP page.

| Control | Does |
| --- | --- |
| PLAY | start / stop (sends MIDI Start/Stop) |
| SEQ | next seed variation, regenerate melody |
| REC | fresh random seed, regenerate |
| SAVE | save all settings now (they also autosave ~2 s after the last change; loaded again on boot) |
| SELECT encoder | Melogen generator: Random / Markov / Euclidean / Contour |
| PRESETS encoder | scale (12) |
| OCT − / OCT + | shift the octave window |
| Keys | play notes out (also while playing — play along); when stopped, the bottom octave also sets the root |

MAIN page (piano roll): KNOB1 density · KNOB2 DrumMap X · KNOB3 DrumMap Y · KNOB4 tempo.
The **ALGORITHM** encoder sets swing here too.

GEN page — the four knobs sit on a fixed grid for every generator:
**MANY · LONG · FLAVOUR · WIDE** (how many notes · how long · what
flavour · how wide). **SEL** cycles the generator and the
**ALGORITHM** encoder sets the octave WIDTH (OCT± SHIFTs it):
- Random: density · gate · velocity · width
- Markov: density · gate · source (auto/motif/live) · order (1–3)
- Euclidean: pulses · steps · rotate · pitch mode (walk/cycle/random)
- Contour: density · gate · direction · octaves

DRUM page has three knob banks, cycled with **ENV**: MAP (Fill A ·
Fill B · chaos · pattern set Grids 2 / classic), MIX (kick/snare/hat
levels — 0 mutes the part, MIDI included — and accent velocity), SOUND
(kick tune · kick/snare/hat decay for the preview voices). **SEL** cycles
channel A's part (kick/snare/hat), **ARP** opens the STEP page, and the
**ALGORITHM** encoder sets swing
(odd 16ths late; melody swings too — one step grid). The three black
keys F#3/G#3/A#3 (first group, top left) toggle kick/snare/hat
**mutes** (LED lit = muted; also saved; live during playback).
Every kick hit **sidechain-ducks the synth voice** (instant drop,
~190 ms release) — the pump is part of the sound.

**ARP** opens the **STEP page**: two XOX step-sequencer channels
(kick and snare, 16 steps) edited with the 16 white keys — press a key
to cycle a step off → on → accent → off. A channel with any step set
replaces DrumMap for that part; clear its steps and DrumMap returns.
Hat always stays generative. SEL flips the edited channel; on the
STEP page ARP cycles DrumMap channel B, and the knobs set levels.

SYS page (knobs are direction-aware: clockwise = EXT/ON, anticlockwise
= INT/OFF): KNOB1 clock source (internal tempo / follow MIDI clock in over
USB or the TRS jack, transport included) · KNOB2 pattern length (4/8/16
beats; drums always loop 32 steps) · KNOB3 sync out (send clock +
transport over USB) · KNOB4 notes in (MIDI notes thru; a note played
while stopped also sets the root).

SYNTH page (the on-device preview voice — oscillator → resonant lowpass
→ ADSR, with a filter envelope): knobs are the FILTER bank (cutoff,
resonance, filter-env amount, filter-env decay); **ENV** switches them
to the AMP ENV bank (attack/decay/sustain/release); the **ALGORITHM**
encoder picks the wave (sine/tri/saw/square). All of it is saved.

**GLO** toggles BLE MIDI (a phone/computer can connect to the FM-1 as a
BLE MIDI device; clock follow and notes-in work over BLE too). Off by
default; the choice is saved.

## Verify without hardware

```sh
sh tests/run.sh   # plain cc + node-free: C ports vs golden vectors from the JS apps,
                  # plus a stub-platform smoke test of main.c (PLAY -> MIDI note-ons)
node tools/gen_golden.js        # regenerate tests/golden.h from the midi repo's apps/
node tools/gen_drummap_data.js  # regenerate src/drummap_data.h from the midi repo's apps/drummap
# (generators read the JS originals from a sibling ../midi checkout, or $MIDI_REPO)
```

Host-test status: Random / Euclidean / Contour match the JS note-for-note for
the same seed; DrumMap matches the JS engine event-for-event (both pattern
sets' maths, incl. accent mode); Markov is deterministic and in-scale (its
start-state pick differs from JS — see `src/melogen.c`).

## Build the .fwsc

Canonical route (needs only Docker), from a foma checkout:

```sh
git clone https://github.com/konsumer/foma
cp src/* foma/src/          # from this repo's root
cp firmware.json foma/
cd foma && ./fm1 build    # -> build/melodrum-1.5.fwsc  (identity FM-1_31415; needs tools/foma-identity.patch in the foma checkout)
./fm1 dev                 # emulator + installer at http://localhost:8000
```

No-Docker route (used for the first build, 2026-11-28): download JieLi's Linux
toolchain from `https://pkgman.jieliapp.com/s/linux-toolchain`, put a `clang`
that can target wasm32 on PATH (we used `zig cc` via pip `ziglang`), then
`JIELI_TOOLCHAIN=<toolchain dir> python3 tools/build.py` in the foma checkout.

## Flash (you do this, on your unit)

1. **Back up first** — in Tessera's web editor, save a complete backup.
2. Charge the FM-1, plug it straight into the computer (no hub), data cable.
3. Easiest: `./fm1 flash` in the foma checkout, or open the installer page
   (`./fm1 dev` → Install tab, Chrome/Edge) and pick `melodrum-1.5.fwsc`.
   Or use Tessera's installer / `fm1_install.py` with the same file.
4. Don't unplug while it writes (~a minute).
5. Recovery if anything goes wrong: hold **OCT−** while switching on for USB
   rescue and reinstall; Tessera's installer can also *Return to official V15*.
   Check your unit isn't one of the newer UC25HQ80-flash units that broke older
   firmwares — current foma/Felucca platforms accept that chip, but confirm the
   installer recognises your unit before writing.

## Licensing

Melodrum is GPL-3.0: the foma/Felucca platform is GPL-3.0 and the Grids pattern
data is GPL-3.0 (Mutable Instruments; Grids2 patterns collected by
KittenVillage). The DrumMap applet algorithm is MIT (Ben Rosenbach /
Phazerville). Melogen is Yakov's own work from this repo.
