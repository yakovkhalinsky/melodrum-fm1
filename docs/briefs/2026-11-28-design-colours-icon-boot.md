# Brief — Melodrum design: colours, icon, boot screen, info

Date: 2026-11-28 · Status: **PROPOSED — awaiting Yakov's pick** (palette §1,
icon concept §2). Design only: no firmware code changed by this brief.
Everything below is implementable with the foma primitives that exist today
— flat `rect()` / `frame()` / `line()` / `pixel()` / `text()`, no gradients,
no bitmaps (see §3.1 for the platform check).

Companion files: `docs/design/concept-a-pianoroll.png`,
`docs/design/concept-b-tile-m.png`, `docs/design/concept-c-drummap-path.png`.

---

## 1. Colour palette (RGB565)

### 1.1 Settled core

| Role | Name | RGB565 | RGB888 source | Replaces / notes |
| --- | --- | --- | --- | --- |
| Background | `BG` | `0x0000` | 0, 0, 0 | unchanged (BLACK) |
| Panel / grid shade | `SHADE` | `0x2104` | 32, 32, 32 | unchanged — beat lines, playhead column, tile tracks |
| Dim / inactive | `DIM` | `0x4208` | 64, 64, 64 | unchanged — labels, stopped state, root ticks |
| Mid / secondary element | `MID` | `0x8410` | 128, 128, 128 | **new** — inactive drum dots, secondary bars; the gap between DIM and WHITE is currently too big for dot lanes |
| Primary | `WHITE` | `0xFFFF` | 255, 255, 255 | unchanged — notes, values, headings |
| Soft primary (body text) | `SOFT` | `0xE75D` | 230, 232, 235 | **new, optional** — ABOUT/body text only; headings stay pure WHITE |
| Playhead / playing | `PLAY` | `0x07E0` | 0, 255, 0 | unchanged (existing ACCENT) — **reserved, see rule 1** |

### 1.2 Per-page accents (for the v0.3 parameter pages)

One accent per page, used for that page's active value, its tile fill and
its page tab — never for body text, never two accents in one view except
the playhead rule below.

| Page / engine | Name | RGB565 | RGB888 source |
| --- | --- | --- | --- |
| Melogen (melody params) | `MELO` amber | `0xFD80` | 255, 176, 0 |
| DrumMap (X/Y, fills, chaos) | `DRUM` cyan | `0x065F` | 0, 200, 255 |
| Generator / scale selection | `GEN` violet | `0xB41F` | 176, 128, 255 |
| Warning / destructive only | `ALERT` coral | `0xFA48` | 255, 72, 64 |

On the main (v0.2) page, stay monochrome as now: melody notes WHITE,
drum dots WHITE with accented hits in `MID`→WHITE, current step in `PLAY`.
The page accents appear when you *enter* a parameter page in v0.3 — that
is what makes them read as "you are somewhere else" on a 240 px screen.

### 1.3 Rules

1. **`PLAY` green is transport only.** Playhead column's notes, the PLAY
   block, PLAY/STOP state, the current drum step. Nothing else ever uses
   `0x07E0`, on any page — so green always means "this is sounding now",
   even when a page accent is also on screen.
2. **Colour never carries information alone at small size.** Every coloured
   state also differs in shape, position or label (the v0.2 screen already
   does this; keep it for v0.3).
3. **No accent-coloured `FONT_SMALL` text.** Small text is WHITE, SOFT or
   DIM only. Accents are for blocks, bars, dots ≥ 4 px and `FONT_BIG`.
4. **Quantisation is already accounted for.** The RGB888 sources above were
   chosen so their RGB565 decoding (e.g. amber decodes to 248, 176, 0) is
   the intended colour — what the emulator shows is what the panel shows.
   Define them in `main.c` as hex constants via the existing pattern, e.g.
   `#define MELO ((uint16_t)0xFD80u)`; foma's `RGB(r,g,b)` macro also works.
5. Background stays pure black everywhere (boot, ABOUT, popups). No panel
   fills lighter than `SHADE` behind text.

---

## 2. Icon / logo concepts

