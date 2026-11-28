# Firmware Hub submission pack — Melodrum

Ready to submit **after** the first real flash (see docs/FLASHING.md) —
the hub does not list untested firmwares.

- **Name:** MELODRUM
- **By:** Yakov Khalinsky
- **Licence:** GPL-3.0
- **Identity (as the device reports it):** FM-1_31415
- **Card image:** `docs/design/hub-card-screen.png` (screen screenshot,
  per the hub's house style; re-captured from the v0.8 firmware after
  the first flash, 2026-11-28 — regenerate any time with
  `node tools/capture_hub_card.mjs`)
- **Flash-chip note for the listing:** first flash verified on an
  original FM-1 (Yakov's unit, 2026-11-28); still untested on newer
  `0xB36014` (UC25HQ80) flash units.

**Card text:**

> Generative melodies and drums, on the FM-1 itself.

**Page text:**

> Melogen writes the tune — Random, Markov, Euclidean and Contour
> generators in 12 scales — and DrumMap, the Grids pattern map, plays
> kick, snare and hat underneath — or tap in your own kick and snare patterns on the XOX step page (ARP), while the hat stays generative. Both go out as MIDI over USB (melody
> ch 1, drums ch 10), with a tiny preview voice so it makes sound on its
> own. It follows external MIDI clock (USB/TRS/BLE) or sends its own,
> and every parameter is on the panel: four pages of knobs, settings
> saved to the device. Reseed it, turn the knobs, save what you like.
