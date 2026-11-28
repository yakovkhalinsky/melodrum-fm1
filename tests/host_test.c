/* Host tests: C ports vs golden vectors generated from the original JS apps.
 * Build/run: sh tests/run.sh */
#include <stdio.h>
#include <string.h>
#include "../src/melogen.h"
#include "../src/drummap.h"
#include "golden.h"

static int fails = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s\n", msg); fails++; } } while (0)

static void check_notes(const char *name, const mg_note_t *got, int gn, const mg_note_t *want, int wn) {
  char buf[128];
  snprintf(buf, sizeof buf, "%s: count %d != golden %d", name, gn, wn); CHECK(gn == wn, buf);
  for (int i = 0; i < gn && i < wn; i++) {
    if (got[i].pitch != want[i].pitch || got[i].start64 != want[i].start64 ||
        got[i].dur64 != want[i].dur64 || got[i].vel != want[i].vel) {
      snprintf(buf, sizeof buf, "%s[%d]: got {%d,%d,%d,%d} want {%d,%d,%d,%d}", name, i,
               got[i].pitch, got[i].start64, got[i].dur64, got[i].vel,
               want[i].pitch, want[i].start64, want[i].dur64, want[i].vel);
      CHECK(0, buf);
    }
  }
  printf("ok: %s (%d notes)\n", name, gn);
}

static void base(mg_params_t *p) { mg_defaults(p); p->key = 0; p->scale = MG_SCALE_MINOR; p->oct_lo = 3; p->oct_hi = 4; p->velocity = 100; }

int main(void) {
  mg_note_t out[MG_MAX_NOTES]; mg_params_t p;

  base(&p); p.gen = MG_GEN_RANDOM; p.seed = 42; p.density_q16 = 32768; p.step64 = 16; p.gate64 = 16;
  check_notes("random seed42", out, mg_generate(&p, 0, 0, out, MG_MAX_NOTES), GOLD_RANDOM, (int)(sizeof GOLD_RANDOM / sizeof *GOLD_RANDOM));

  base(&p); p.gen = MG_GEN_EUCLIDEAN; p.seed = 7; p.pulses = 5; p.steps = 16; p.gate64 = 16;
  check_notes("euclidean seed7", out, mg_generate(&p, 0, 0, out, MG_MAX_NOTES), GOLD_EUCLID, (int)(sizeof GOLD_EUCLID / sizeof *GOLD_EUCLID));

  base(&p); p.gen = MG_GEN_CONTOUR; p.seed = 99; p.density_q16 = 65535; p.step64 = 8; p.gate64 = 8; p.direction = MG_DIR_UPDOWN; p.octaves = 2;
  check_notes("contour seed99", out, mg_generate(&p, 0, 0, out, MG_MAX_NOTES), GOLD_CONTOUR, (int)(sizeof GOLD_CONTOUR / sizeof *GOLD_CONTOUR));

  /* Markov: determinism + in-scale (bit-exact vs JS not claimed — see melogen.c) */
  base(&p); p.gen = MG_GEN_MARKOV; p.seed = 5; p.source = MG_SRC_MOTIFS;
  mg_note_t a[MG_MAX_NOTES], b[MG_MAX_NOTES];
  int na = mg_generate(&p, 0, 0, a, MG_MAX_NOTES), nb = mg_generate(&p, 0, 0, b, MG_MAX_NOTES);
  int same = na == nb; for (int i = 0; i < na && i < nb; i++) if (a[i].pitch != b[i].pitch || a[i].start64 != b[i].start64 || a[i].vel != b[i].vel) same = 0;
  CHECK(na > 0 && same, "markov determinism");
  uint8_t pitches[MG_MAX_PITCHES]; int np = mg_scale_pitches(0, MG_SCALE_MINOR, 36, 59, pitches, MG_MAX_PITCHES);
  for (int i = 0; i < na; i++) { int ok = 0; for (int j = 0; j < np; j++) if (pitches[j] == a[i].pitch) ok = 1; CHECK(ok, "markov pitch in scale"); }
  printf("ok: markov (%d notes, deterministic, in scale)\n", na);

  /* Euclidean pulse count invariant */
  uint8_t pat[16]; mg_euclidean_pattern(5, 16, 0, pat); int c = 0; for (int i = 0; i < 16; i++) c += pat[i];
  CHECK(c == 5, "euclidean pulse count");

  /* DrumMap vs golden */
  struct { const char *name; uint8_t x, y, f0, f1, m1; const uint8_t (*gold)[4]; int gn; } cases[2] = {
    { "drummap A", 64, 128, 200, 180, DM_PART_SNARE, GOLD_DM_A, GOLD_DM_A_N },
    { "drummap accent", 200, 40, 220, 128, DM_PART_ACCENT, GOLD_DM_ACCENT, GOLD_DM_ACCENT_N },
  };
  for (int k = 0; k < 2; k++) {
    dm_t d; dm_init(&d); d.x = cases[k].x; d.y = cases[k].y; d.fill[0] = cases[k].f0; d.fill[1] = cases[k].f1; d.mode[1] = cases[k].m1; d.chaos = 0;
    int idx = 0, bad = 0;
    for (int s = 0; s < 32; s++) { dm_event_t ev[2]; int n = dm_on_clock(&d, ev);
      for (int i = 0; i < n; i++) { if (idx >= cases[k].gn || cases[k].gold[idx][0] != s || cases[k].gold[idx][1] != ev[i].ch ||
          cases[k].gold[idx][2] != ev[i].part || cases[k].gold[idx][3] != ev[i].accent) bad = 1;
        idx++; } }
    char buf[96]; snprintf(buf, sizeof buf, "%s: %d events, golden %d, mismatch=%d", cases[k].name, idx, cases[k].gn, bad);
    CHECK(idx == cases[k].gn && !bad, buf);
    printf("ok: %s (%d events)\n", cases[k].name, idx);
  }

  /* XOX overlay: replaces one part's hits, loops twice, carries accents */
  { uint8_t hits[32]; for (int i = 0; i < 32; i++) hits[i] = 7;
    dm_xox_overlay(hits, 0, 0x8001, 0x0001);
    int ok = hits[0] == 15 && hits[1] == 6 && hits[15] == 7 && hits[16] == 15 && hits[31] == 7 && hits[17] == 6;
    CHECK(ok, "xox overlay kick");
    dm_xox_overlay(hits, 1, 0x0000, 0x0000);
    ok = hits[0] == 13 && hits[15] == 5;
    CHECK(ok, "xox overlay snare clear");
    printf("ok: xox overlay\n");
  }

  printf(fails ? "FAILED (%d)\n" : "ALL PASS\n", fails);
  return fails ? 1 : 0;
}