One shared language for all three: flat vector shapes on pure black, the
§1 palette (white / MID grey / PLAY green / MELO amber / DRUM cyan),
generative steps and dots as the motif. Deliberately **not** Tessera's
mosaic: no irregular tessellation, no tile collage — Melodrum's shapes are
a sequencer's regular grid, bars and dot lanes.

| # | File | Idea | Strengths | Weaknesses |
| --- | --- | --- | --- | --- |
| A | `docs/design/concept-a-pianoroll.png` | Rising white note-bars over a grid, three cyan drum-dot rows, one green playhead bar through both | Closest to what the device actually draws (v0.2 roll + drum lane); reads instantly at card size; simplest to redraw on-device with rects (§3) | Bars read slightly "EQ / volume" at favicon size |
| B | `docs/design/concept-b-tile-m.png` | An M built from chunky step tiles, amber note tile, green current step, three cyan dots | Only concept with a letterform (ownable initial) | As generated, the M does **not** read clearly and it adds a music-note glyph — cliché, and off-brief. Included for completeness; would need a hand redraw to be viable |
| C | `docs/design/concept-c-drummap-path.png` | 4×4 DrumMap dot grid, amber melody path zig-zagging across it, green playhead dot, cyan ring on the origin dot | Most distinctive; literally Melogen's path over DrumMap's map; very legible small; no letterform needed | Dots + path is the hardest of the three to redraw exactly on-device (needs `line()`, which exists — §3) |

**Recommendation (not a decision): A for the boot splash and hub card,
C as the repo/social mark** — or pick one and use it everywhere; the brief
supports either. B should only survive as a redrawn, simplified tile-M.

### 2.2 Round 2 — iconic, less detailed (2026-11-28, Yakov's direction)

Yakov rejected A–C as too detailed: *"more iconic, less detailed."*
Round 2 caps each mark at 2–4 flat shapes, no grids, no lanes:

| # | File | Idea | Note |
| --- | --- | --- | --- |
| D | `docs/design/concept-d-ring.png` | One thick white ring (the drum / the loop), a green dot at its centre, one amber dot on the ring | Cleanest of all six; reads at 16 px; the ring redraws on-device as a `frame()`-style circle approximation or a thick ring of rects — hardest of the three to draw exactly with foma primitives, easiest as a PNG everywhere else |
| E | `docs/design/concept-e-bars-dot.png` | Three white bars rising, one green dot over the tallest | Simplest possible "melody rising + current note"; risks reading as a chart / signal icon |
| F | `docs/design/concept-f-step-play.png` | A white play triangle whose point is cut into sequencer steps, one cyan drum dot below it | Most ownable: play + steps in a single shape, two shapes total; redraws on-device from rects alone (stacked rects for the stepped triangle) |

A–C are superseded unless Yakov says otherwise. The boot spec in §3
still describes the A redraw; if D/E/F is picked, §3.3's mark block is
replaced by that concept's shapes at the same position/size (F is a
drop-in rect construction; D needs a ring approximation — say the word
and the coordinates get written).

### 2.3 Round 3 — drum + cymbal, abstract (2026-11-28, Yakov's direction)

Yakov steered the subject: *"something that represents a drum and a
cymbal."* Concepts G–I (files `concept-g/h/i-*.png`) kept the round-2
flat style. Superseded by round 4 the same day — see §2.4.

### 2.4 Round 4 — realistic drum + synth (2026-11-28, Yakov's direction)

Yakov: *"a little more realistic — it should be obvious that it's
showing a drum and the synth."* So the subject is now a recognisable
drum **and** a recognisable synth (keys + knobs), drawn as clean
stylised illustrations with real shading:

| # | File | Idea | Note |
| --- | --- | --- | --- |
| J | `docs/design/concept-j-snare-synth.png` | Big chrome snare with crossed sticks, small knobbed synth keyboard in front | Clearest read of the three; drum dominates, synth unmistakable |
| K | `docs/design/concept-k-kit-synth.png` | Kick + snare on the left, desktop synth with green screen on the right | Both subjects equal weight; widest/busiest composition |
| L | `docs/design/concept-l-groovebox-drum.png` | Groovebox synth (keys, knobs, colour screen) in front, snare + cymbal + sticks behind | Synth is closest to the FM-1 itself; drum reads second |

