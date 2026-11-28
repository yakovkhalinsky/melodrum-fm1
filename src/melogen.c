/* melogen.c — see melogen.h. RNG-call order mirrors the JS generators so that
 * Random / Euclidean / Contour produce the same notes as the web app for the
 * same seed and parameters (verified against golden vectors in tests/).
 * Markov matches the JS algorithm and PRNG but not its start-state pick:
 * JS Object.keys() ordering (integer-like keys first) is a JS quirk we do not
 * reproduce; the C start state is the lowest from-state. Same seed still gives
 * the same C pattern every time. */
#include "melogen.h"

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

uint32_t mg_mulberry32(uint32_t *s) {
  uint32_t a = *s + 0x6D2B79F5u;
  *s = a;
  uint32_t t = (a ^ (a >> 15)) * (1u | a);
  t = (t + ((t ^ (t >> 7)) * (61u | t))) ^ t;
  return t ^ (t >> 14);
}
/* floor(rng() * n) */
static int rng_pick(uint32_t *s, int n) { return n <= 0 ? 0 : (int)(((uint64_t)mg_mulberry32(s) * (uint32_t)n) >> 32); }
/* rng() > density ? */
static int rng_above_density(uint32_t *s, uint16_t density_q16) {
  return mg_mulberry32(s) > ((uint32_t)density_q16 << 16);
}
/* floor((rng() - 0.5) * range) without floats */
static int rng_jitter(uint32_t *s, int range) {
  /* floor((rng() - 0.5) * range): 64-bit *multiply* is allowed on the FM-1,
   * 64-bit division is not — dividing by 2^32 is an arithmetic shift (floor). */
  int32_t centred = (int32_t)(mg_mulberry32(s) - 0x80000000u);
  return (int)(((int64_t)centred * (int64_t)range) >> 32);
}

static const uint8_t SCALE_LEN[MG_SCALE_COUNT] = {7,7,7,7,7,7,5,5,6,12,6,7};
static const uint8_t SCALES[MG_SCALE_COUNT][12] = {
  {0,2,4,5,7,9,11}, {0,2,3,5,7,8,10}, {0,2,3,5,7,9,10}, {0,1,3,5,7,8,10},
  {0,2,4,6,7,9,11}, {0,2,4,5,7,9,10}, {0,2,4,7,9},     {0,3,5,7,10},
  {0,3,5,6,7,10},   {0,1,2,3,4,5,6,7,8,9,10,11},       {0,2,4,6,8,10},  {0,2,3,5,7,8,11},
};

int mg_scale_pitches(uint8_t root, uint8_t scale, int lo, int hi, uint8_t *out, int max) {
  if (scale >= MG_SCALE_COUNT) scale = MG_SCALE_MAJOR;
  int n = 0;
  for (int p = lo; p <= hi && n < max; p++) {
    int pc = ((p % 12) + 12) % 12, want = ((root % 12) + 12) % 12, ok = 0;
    for (int i = 0; i < SCALE_LEN[scale]; i++) if ((want + SCALES[scale][i]) % 12 == pc) { ok = 1; break; }
    if (ok) out[n++] = (uint8_t)p;
  }
  return n;
}
static int nearest_in_scale(int pitch, const mg_params_t *p) {
  uint8_t all[MG_MAX_PITCHES];
  int n = mg_scale_pitches(p->key, p->scale, 0, 127, all, MG_MAX_PITCHES), best = pitch, bd = 99;
  for (int i = 0; i < n; i++) { int d = all[i] > pitch ? all[i] - pitch : pitch - all[i]; if (d < bd) { bd = d; best = all[i]; } }
  return best;
}

void mg_defaults(mg_params_t *p) {
  p->gen = MG_GEN_RANDOM; p->key = 0; p->scale = MG_SCALE_MINOR;
  p->length64 = 8 * MG_BEAT; p->density_q16 = 32768; p->oct_lo = 3; p->oct_hi = 4;
  p->seed = 1; p->velocity = 100; p->gate64 = MG_BEAT / 4; p->step64 = MG_BEAT / 4;
  p->pulses = 5; p->steps = 16; p->rotation = 0; p->pitch_mode = MG_PITCH_WALK;
  p->order = 1; p->source = MG_SRC_AUTO; p->direction = MG_DIR_UP; p->octaves = 2;
}

