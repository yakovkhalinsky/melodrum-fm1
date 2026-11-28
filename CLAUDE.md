# Melodrum (FM-1 firmware) — notes for Claude Code

- Layout: `src/` is foma-platform C (build by copying into a foma checkout —
  see README). `src/melogen.*` and `src/drummap.*` are platform-free C99 and
  must stay that way; `src/main.c` and `src/ui.c` are the only files that include `fm1.h` (ui.c holds the screen/pages; shared state is declared in `src/ui.h`).
- Hard chip rules: integer-only (no float/double), **no 64-bit division**
  (64-bit multiply + shift instead), no malloc/libc, static buffers only.
- `src/drummap_data.h` and `tests/golden.h` are GENERATED (tools/*.js) from
  the JS apps in the midi repo (`apps/`, github.com/yakovkhalinsky/midi) — never hand-edit;
  rerun the generators (they read a sibling `../midi` checkout or `$MIDI_REPO`).
- Verify with `sh tests/run.sh` after any logic change (needs only cc).
- Small changes; keep files < ~300 lines where practical.
- Current state and next steps: `docs/STATUS.md`.