**Consequence for the boot screen:** realistic art cannot be redrawn
with foma's rect/line primitives. If a round-4 concept is picked, it
becomes the hub-card / GitHub-social artwork, and the §3 boot splash
uses a simplified silhouette of the same composition (drum ellipse +
keyboard strip in flat palette colours) — a paired mark, not the same
drawing. The hub/social surfaces were always the ones that needed the
detail; the 240×240 panel never could show it.

### 2.3 Round 3 — drum + cymbal (2026-11-28, Yakov's direction)

Yakov steered round 3 himself: *"something that represents like a drum
and a cymbal."* Still iconic, 2–3 shapes each:

| # | File | Idea | Note |
| --- | --- | --- | --- |
| G | `docs/design/concept-g-drum-cymbal-front.png` | Front-on kit in two shapes: solid white circle = kick drum, tilted amber ellipse above it = cymbal | The literal read, and the strongest at small sizes; two shapes, nothing else |
| H | `docs/design/concept-h-drum-cymbal-profile.png` | Profile: amber cymbal disc floating over a white drum body, green dot centre | Reads a little "hat over box" — the weakest of this round |
| I | `docs/design/concept-i-drum-cymbal-top.png` | Top-down: white drum ring with an amber half-disc cymbal overlapping its top edge | Neat interlock, but the half-disc reads as a cap/mushroom more than a cymbal |

On-device note for G (the likely pick): the FM-1 has no ellipse/circle
primitive, so the boot redraw approximates both shapes with stacked
`rect()` rows (widths from a small static table) — ~20 rects total for
the pair, same technique class as §3.4's ring. The PNG stays the master
for hub/social use.

### 2.1 Usage per surface (whichever concept is picked)

- **Boot splash:** use the rect/line redraw in §3, not the PNG — there is
  no bitmap path on-device (§3.1).
- **Firmware Hub card:** export the picked PNG at 1024×1024 (as generated)
  and a 480×480 downscale; keep the mark inside the centre 80% so hub
  card cropping/rounding never clips it (all three concepts already sit
  inside that safe area).
- **GitHub social preview:** 1280×640, black field, mark left-of-centre at
  ~520 px tall, `MELODRUM` in white bold sans to its right — compose from
  the picked PNG, do not regenerate the mark.

---

## 3. Boot-up screen (240×240)

### 3.1 Platform facts (checked against foma `platform/fm1.h`, main branch,
2026-11-28)

- Screen API is exactly: `clear`, `pixel`, `rect`, `frame`, `line`,
  `text`, `text_width`, `text_height`. **There is no bitmap / image /
  blit call** — a PNG logo cannot be displayed; the mark must be redrawn
  with rects and lines.
- Fonts: `FONT_SMALL` 8×16, `FONT_BIG` 16×32 (capitals, digits, signs).
- Header comment: draw in `loop()`; "what changed is sent after loop()
  returns". `setup()` is "once, at power-on" but is **not** documented as
  a drawing surface — so the splash is drawn by `loop()`, not `setup()`.
  `setup()` keeps doing only what it does now (plus `clear(BLACK)`).

### 3.2 Behaviour

- Splash is a `loop()` state from power-on until **1,600 ms** (`millis()`),
  then the normal `draw()` takes over (set `dirty = 1` on exit).
- Any key, button or encoder movement dismisses it immediately.
- Draw it once (first `loop()` pass), not per pass — the platform sends
  what changed after each pass, and a static splash should cost one send.
- Audio/sequencing is unaffected; nothing waits on the splash.

### 3.3 Layout — precise (Concept A redraw; swap mark per §3.4 if C wins)

All coordinates in px, origin top-left. Colours from §1.