typedef struct { const mg_params_t *p; uint32_t rng; uint8_t pitches[MG_MAX_PITCHES]; int npitch; } gen_ctx;
static void push(mg_note_t *out, int max, int *n, int pitch, int start64, int dur64, int vel) {
  if (*n >= max) return;
  out[*n].pitch = (uint8_t)clampi(pitch, 0, 127); out[*n].start64 = (uint16_t)start64;
  out[*n].dur64 = (uint16_t)(dur64 < 1 ? 1 : dur64); out[*n].vel = (uint8_t)clampi(vel, 1, 127); (*n)++;
}

static int gen_random(gen_ctx *c, mg_note_t *out, int max) {
  int n = 0;
  for (int t = 0; t < c->p->length64; t += c->p->step64) {
    if (rng_above_density(&c->rng, c->p->density_q16)) continue;
    int pitch = c->pitches[rng_pick(&c->rng, c->npitch)];
    int dur = c->p->gate64 < c->p->length64 - t ? c->p->gate64 : c->p->length64 - t;
    push(out, max, &n, pitch, t, dur, clampi(c->p->velocity + rng_jitter(&c->rng, 30), 40, 127));
  }
  return n;
}

void mg_euclidean_pattern(uint8_t pulses, uint8_t steps, uint8_t rotation, uint8_t *out) {
  if (!steps) return;
  if (pulses > steps) pulses = steps;
  int bucket = 0;
  for (int i = 0; i < steps; i++) { bucket += pulses; out[i] = 0; if (bucket >= steps) { bucket -= steps; out[i] = 1; } }
  int r = rotation % steps;
  if (r) { uint8_t tmp[64]; for (int i = 0; i < steps; i++) tmp[i] = out[(i + r) % steps]; for (int i = 0; i < steps; i++) out[i] = tmp[i]; }
}
static int gen_euclidean(gen_ctx *c, mg_note_t *out, int max) {
  uint8_t pat[64]; int steps = clampi(c->p->steps, 1, 64), n = 0;
  mg_euclidean_pattern((uint8_t)clampi(c->p->pulses, 1, steps), (uint8_t)steps, c->p->rotation, pat);
  int step_dur = c->p->length64 / steps;
  int idx = rng_pick(&c->rng, c->npitch);
  for (int i = 0; i < steps; i++) {
    if (!pat[i]) continue;
    if (c->p->pitch_mode == MG_PITCH_RANDOM) idx = rng_pick(&c->rng, c->npitch);
    else if (c->p->pitch_mode == MG_PITCH_CYCLE) idx = (idx + 1) % c->npitch;
    else { int d = rng_pick(&c->rng, 5) - 2; idx = clampi(idx + d, 0, c->npitch - 1); }
    int t = i * step_dur, dur = c->p->gate64;
    if (dur > c->p->length64 - t) dur = c->p->length64 - t;
    if (dur > (step_dur * 95 + 50) / 100) dur = (step_dur * 95 + 50) / 100; /* JS float dur, rounded to the 1/64 grid */
    push(out, max, &n, c->pitches[idx], t, dur, clampi(c->p->velocity + rng_jitter(&c->rng, 20), 40, 127));
  }
  return n;
}

