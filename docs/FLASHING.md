# Flashing Melodrum to the FM-1 — checklist

Current build: **melodrum-1.5.fwsc**, identity **FM-1_31415**
(code 105/567 KiB, RAM 21/96 KiB). The `.fwsc` is a build artifact
(gitignored): rebuild per the README, or use `build/melodrum-1.5.fwsc`
from a checkout that has built it.

## Before you flash

1. **Back up Tessera first.** Open Tessera's web editor and export/save
   your settings and patterns — flashing Melodrum replaces the firmware,
   and you want the way back to be boring.
2. Charge the FM-1 and plug it **straight into the computer** (no hub).
3. Flash-chip note: newer units with the UC25HQ80 chip (JEDEC `0xB36014`)
   broke some older firmwares. Current foma accepts it, and Melodrum is
   built on current foma — but if the installer reports a chip it doesn't
   like, **stop** and note the JEDEC id; don't force it.
   (Yakov's unit is an original FM-1 — his assessment, 2026-11-28 — so
   this newer-chip caveat most likely doesn't apply to it at all.)

**Hosted flasher:** yakov.khalinsky.com/melodrum/fm-1/flash/ is a copy of
foma's `build/web` (Emulator / Install / Rescue) bundling the then-current
.fwsc — refresh that copy in the site repo on each release,
then re-apply the navigation patch to its `index.html`: add
`<a href="/melodrum/fm-1/">← Melodrum home</a>` as the first item of
the header `<nav>`, and a `Cheat sheet` link (class `source`, href
`/melodrum/fm-1/cheat-sheet/`) in the header `.end` div before the
foma Source link — so visitors can always get back.

## Install (any one route)

- **foma dev page:** in a foma checkout with Melodrum's `src/` +
  `firmware.json` copied in, `./fm1 dev`, open the page in Chrome/Edge,
  Install tab, pick `melodrum-1.5.fwsc`.
- **`fm1_install.py`** from the foma repo, pointed at the `.fwsc`.
- **`./fm1 flash`** from the same foma checkout.

## First checks on the device (~10 min)

- [ ] Boot splash shows (~1.6 s), then the main page: EUCLID, 120 BPM.
- [ ] PLAY starts the sequencer (green block), screen playhead moves.
- [ ] USB MIDI into Bitwig (or via RK-006 to the rack): melody on ch 1,
      drums on ch 10 (kick 36 / snare 38 / hat 42).
- [ ] Keys play notes when stopped; bottom octave sets the root.
- [ ] EDIT pages: GEN knobs change the pattern; DRUM fills change the
      groove; SEL/ARP reach hat + accent; OCT ± shifts the window.
- [ ] SAVE, power off/on: settings come back (load-on-boot).
- [ ] SYS: LENGTH 16 — roll window follows; CLOCK EXT with an external
      clock source — header shows its BPM and transport follows.
- [ ] GLO: BLE MIDI on — the FM-1 appears as a BLE MIDI device.
- [ ] HOME on the main page: ABOUT shows version + FM-1_31415 + seed.
- [ ] SYNTH page: cutoff/reso sweep sounds like a filter; ENV bank ADSR shapes the notes; ALGO knob changes the wave.
- [ ] Note any hanging notes (the known v0.1-simple area) — which
      control, what you did just before.

## If anything goes wrong

- **USB rescue:** hold **OCT−** while powering on.
- Two failed boots in a row also drop the unit into rescue automatically.
- Stock firmware **V15** can always be reinstalled (installers verify
  its hash), and Tessera can be reflashed the same way as Melodrum.

## After a good first session

- Hub card screenshot: re-captured from v0.8 after the first flash
  (`node tools/capture_hub_card.mjs`).
- The hub submission pack in `docs/hub-listing.md` is ready to send.