| Element | Call(s) |
| --- | --- |
| Background | `clear(BLACK)` |
| Grid verticals | `rect(x, 28, 1, 84, SHADE)` for x = 60, 84, 108, 132, 156, 180 |
| Grid horizontals | `rect(60, y, 121, 1, SHADE)` for y = 28, 56, 84, 112 |
| Melody bars (WHITE) | `rect(64, 92, 14, 16)`, `rect(88, 80, 14, 28)`, `rect(112, 64, 14, 44)`, `rect(160, 44, 14, 64)` — a rising contour, bar bottoms aligned at y = 108 |
| Melody bar at playhead (MELO) | `rect(136, 52, 14, 56, MELO)` — the note the playhead is on |
| Playhead | `rect(141, 20, 5, 100, PLAY)` — centred on the MELO bar (x 136..149). Draw the playhead **before** the MELO bar and the bar after it, so the amber note stays solid and the green column shows above/below it |
| Drum dots (DRUM cyan, as rects — no circle primitive) | three rows y = 122, 134, 146; `rect(x, y, 6, 6, DRUM)` for x = 64, 88, 112, 160; at the playhead column x = 136 use `MID` (occluded by playhead logic) — simpler: skip x = 136 in the dot rows |
| Drum row labels | none on the splash |
| Name | `text(56, 164, "MELODRUM", WHITE, FONT_BIG)` — 8 chars × 16 px = 128 wide, centred (240−128)/2 = 56; glyph height 32, so it occupies y 164..195 |
| Version | `text(x, 204, "V0.2", DIM, FONT_SMALL)` — build the string from the firmware version (see §4.2); **compute x as `(240 - text_width(s, FONT_SMALL)) / 2` in code** (a 4-char string is 32 wide, x = 104), do not hard-code |
| Identity | centred the same way at y = 222: `"FM-1_31411"` in `DIM`, `FONT_SMALL` (10 chars × 8 = 80 wide, x = 80) |

Vertical rhythm: mark 20..152, name 164..195, version 204..219,
identity 222..237. Nothing touches the screen edges.

### 3.4 If Concept C wins

Same layout/text; replace the mark block (y 20..152) with the dot map:
dots as 12×12 rects on a 4×4 grid, x = 66, 102, 138, 174; y = 32, 62, 92,
122; inactive dots `MID`, path dots `WHITE`; melody path with
`line()` in `MELO` at 3 px effective width (draw the line three times at
1 px offsets — `line()` has no width parameter); playhead dot `PLAY` at
grid position (138, 92); origin ring with `frame(60, 26, 24, 24, DRUM)`.

---

## 4. Firmware info presentation

### 4.1 On-device: ABOUT view

Worth showing — and only this (one screen, `FONT_SMALL` unless noted):

```
MELODRUM            <- FONT_BIG, WHITE, y 8
VERSION 0.2
IDENTITY FM-1_31411
SEED 42             <- the live seed: the one value a user needs to
                       reproduce what they are hearing
MELO  CH 1 · DRUM CH 10
USB MIDI OUT · NO TRS OUT

MELOGEN + DRUMMAP
BY YAKOV KHALINSKY
GPL-3.0 · FOMA/FELUCCA PLATFORM
GRIDS DATA © MUTABLE INSTRUMENTS
```

- Entry/exit (proposal for the v0.3 change, not yet implemented):
  **HOME** toggles ABOUT from the main page; any other button or encoder
  also exits. While ABOUT is up, sequencing keeps running; the screen is
  the only thing that changes.
- Show the identity **as the device reports it** (`FM-1_31411`), not the
  stem — that is the string a user quotes in a hub/GitHub issue.
- No build date, no chip/flash info: the firmware does not reliably know
  them, and the hub listing carries the flash-chip note instead.

### 4.2 `firmware.json`

Current file is correct and minimal — keep its shape:

```json
{
  "name": "MELODRUM",
  "version": "0.2",
  "identity": "FM-1_3141",
  "options": { "usb_audio": false, "trs_midi": true, "midi_clock": false }
}
```

- `identity` stays the **stem** `FM-1_3141`; the reported identity appends
  the release digit (v0.1 reports `FM-1_31411`). Do not "fix" one to match
  the other — STATUS.md already records why, and the hub lists the
  reported form.
- `version` in `firmware.json` is the single source of truth: the boot
  splash (§3.3) and ABOUT (§4.1) strings should be built from the same
  value at build time, never typed separately into `main.c`.