static int gen_contour(gen_ctx *c, mg_note_t *out, int max) {
  uint8_t pool[MG_MAX_PITCHES];
  int np = mg_scale_pitches(c->p->key, c->p->scale, c->p->oct_lo * 12,
                            (c->p->oct_lo + clampi(c->p->octaves, 1, 3)) * 12 - 1, pool, MG_MAX_PITCHES);
  if (!np) { for (int i = 0; i < c->npitch; i++) pool[i] = c->pitches[i]; np = c->npitch; }
  uint8_t seq[MG_MAX_PITCHES]; int ns = np;
  for (int i = 0; i < np; i++) seq[i] = pool[i];
  if (c->p->direction == MG_DIR_DOWN) { for (int i = 0; i < np / 2; i++) { uint8_t t = seq[i]; seq[i] = seq[np-1-i]; seq[np-1-i] = t; } }
  else if (c->p->direction == MG_DIR_UPDOWN || c->p->direction == MG_DIR_DOWNUP) {
    if (c->p->direction == MG_DIR_DOWNUP) { for (int i = 0; i < np / 2; i++) { uint8_t t = seq[i]; seq[i] = seq[np-1-i]; seq[np-1-i] = t; } }
    ns = 0; for (int i = 0; i < np; i++) seq[ns++] = pool[c->p->direction == MG_DIR_UPDOWN ? i : np-1-i];
    for (int i = np - 2; i >= 1; i--) seq[ns++] = pool[c->p->direction == MG_DIR_UPDOWN ? i : np-1-i];
    if (np < 3) { /* JS: short pools just mirror fully; fall back to up+down */ ns = np; for (int i = np - 1; i >= 0; i--) seq[ns++] = pool[c->p->direction == MG_DIR_UPDOWN ? i : np-1-i]; if (c->p->direction == MG_DIR_UPDOWN) { /* first half was up already */ } }
  }
  else if (c->p->direction == MG_DIR_RANDOM) {
    for (int i = np - 1; i > 0; i--) { int j = rng_pick(&c->rng, i + 1); uint8_t t = seq[i]; seq[i] = seq[j]; seq[j] = t; }
  }
  int n = 0, si = 0;
  for (int t = 0; t < c->p->length64; t += c->p->step64) {
    if (c->p->density_q16 < 64881u) { /* < 0.99 */
      uint16_t thr = c->p->density_q16 < 13107u ? 13107u : c->p->density_q16; /* max(0.2, density) */
      if (rng_above_density(&c->rng, thr)) { si = (si + 1) % ns; continue; }
    }
    int pitch = seq[si % ns]; si++;
    int dur = c->p->gate64; if (dur > c->p->length64 - t) dur = c->p->length64 - t;
    if (dur > (c->p->step64 * 95 + 50) / 100) dur = (c->p->step64 * 95 + 50) / 100; /* JS float dur, rounded to the 1/64 grid */
    push(out, max, &n, pitch, t, dur, clampi(c->p->velocity + rng_jitter(&c->rng, 18), 40, 127));
  }
  return n;
}

/* --- Markov: (from,to) pairs, from = up to `order` pitches packed 7-bit each --- */
#define MG_CHAIN_MAX 512
static uint32_t chain_from[MG_CHAIN_MAX]; static uint8_t chain_to[MG_CHAIN_MAX]; static int chain_n;
static uint32_t pack_state(const uint8_t *st, int n) { uint32_t k = (uint32_t)n << 21; for (int i = 0; i < n; i++) k |= (uint32_t)(st[i] & 0x7f) << (7 * i); return k; }
static void chain_add_seq(const uint8_t *seq, int len, int order) {
  for (int i = 0; i < len && chain_n < MG_CHAIN_MAX; i++) {
    int from_n = i < order ? i : order; uint8_t st[3];
    for (int j = 0; j < from_n; j++) st[j] = seq[i - from_n + j];
    chain_from[chain_n] = pack_state(st, from_n); chain_to[chain_n] = seq[i]; chain_n++;
  }
}
static const uint8_t MOTIFS[8][8] = {{0,2,4,2,0,4,5,4},{0,0,4,4,5,5,4,4},{0,2,3,5,3,2,0,0},{4,2,0,2,4,4,4,2},
                                     {0,4,7,4,0,4,7,9},{0,3,5,3,0,-2,0,3},{7,5,4,2,0,2,4,5},{0,2,4,5,7,5,4,2}};
static int gen_markov(gen_ctx *c, const mg_note_t *cur, int cur_n, mg_note_t *out, int max) {
  int order = clampi(c->p->order, 1, 3); chain_n = 0;
  int use_pattern = c->p->source != MG_SRC_MOTIFS && cur_n >= 2;
  int use_motifs = c->p->source != MG_SRC_PATTERN || !use_pattern;
  if (use_pattern) { uint8_t seq[MG_MAX_NOTES]; for (int i = 0; i < cur_n && i < MG_MAX_NOTES; i++) seq[i] = cur[i].pitch; chain_add_seq(seq, cur_n < MG_MAX_NOTES ? cur_n : MG_MAX_NOTES, order); }
  if (use_motifs || !chain_n) {
    const uint8_t *iv = SCALES[c->p->scale >= MG_SCALE_COUNT ? 0 : c->p->scale]; int ni = SCALE_LEN[c->p->scale >= MG_SCALE_COUNT ? 0 : c->p->scale];
    for (int m = 0; m < 8; m++) { uint8_t seq[8];
      for (int i = 0; i < 8; i++) { int d = (int8_t)MOTIFS[m][i], oct = 0; while (d < 0) { d += ni; oct--; } while (d >= ni) { d -= ni; oct++; }
        seq[i] = (uint8_t)clampi(c->p->key + c->p->oct_lo * 12 + iv[d] + oct * 12, 0, 127); }
      chain_add_seq(seq, 8, order); }
  }
  if (!chain_n) return 0;
  /* start state: lowest non-empty from-state (documented JS deviation) */
  uint8_t state[3]; int state_n = 0; uint32_t best = 0xffffffffu;
  for (int i = 0; i < chain_n; i++) if (chain_from[i] && chain_from[i] < best) best = chain_from[i];
  if (best != 0xffffffffu) { state_n = (int)(best >> 21); for (int j = 0; j < state_n; j++) state[j] = (uint8_t)((best >> (7 * j)) & 0x7f); }
  int n = 0;
  for (int t = 0; t < c->p->length64; t += c->p->step64) {
    uint16_t thr = c->p->density_q16 < 9830u ? 9830u : c->p->density_q16; /* max(0.15, density) */
    if (rng_above_density(&c->rng, thr)) continue;
    uint32_t key = pack_state(state, state_n);
    int matches = 0; for (int i = 0; i < chain_n; i++) if (chain_from[i] == key) matches++;
    if (!matches) { key = 0; for (int i = 0; i < chain_n; i++) if (chain_from[i] == 0) matches++; }
    int next;
    if (matches) { int pick = rng_pick(&c->rng, matches); next = -1;
      for (int i = 0; i < chain_n; i++) if (chain_from[i] == key && pick-- == 0) { next = chain_to[i]; break; } }
    else next = c->pitches[rng_pick(&c->rng, c->npitch)];
    if (state_n < order) state[state_n++] = (uint8_t)next;
    else { for (int j = 0; j + 1 < order; j++) state[j] = state[j + 1]; if (order) state[order - 1] = (uint8_t)next; state_n = order; }
    int in = 0; for (int i = 0; i < c->npitch; i++) if (c->pitches[i] == next) in = 1;
    if (!in) { next = nearest_in_scale(next, c->p);
      while (next < c->p->oct_lo * 12) next += 12;
      while (next > c->p->oct_hi * 12 + 11) next -= 12;
      in = 0; for (int i = 0; i < c->npitch; i++) if (c->pitches[i] == next) in = 1;
      if (!in) next = c->pitches[rng_pick(&c->rng, c->npitch)]; }
    int dur = c->p->gate64 < c->p->length64 - t ? c->p->gate64 : c->p->length64 - t;
    push(out, max, &n, next, t, dur, clampi(c->p->velocity + rng_jitter(&c->rng, 24), 40, 127));
  }
  return n;
}

int mg_generate(const mg_params_t *p, const mg_note_t *cur, int cur_n, mg_note_t *out, int max) {
  gen_ctx c; c.p = p; c.rng = p->seed ? p->seed : 1;
  c.npitch = mg_scale_pitches(p->key, p->scale, p->oct_lo * 12, p->oct_hi * 12 + 11, c.pitches, MG_MAX_PITCHES);
  if (!c.npitch) return 0;
  switch (p->gen) {
    case MG_GEN_EUCLIDEAN: return gen_euclidean(&c, out, max);
    case MG_GEN_CONTOUR: return gen_contour(&c, out, max);
    case MG_GEN_MARKOV: return gen_markov(&c, cur, cur_n, out, max);
    default: return gen_random(&c, out, max);
  }
}