- Do **not** add descriptive fields (author, description, licence, URL)
  to `firmware.json` until foma's `build.py` is checked for unknown-field
  tolerance — the hub takes that metadata with the submission, not from
  the package. (Design recommendation, flagged as unverified against
  build.py in this brief.)

### 4.2a Hub card image — DECIDED 2026-11-28: screen screenshot

Hub research (40 cards surveyed, addendum §2.3 in this brief's history):
the large majority of firmwares use a screenshot of their own screen as
the card image. **Yakov confirmed: Melodrum's hub card is a screen
screenshot.** The artwork concepts (rounds 1–4) remain for GitHub /
README / boot use only.

Captured asset: `docs/design/hub-card-screen.png` (960×960, nearest-
neighbour upscale) and `docs/design/hub-card-screen-native.png`
(240×240). It is a **real framebuffer capture from the v0.3 firmware
wasm** (the emulator build in `build/emu-review/`), not a mock-up:
the wasm was run headless, generator switched to RANDOM, density raised,
PLAY pressed, and the RGB565 framebuffer dumped mid-play. State shown:
RANDOM · MINOR · SEED 42 · PLAY · DENS 99 · DM X 64 · DM Y 128,
playhead mid-roll. Re-capture the same way after any main-page redesign.

### 4.3 Firmware Hub listing text (draft, in the hub's style)

Hub cards are maker-written, plain, 1–3 short sentences on the card with a
slightly longer page text. Draft card line + page text:

> **Card:** Generative melodies and drums, on the FM-1 itself.
>
> **Page:** Melogen writes the tune — Random, Markov, Euclidean and
> Contour generators in 12 scales — and DrumMap, the Grids pattern map,
> plays kick, snare and hat underneath. Both go out as MIDI over USB
> (melody ch 1, drums ch 10), with a tiny preview voice so it makes sound
> on its own. Reseed it, turn the knobs, save what you like.
>
> Text by the maker.

Listing metadata to submit alongside: by **Yakov Khalinsky** · licence
**GPL-3.0** · identity **`FM-1_31411`** (as reported) · card image =
picked concept from §2 · note for the listing: *untested on newer
`0xB36014` flash units until the first-flash check in STATUS.md is done* —
the hub does not list untested firmwares, so submission follows the
first real flash, not this brief.

### 4.4 GitHub repo

- Social preview per §2.1. README header can reuse the hub page text
  verbatim — one description, everywhere.

---

## 5. Decisions for Yakov

1. Palette §1 as settled? (Core is unchanged from v0.2; the new calls are
   `MID`, and the three page accents for v0.3.)
2. Icon: **A, C, A+C split as recommended, or B-redrawn?**
3. Boot duration 1,600 ms + any-input dismiss — right, or shorter (1,200)?
4. ABOUT on HOME (§4.1) — fold into the v0.3 parameter-pages work?

Implementation of §§1/3/4.1 belongs with the v0.3 change in `src/main.c`
(colour defines, splash state, ABOUT view) — this brief is the spec for it.

---

## Addendum 2026-11-28 — what other firmwares do on the Hub (research)

Surveyed 40 cards on thefirmwarehub.com catalogue + 7 detail pages
(28 Nov 2026). Counts:

| Card image type | Of 40 |
| --- | --- |
| Screenshot of the firmware's own device screen/UI | 23 |
| Collage/poster: wordmark + small screenshots | 5 |
| Illustration / cartoon / poster art (not a UI) | 3 |
| Photo or render of hardware | 3 |
| Simple logo / wordmark | 2 |
| Bold graphic poster | 1 |
| Stylised 3D collage | 1 |
| Text-only panel, no image file | 2 |

Detail pages reuse the same single image, larger — no galleries.

**Implication for Melodrum:** the house style is *show the screen*.
The realistic drum+synth illustrations (rounds 3–4) and the abstract
icons (rounds 1–2) are both off-pattern for a hub card — hardware
renders are 3/40 and plain logos 2/40. Recommended split:

- **Hub card:** a real screenshot of the v0.3 main page (piano roll +
  drum lane) from the emulator/device — exactly what most firmwares do.
- **Icon/logo (rounds 1–4):** keep for GitHub social preview, README
  header and the boot splash, where a mark is actually needed.
