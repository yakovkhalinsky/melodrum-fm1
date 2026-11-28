/* main.c — Melodrum v0.6: Melogen + DrumMap on the M-Vave FM-1, on the foma platform.
 * Pages: MAIN (roll) / GEN (generator params) / DRUM (fills, chaos, parts) — EDIT cycles, HOME returns.
 * Everything except this file is platform-free C99 (see tests/).
 * MIDI out: USB (TRS on the FM-1 is input-only). Melody ch 1, drums ch 10.
 * Sequencing runs in audio() at 32nd-note resolution; loop() owns panel+screen. */
#include "fm1.h"
#include "melogen.h"
#include "drummap.h"

#define MELO_CH 0   /* MIDI channel 1 */
#define DRUM_CH 9   /* MIDI channel 10 */

static mg_params_t P;
static mg_note_t pattern[MG_MAX_NOTES];
static int pattern_n;
static dm_t DM;
static volatile int playing;
static volatile uint32_t bpm = 120;
static volatile int tick24;           /* MIDI clock ticks (24/beat) toward the next 32nd */
static int clock_ext;                 /* 0: own tempo, 1: follow incoming MIDI clock */
static int sync_out = 1;              /* send clock + transport out over USB */
static int notes_in = 1;              /* MIDI in: notes thru + root-set when stopped */
static int ble_on;                    /* BLE MIDI (GLO toggles); applied in loop via bt_enable */
static uint32_t pattern_ticks(void) { return P.length64 / 8; } /* 32nd notes in the pattern */
static uint32_t cur_bpm(void) { if (clock_ext) { uint32_t b = clock_bpm() / 100; if (b) return b; } return bpm; }
static void apply_clock(void) { clock_follow(clock_ext ? MIDI_ANY : 0); clock_send(sync_out); clock_tempo(bpm * 100); }
static volatile uint32_t tick32;      /* current 32nd-note index in the pattern */
static uint32_t seed_counter = 1;

/* ---- tiny preview voices (placeholder, not an FM engine) ---- */
typedef struct { uint32_t phase, inc; int32_t env; int active; uint8_t note; } voice_t;
static voice_t melo_voice;
static struct { int32_t env; uint32_t phase, inc; int kind; } drum_voice; /* kind: 0 kick 1 snare 2 hat */
typedef struct { uint8_t note, ch; int32_t frames_left; } live_note_t;
static live_note_t live[24];

static void midi_note_on(uint8_t ch, uint8_t note, uint8_t vel) { midi_send((uint8_t)(0x90 | ch), note, vel); }
static void midi_note_off(uint8_t ch, uint8_t note) { midi_send((uint8_t)(0x80 | ch), note, 0); }

static void trigger_melo(const mg_note_t *n, uint32_t frames_per_beat) {
  midi_note_on(MELO_CH, n->pitch, n->vel);
  for (int i = 0; i < 24; i++) if (!live[i].frames_left) {
    live[i].note = n->pitch; live[i].ch = MELO_CH;
    live[i].frames_left = (int32_t)((frames_per_beat * n->dur64) / MG_BEAT); break;
  }
  melo_voice.phase = 0; melo_voice.inc = note_inc(n->pitch); melo_voice.env = 24000; melo_voice.active = 1; melo_voice.note = n->pitch;
}
static void trigger_drum(const dm_event_t *e) {
  static const uint8_t GM[3] = { DM_GM_KICK, DM_GM_SNARE, DM_GM_HAT };
  uint8_t note = GM[e->part < 3 ? e->part : 0];
  midi_note_on(DRUM_CH, note, e->accent ? 127 : 100);
  for (int i = 0; i < 24; i++) if (!live[i].frames_left) {
    live[i].note = note; live[i].ch = DRUM_CH; live[i].frames_left = 2205; break;
  }
  drum_voice.kind = e->part; drum_voice.env = e->accent ? 26000 : 20000;
  drum_voice.phase = 0; drum_voice.inc = note_inc(e->part == 0 ? 45 : 90);
}

static uint8_t drum_hits[32]; /* per 16th step: bit0 kick, bit1 snare, bit2 hat, bit3 any-accent */
static void compute_drum_hits(void) {
  dm_t c = DM; c.step = 0; /* clone: chaos is 0, so the clone's pattern is exact */
  for (int s = 0; s < 32; s++) {
    dm_event_t ev[2]; int n = dm_on_clock(&c, ev); uint8_t m = 0;
    for (int i = 0; i < n; i++) { m |= (uint8_t)(1u << (ev[i].part < 3 ? ev[i].part : 0)); if (ev[i].accent) m |= 8; }
    drum_hits[s] = m;
  }
}
static void regen(void) { pattern_n = mg_generate(&P, pattern, pattern_n, pattern, MG_MAX_NOTES); compute_drum_hits(); }

typedef struct { uint32_t magic, seed, bpm; uint8_t gen, scale, key, oct_lo, oct_hi;
                 uint8_t pulses, steps, rotation, pitch_mode, order, source, direction, octaves;
                 uint8_t x, y, f0, f1, chaos, pattern_set, mode0, mode1;
                 uint16_t density, gate64; uint8_t velocity, clock_ext, sync_out, notes_in; uint16_t length64, pad; } saved_t;
#define SAVE_MAGIC 0x4D453034u /* "ME04" */
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void save_settings(void) {
  saved_t v = { SAVE_MAGIC, P.seed, bpm, P.gen, P.scale, P.key, P.oct_lo, P.oct_hi,
                P.pulses, P.steps, P.rotation, P.pitch_mode, P.order, P.source, P.direction, P.octaves,
                DM.x, DM.y, DM.fill[0], DM.fill[1], DM.chaos, DM.pattern_set, DM.mode[0], DM.mode[1],
                P.density_q16, P.gate64, P.velocity, (uint8_t)clock_ext, (uint8_t)sync_out, (uint8_t)notes_in, P.length64, (uint16_t)(ble_on ? 1 : 0) };
  settings_save(&v, sizeof v);
}
static void load_settings(void) {
  saved_t v;
  if (settings_load(&v, sizeof v) != (int)sizeof v || v.magic != SAVE_MAGIC) return;
  P.seed = v.seed; bpm = v.bpm < 40 ? 40 : v.bpm > 240 ? 240 : v.bpm;
  P.gen = v.gen & 3; P.scale = v.scale % MG_SCALE_COUNT; P.key = v.key % 12;
  P.oct_lo = (uint8_t)clampi(v.oct_lo, 1, 6); P.oct_hi = (uint8_t)clampi(v.oct_hi, P.oct_lo, 7);
  P.pulses = (uint8_t)clampi(v.pulses, 1, 32); P.steps = (uint8_t)clampi(v.steps, 2, 32);
  if (P.pulses > P.steps) P.pulses = P.steps;
  P.rotation = (uint8_t)(v.rotation % P.steps); P.pitch_mode = v.pitch_mode % 3;
  P.order = (uint8_t)clampi(v.order, 1, 3); P.source = v.source % 3;
  P.direction = v.direction % 5; P.octaves = (uint8_t)clampi(v.octaves, 1, 3);
  DM.x = v.x; DM.y = v.y; DM.fill[0] = v.f0; DM.fill[1] = v.f1; DM.chaos = v.chaos;
  DM.pattern_set = v.pattern_set & 1; DM.mode[0] = v.mode0 % 3; DM.mode[1] = v.mode1 % 4;
  P.density_q16 = v.density; P.gate64 = (uint16_t)clampi(v.gate64, 8, 120); P.velocity = (uint8_t)clampi(v.velocity, 40, 127);
  clock_ext = v.clock_ext & 1; sync_out = v.sync_out & 1; notes_in = v.notes_in & 1; ble_on = v.pad & 1;
  P.length64 = (uint16_t)clampi(v.length64, 256, 1024); if (P.length64 % 256) P.length64 = 512;
}
void setup(void) {
  mg_defaults(&P);
  P.gen = MG_GEN_EUCLIDEAN; P.scale = MG_SCALE_MINOR; P.seed = 42;
  dm_init(&DM); DM.fill[0] = 200; DM.fill[1] = 180; DM.x = 64; DM.y = 128;
  load_settings();
  apply_clock();
  regen();
  clear(BLACK);
}

static void audio_step(uint32_t frames_per_beat) {
  /* notes starting at this 32nd tick */
  uint32_t start64 = tick32 * 8;
  for (int i = 0; i < pattern_n; i++) if (pattern[i].start64 == start64) trigger_melo(&pattern[i], frames_per_beat);
  if ((tick32 & 1) == 0) { dm_event_t ev[2]; int n = dm_on_clock(&DM, ev); for (int i = 0; i < n; i++) trigger_drum(&ev[i]); }
  tick32 = (tick32 + 1) % pattern_ticks();
}

void audio(int32_t *out, uint32_t frames) {
  uint32_t frames_per_beat = (SAMPLE_RATE * 60u) / cur_bpm();
  /* the platform clock helper (24 ticks/beat) drives the sequencer: its own
   * tempo, or the followed clock. 3 ticks = a 32nd note. Events are applied
   * at block start (<= 1 block of jitter). */
  const clock_event_t *ev; int nev = clock_events(&ev);
  for (int i = 0; i < nev; i++) {
    if (ev[i].what == CLOCK_START) { tick32 = 0; tick24 = 0; DM.step = 0; playing = 1; }
    else if (ev[i].what == CLOCK_STOP) playing = 0;
    else if (ev[i].what == CLOCK_CONTINUE) playing = 1;
    else if (ev[i].what == CLOCK_TICK && playing && ++tick24 >= 3) { tick24 = 0; audio_step(frames_per_beat); }
  }
  for (uint32_t i = 0; i < frames; i++) {
    int32_t s = 0;
    if (melo_voice.active) {
      melo_voice.phase += melo_voice.inc;
      s += (sine(melo_voice.phase) * melo_voice.env) / 32768 / 3;
      melo_voice.env = (melo_voice.env * 999) / 1000; if (melo_voice.env < 64) melo_voice.active = 0;
    }
    if (drum_voice.env > 64) {
      drum_voice.phase += drum_voice.inc;
      if (drum_voice.kind == 0) { s += (sine(drum_voice.phase) * drum_voice.env) / 32768 / 2; drum_voice.inc = (drum_voice.inc * 999) / 1000; }
      else { int32_t nz = (int32_t)(random32() & 0xffff) - 32768; s += (nz * drum_voice.env) / 32768 / (drum_voice.kind == 2 ? 4 : 3); }
      drum_voice.env = (drum_voice.env * 995) / 1000;
    }
    out[2 * i] += s; out[2 * i + 1] += s;
  }
  for (int i = 0; i < 24; i++) if (live[i].frames_left > 0) {
    live[i].frames_left -= (int32_t)frames;
    if (live[i].frames_left <= 0) { midi_note_off(live[i].ch, live[i].note); live[i].frames_left = 0; }
  }
}

/* ---- panel + screen (loop) ---- */
static const char *GEN_NAMES[4] = { "RANDOM", "MARKOV", "EUCLID", "CONTOUR" };
static const char *SCALE_NAMES[MG_SCALE_COUNT] = { "MAJOR", "MINOR", "DORIAN", "PHRYG", "LYDIAN", "MIXOLYD",
                                                   "PENT+", "PENT-", "BLUES", "CHROM", "WHOLE", "HARM" };
#define ACCENT ((uint16_t)0x07E0u) /* PLAY green: transport/playhead ONLY (design brief rule 1) */
#define DIM    ((uint16_t)0x4208u)
#define SHADE  ((uint16_t)0x2104u)
#define MID    ((uint16_t)0x8410u) /* inactive drum dots, secondary elements */
#define SOFT   ((uint16_t)0xE75Du) /* body text (ABOUT) */
#define MELO   ((uint16_t)0xFD80u) /* amber: GEN page accent */
#define DRUMC  ((uint16_t)0x065Fu) /* cyan: DRUM page accent */
#define GENC   ((uint16_t)0xB41Fu) /* violet: SYS page accent */
static int dirty = 1;
static char popup[28]; static uint32_t popup_until;
static void show_popup(const char *a, const char *b) {
  int i = 0; while (a && *a && i < 20) popup[i++] = *a++;
  if (b) { if (i < 24) popup[i++] = ' '; while (*b && i < 27) popup[i++] = *b++; }
  popup[i] = 0; popup_until = millis() + 1000;
}
/* piano roll: rows are the scale's own pitches (mg_scale_pitches list),
 * 32 columns of 16th steps. Window of 16 rows centred on the pattern. */
#define ROLL_X 24
#define ROLL_Y 50
#define ROLL_ROWS 16
static void draw_roll(void) {
  uint8_t pitches[MG_MAX_PITCHES];
  int np = mg_scale_pitches(P.key, P.scale, P.oct_lo * 12, P.oct_hi * 12 + 11, pitches, MG_MAX_PITCHES);
  int imin = np, imax = -1;
  for (int i = 0; i < pattern_n; i++)
    for (int j = 0; j < np; j++) if (pitches[j] == pattern[i].pitch) { if (j < imin) imin = j; if (j > imax) imax = j; }
  if (imax < 0) { imin = 0; imax = np - 1; }
  int rows = np < ROLL_ROWS ? np : ROLL_ROWS;
  int anchor = imin; /* lowest row shown, as a pitch-list index */
  if (imax - imin + 1 > rows) anchor = (imin + imax + 1 - rows) / 2;
  if (anchor + rows > np) anchor = np - rows;
  if (anchor < 0) anchor = 0;
  int cur = (int)(tick32 / 2);
  int win = (cur / 32) * 32; /* visible 32-step window (pattern length > 2 bars) */
  rect(ROLL_X + (cur - win) * 6, ROLL_Y, 6, rows * 8, SHADE); /* playhead column */
  if (pattern_ticks() > 64) { char wb[4]; format_int(wb, (int32_t)(win / 32 + 1)); text(224, ROLL_Y, wb, DIM, FONT_SMALL); }
  for (int r = 0; r < rows; r++) { /* root-row ticks on the left axis */
    int idx = anchor + (rows - 1 - r);
    if (np && pitches[idx] % 12 == P.key) rect(14, ROLL_Y + r * 8 + 3, 6, 2, DIM);
  }
  for (int b = 0; b <= 8; b++) rect(ROLL_X + b * 24, ROLL_Y, 1, rows * 8, SHADE); /* beat lines */
  for (int i = 0; i < pattern_n; i++) {
    int idx = -1;
    for (int j = 0; j < np; j++) if (pitches[j] == pattern[i].pitch) { idx = j; break; }
    if (idx < anchor || idx >= anchor + rows) continue;
    int col = pattern[i].start64 / 16;
    if (col < win || col >= win + 32) continue;
    int w = (pattern[i].dur64 / 16) * 6 - 1;
    if (w < 3) w = 3;
    if ((col - win) * 6 + w > 192) w = 192 - (col - win) * 6;
    int r = rows - 1 - (idx - anchor);
    rect(ROLL_X + (col - win) * 6, ROLL_Y + r * 8 + 1, w, 6, col == cur ? ACCENT : WHITE);
  }
}
static void draw_tile(int x, const char *label, int val, int max) {
  char buf[16];
  text(x, 214, label, WHITE, FONT_SMALL);
  format_int(buf, val); text(x + 38, 214, buf, WHITE, FONT_SMALL);
  rect(x, 232, 72, 5, DIM);
  rect(x, 232, (72 * val) / (max > 0 ? max : 1), 5, WHITE);
}
/* ---- pages + parameter editing (v0.3) ---- */
static int page; /* 0 MAIN, 1 GEN, 2 DRUM, 3 SYS */
static const char *SRC_NAMES[3] = { "AUTO", "MOTIF", "PATTERN" };
static const char *PITCH_NAMES[3] = { "WALK", "CYCLE", "RAND" };
static const char *DIR_NAMES[5] = { "UP", "DOWN", "UP-DN", "DN-UP", "RAND" };
static const char *PART_NAMES[4] = { "KICK", "SNARE", "HAT", "ACCENT" };
static const char *SET_NAMES[2] = { "GRIDS2", "CLASSIC" };
static void numval(char *buf, int v) { format_int(buf, v); }
/* GEN page: 4 knob params whose meaning follows the generator */
static void gen_info(int i, char *label, char *val, int *frac) {
  switch (P.gen) {
    case MG_GEN_RANDOM:
      if (i == 0) { label[0] = 0; numval(val, (P.density_q16 * 100) / 65536); *frac = (P.density_q16 * 100) / 65536; const char *l = "DENSITY"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; }
      else if (i == 1) { const char *l = "GATE"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, (P.gate64 * 100) / 64); *frac = (P.gate64 * 100) / 120; }
      else if (i == 2) { const char *l = "VEL"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, P.velocity); *frac = P.velocity * 100 / 127; }
      else { const char *l = "OCTAVE"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; val[0] = (char)('0' + P.oct_lo); val[1] = '-'; val[2] = (char)('0' + P.oct_hi); val[3] = 0; *frac = P.oct_lo * 20; }
      break;
    case MG_GEN_MARKOV:
      if (i == 0) { const char *l = "ORDER"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, P.order); *frac = P.order * 33; }
      else if (i == 1) { const char *l = "SOURCE"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; const char *v = SRC_NAMES[P.source % 3]; int j = 0; while (v[j]) val[j] = v[j], j++; val[j] = 0; *frac = (P.source % 3) * 50; }
      else if (i == 2) { const char *l = "DENSITY"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, (P.density_q16 * 100) / 65536); *frac = (P.density_q16 * 100) / 65536; }
      else { const char *l = "GATE"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, (P.gate64 * 100) / 64); *frac = (P.gate64 * 100) / 120; }
      break;
    case MG_GEN_EUCLIDEAN:
      if (i == 0) { const char *l = "PULSES"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, P.pulses); *frac = P.steps ? P.pulses * 100 / P.steps : 0; }
      else if (i == 1) { const char *l = "STEPS"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, P.steps); *frac = P.steps * 100 / 32; }
      else if (i == 2) { const char *l = "ROTATE"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, P.rotation); *frac = P.steps ? P.rotation * 100 / P.steps : 0; }
      else { const char *l = "PITCH"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; const char *v = PITCH_NAMES[P.pitch_mode % 3]; int j = 0; while (v[j]) val[j] = v[j], j++; val[j] = 0; *frac = (P.pitch_mode % 3) * 50; }
      break;
    default: /* CONTOUR */
      if (i == 0) { const char *l = "DIRECT"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; const char *v = DIR_NAMES[P.direction % 5]; int j = 0; while (v[j]) val[j] = v[j], j++; val[j] = 0; *frac = (P.direction % 5) * 25; }
      else if (i == 1) { const char *l = "OCTAVES"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, P.octaves); *frac = P.octaves * 33; }
      else if (i == 2) { const char *l = "DENSITY"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, (P.density_q16 * 100) / 65536); *frac = (P.density_q16 * 100) / 65536; }
      else { const char *l = "GATE"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, (P.gate64 * 100) / 64); *frac = (P.gate64 * 100) / 120; }
      break;
  }
}
static void gen_adjust(int i, int e) {
  int sg = e > 0 ? 1 : -1;
  switch (P.gen) {
    case MG_GEN_RANDOM:
      if (i == 0) P.density_q16 = (uint16_t)clampi((int)P.density_q16 + e * 2048, 0, 65535);
      else if (i == 1) P.gate64 = (uint16_t)clampi((int)P.gate64 + sg * 4, 8, 120);
      else if (i == 2) P.velocity = (uint8_t)clampi((int)P.velocity + sg * 4, 40, 127);
      else { int lo = clampi(P.oct_lo + sg, 1, 5); P.oct_lo = (uint8_t)lo; P.oct_hi = (uint8_t)(lo + 1); }
      break;
    case MG_GEN_MARKOV:
      if (i == 0) P.order = (uint8_t)clampi(P.order + sg, 1, 3);
      else if (i == 1) P.source = (uint8_t)((P.source + (sg > 0 ? 1 : 2)) % 3);
      else if (i == 2) P.density_q16 = (uint16_t)clampi((int)P.density_q16 + e * 2048, 0, 65535);
      else P.gate64 = (uint16_t)clampi((int)P.gate64 + sg * 4, 8, 120);
      break;
    case MG_GEN_EUCLIDEAN:
      if (i == 0) P.pulses = (uint8_t)clampi(P.pulses + sg, 1, P.steps);
      else if (i == 1) { P.steps = (uint8_t)clampi(P.steps + sg, 2, 32); if (P.pulses > P.steps) P.pulses = P.steps; if (P.rotation >= P.steps) P.rotation = (uint8_t)(P.steps - 1); }
      else if (i == 2) P.rotation = (uint8_t)((P.rotation + (sg > 0 ? 1 : P.steps - 1)) % P.steps);
      else P.pitch_mode = (uint8_t)((P.pitch_mode + (sg > 0 ? 1 : 2)) % 3);
      break;
    default:
      if (i == 0) P.direction = (uint8_t)((P.direction + (sg > 0 ? 1 : 4)) % 5);
      else if (i == 1) P.octaves = (uint8_t)clampi(P.octaves + sg, 1, 3);
      else if (i == 2) P.density_q16 = (uint16_t)clampi((int)P.density_q16 + e * 2048, 0, 65535);
      else P.gate64 = (uint16_t)clampi((int)P.gate64 + sg * 4, 8, 120);
      break;
  }
  regen();
}
/* DRUM page: fills, chaos, pattern set (parts are on SEL / ARP) */
static void drum_info(int i, char *label, char *val, int *frac) {
  const char *l = i == 0 ? "FILL A" : i == 1 ? "FILL B" : i == 2 ? "CHAOS" : "SET";
  int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0;
  if (i == 3) { const char *v = SET_NAMES[DM.pattern_set & 1]; int j = 0; while (v[j]) val[j] = v[j], j++; val[j] = 0; *frac = (DM.pattern_set & 1) * 100; }
  else { int v = i == 0 ? DM.fill[0] : i == 1 ? DM.fill[1] : DM.chaos; numval(val, v); *frac = v * 100 / 255; }
}
static void drum_adjust(int i, int e) {
  int sg = e > 0 ? 1 : -1;
  if (i == 0) DM.fill[0] = (uint8_t)clampi(DM.fill[0] + e * 4, 0, 255);
  else if (i == 1) DM.fill[1] = (uint8_t)clampi(DM.fill[1] + e * 4, 0, 255);
  else if (i == 2) DM.chaos = (uint8_t)clampi(DM.chaos + e * 4, 0, 255);
  else DM.pattern_set = (uint8_t)((DM.pattern_set + 1) & 1), (void)sg;
  compute_drum_hits();
}
/* SYS page: clock source, pattern length, sync out, notes in */
static void sys_info(int i, char *label, char *val, int *frac) {
  const char *l = i == 0 ? "CLOCK" : i == 1 ? "LENGTH" : i == 2 ? "SYNC OUT" : "NOTES IN";
  int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0;
  const char *v = 0;
  if (i == 0) { v = clock_ext ? "EXT" : "INT"; *frac = clock_ext * 100; }
  else if (i == 1) { numval(val, (int)(P.length64 / 64)); *frac = (int)(P.length64 / 64) * 100 / 16; return; }
  else if (i == 2) { v = sync_out ? "ON" : "OFF"; *frac = sync_out * 100; }
  else { v = notes_in ? "ON" : "OFF"; *frac = notes_in * 100; }
  int j = 0; while (v[j]) val[j] = v[j], j++; val[j] = 0;
}
static void sys_adjust(int i, int e) {
  int sg = e > 0 ? 1 : -1; (void)sg;
  if (i == 0) { clock_ext = !clock_ext; apply_clock(); show_popup("CLOCK", clock_ext ? "EXT" : "INT"); }
  else if (i == 1) { int beats = (int)(P.length64 / 64); beats = beats >= 16 ? 4 : beats * 2; P.length64 = (uint16_t)(beats * 64); if (tick32 >= pattern_ticks()) tick32 = 0; regen(); }
  else if (i == 2) { sync_out = !sync_out; clock_send(sync_out); }
  else notes_in = !notes_in;
}
static void draw_param_page(int kind) {
  for (int i = 0; i < 4; i++) {
    char label[12], val[16]; int frac = 0;
    if (kind == 1) drum_info(i, label, val, &frac); else if (kind == 2) sys_info(i, label, val, &frac); else gen_info(i, label, val, &frac);
    int x = 8 + (i & 1) * 114, y = 52 + (i >> 1) * 66;
    uint16_t acc = kind == 1 ? DRUMC : kind == 2 ? GENC : MELO;
    rect(x, y, 110, 60, SHADE);
    text(x + 8, y + 6, label, DIM, FONT_SMALL);
    text(x + 8, y + 22, val, acc, FONT_BIG);
    rect(x + 8, y + 48, 94, 5, DIM);
    rect(x + 8, y + 48, (94 * frac) / 100, 5, acc);
  }
}
static void draw_lane(void) {
  int cur = (int)(tick32 / 2);
  text(2, 186, "K", DIM, FONT_SMALL); text(2, 196, "S", DIM, FONT_SMALL); text(2, 206, "H", DIM, FONT_SMALL);
  for (int s2 = 0; s2 < 32; s2++) for (int part = 0; part < 3; part++)
    if (drum_hits[s2] & (1u << part)) rect(ROLL_X + s2 * 6 + 1, 188 + part * 10, 4, 4, s2 == cur ? ACCENT : WHITE);
    else rect(ROLL_X + s2 * 6 + 2, 189 + part * 10, 2, 2, MID);
}
/* the identity as the device reports it: build.py defines FELUCCA_ID for
 * the device build only; the emulator build reconstructs it from the stem
 * + the version's last digit (firmware.json stays the source of truth) */
static const char *reported_id(void) {
#ifdef FELUCCA_ID
  return FELUCCA_ID;
#else
  static char b[16]; int i = 0; const char *stem = "FM-1_3141";
  while (stem[i]) { b[i] = stem[i]; i++; }
  int n = 0; while (APP_VER[n]) n++;
  b[i++] = APP_VER[n - 1]; b[i] = 0; return b;
#endif
}
/* ---- boot splash (design brief s3.3, concept A redraw) + ABOUT (s4.1) ---- */
static int about;
static void draw_splash(void) {
  clear(BLACK);
  for (int i = 0; i < 6; i++) rect(60 + i * 24, 28, 1, 84, SHADE);
  for (int i = 0; i < 4; i++) rect(60, 28 + i * 28, 121, 1, SHADE);
  rect(141, 20, 5, 100, ACCENT); /* playhead first, amber bar drawn over it */
  rect(64, 92, 14, 16, WHITE); rect(88, 80, 14, 28, WHITE); rect(112, 64, 14, 44, WHITE); rect(160, 44, 14, 64, WHITE);
  rect(136, 52, 14, 56, MELO);
  { static const int xs[4] = { 64, 88, 112, 160 };
    for (int r = 0; r < 3; r++) for (int i = 0; i < 4; i++) rect(xs[i], 122 + r * 12, 6, 6, DRUMC); }
  text(56, 164, "MELODRUM", WHITE, FONT_BIG);
  { char vb[12]; int i = 0; vb[0] = 'V'; while (APP_VER[i] && i < 9) { vb[1 + i] = APP_VER[i]; i++; } vb[1 + i] = 0;
    text((240 - text_width(vb, FONT_SMALL)) / 2, 204, vb, DIM, FONT_SMALL); }
  text((240 - text_width(reported_id(), FONT_SMALL)) / 2, 222, reported_id(), DIM, FONT_SMALL);
}
static void draw_about(void) {
  char buf[24];
  clear(BLACK);
  text(8, 8, "MELODRUM", WHITE, FONT_BIG);
  text(8, 52, "VERSION ", DIM, FONT_SMALL); text(80, 52, APP_VER, SOFT, FONT_SMALL);
  text(8, 69, "IDENTITY ", DIM, FONT_SMALL); text(80, 69, reported_id(), SOFT, FONT_SMALL);
  text(8, 86, "SEED ", DIM, FONT_SMALL); format_int(buf, (int32_t)P.seed); text(80, 86, buf, SOFT, FONT_SMALL);
  text(8, 103, "MELO CH 1 - DRUM CH 10", SOFT, FONT_SMALL);
  text(8, 120, "USB MIDI OUT - NO TRS OUT", SOFT, FONT_SMALL);
  text(8, 154, "MELOGEN + DRUMMAP", SOFT, FONT_SMALL);
  text(8, 171, "BY YAKOV KHALINSKY", SOFT, FONT_SMALL);
  text(8, 188, "GPL-3.0 - FOMA PLATFORM", SOFT, FONT_SMALL);
  text(8, 205, "GRIDS (C) MUTABLE INSTRUMENTS", SOFT, FONT_SMALL);
}
static void draw(void) {
  char buf[40];
  if (about) { draw_about(); dirty = 0; return; }
  clear(BLACK);
  rect(8, 8, 14, 14, playing ? ACCENT : DIM);
  text(28, 6, GEN_NAMES[P.gen & 3], WHITE, FONT_BIG);
  if (clock_ext && !clock_bpm()) text(168, 6, "EXT", DIM, FONT_BIG); else { format_int(buf, (int32_t)cur_bpm()); text(168, 6, buf, WHITE, FONT_BIG); }
  if (page == 0) {
    text(8, 32, SCALE_NAMES[P.scale % MG_SCALE_COUNT], WHITE, FONT_SMALL);
    text(96, 32, "SEED ", DIM, FONT_SMALL); format_int(buf, (int32_t)P.seed); text(134, 32, buf, WHITE, FONT_SMALL);
    text(196, 32, playing ? "PLAY" : "STOP", playing ? ACCENT : DIM, FONT_SMALL);
    draw_roll();
    draw_lane();
    draw_tile(8, "DENS", (int)((P.density_q16 * 100) / 65536), 100);
    draw_tile(84, "DM X", DM.x, 255);
    draw_tile(160, "DM Y", DM.y, 255);
  } else if (page == 1) {
    rect(8, 35, 6, 6, MELO); text(20, 32, "GEN PARAMS", WHITE, FONT_SMALL);
    text(120, 32, "EDIT:NEXT  HOME:MAIN", DIM, FONT_SMALL);
    draw_param_page(0);
  } else if (page == 2) {
    rect(8, 35, 6, 6, DRUMC); text(20, 32, "DRUM  A:", WHITE, FONT_SMALL); text(92, 32, PART_NAMES[DM.mode[0] % 3], WHITE, FONT_SMALL);
    text(128, 32, "B:", DIM, FONT_SMALL); text(152, 32, PART_NAMES[DM.mode[1] % 4], WHITE, FONT_SMALL);
    text(8, 224, "SEL:A PART   ARP:B PART", DIM, FONT_SMALL);
    draw_param_page(1);
    draw_lane();
  } else {
    rect(8, 35, 6, 6, GENC); text(20, 32, "SYS", WHITE, FONT_SMALL);
    text(64, 32, clock_ext ? "FOLLOWING MIDI CLOCK" : "OWN TEMPO", DIM, FONT_SMALL);
    draw_param_page(2);
    text(8, 196, "LENGTH IN BEATS; CLOCK EXT = USB/TRS IN", DIM, FONT_SMALL);
    text(8, 216, ble_on ? "BLE MIDI ON (GLO TOGGLES)" : "BLE MIDI OFF (GLO TOGGLES)", DIM, FONT_SMALL);
  }
  if ((int32_t)(popup_until - millis()) > 0) {
    rect(20, 96, 200, 44, BLACK); rect(20, 96, 200, 2, WHITE); rect(20, 138, 200, 2, WHITE);
    text(32, 108, popup, WHITE, FONT_BIG);
  }
  dirty = 0;
}

void loop(void) {
  static uint32_t splash_until; static int splash_drawn, splash_done;
  if (!splash_done) {
    if (!splash_until) splash_until = millis() + 1600;
    int dismiss = 0;
    for (int b = 0; b < BTN_COUNT; b++) if (button_pressed(b)) dismiss = 1;
    for (int k = 0; k < KEY_COUNT; k++) if (key_pressed(k)) dismiss = 1;
    for (int e2 = 0; e2 < ENC_COUNT; e2++) if (encoder(e2)) dismiss = 1;
    if (dismiss || (int32_t)(millis() - splash_until) >= 0) { splash_done = 1; dirty = 1; }
    else { if (!splash_drawn) { draw_splash(); splash_drawn = 1; } return; }
  }
  if (about) {
    int exit = 0;
    for (int b = 0; b < BTN_COUNT; b++) if (button_pressed(b)) exit = 1;
    for (int k = 0; k < KEY_COUNT; k++) if (key_pressed(k)) exit = 1;
    for (int e2 = 0; e2 < ENC_COUNT; e2++) if (encoder(e2)) exit = 1;
    if (exit) about = 0;
    if (dirty || exit) draw();
    return;
  }
  { static int ble_applied = -1;
    if (ble_applied != ble_on) { bt_enable(ble_on ? BT_MIDI : 0); ble_applied = ble_on; } }
  if (button_pressed(BTN_GLO)) { ble_on = !ble_on; show_popup("BLE", ble_on ? "ON" : "OFF"); dirty = 1; }
  if (button_pressed(BTN_PLAY)) {
    if (clock_ext) show_popup("EXT CLOCK", 0);
    else if (playing) clock_stop(); else clock_start();
    dirty = 1;
  }
  if (button_pressed(BTN_SEQ)) { P.seed = ++seed_counter * 2654435761u; regen(); show_popup("SEED", 0); dirty = 1; }
  if (button_pressed(BTN_REC)) { P.seed = random32() | 1; regen(); show_popup("SEED", 0); dirty = 1; }
  if (button_pressed(BTN_SAVE)) { save_settings(); show_popup("SAVED", 0); dirty = 1; }
  int32_t e;
  if (button_pressed(BTN_EDIT)) { page = (page + 1) % 4; show_popup(page == 1 ? "GEN PARAMS" : page == 2 ? "DRUM" : page == 3 ? "SYS" : "MAIN", 0); dirty = 1; }
  if (button_pressed(BTN_HOME)) { if (page == 0) about = 1; else page = 0; dirty = 1; }
  { int ou = button_pressed(BTN_OCT_UP), od = button_pressed(BTN_OCT_DOWN);
    if (ou || od) {
    int d = ou ? 1 : -1;
    int lo = clampi(P.oct_lo + d, 1, 5); P.oct_lo = (uint8_t)lo; P.oct_hi = (uint8_t)(lo + 1); regen(); show_popup("OCTAVE", 0); dirty = 1;
    } }
  if (page == 2 && button_pressed(BTN_SEL)) { DM.mode[0] = (uint8_t)((DM.mode[0] + 1) % 3); compute_drum_hits(); show_popup("A", PART_NAMES[DM.mode[0]]); dirty = 1; }
  if (page == 2 && button_pressed(BTN_ARP)) { DM.mode[1] = (uint8_t)((DM.mode[1] + 1) % 4); compute_drum_hits(); show_popup("B", PART_NAMES[DM.mode[1]]); dirty = 1; }
  if ((e = encoder(ENC_SELECT)) != 0) { P.gen = (uint8_t)((P.gen + (e > 0 ? 1 : 3)) & 3); regen(); show_popup(GEN_NAMES[P.gen & 3], 0); dirty = 1; }
  if ((e = encoder(ENC_PRESETS)) != 0) { P.scale = (uint8_t)((P.scale + (e > 0 ? 1 : MG_SCALE_COUNT - 1)) % MG_SCALE_COUNT); regen(); show_popup(SCALE_NAMES[P.scale % MG_SCALE_COUNT], 0); dirty = 1; }
  if (page == 0) {
    if ((e = encoder(ENC_KNOB1)) != 0) { int d = (int)P.density_q16 + (int)e * 2048; P.density_q16 = (uint16_t)(d < 0 ? 0 : d > 65535 ? 65535 : d); regen(); dirty = 1; }
    if ((e = encoder(ENC_KNOB2)) != 0) { int v = (int)DM.x + (int)e * 4; DM.x = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); compute_drum_hits(); dirty = 1; }
    if ((e = encoder(ENC_KNOB3)) != 0) { int v = (int)DM.y + (int)e * 4; DM.y = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); compute_drum_hits(); dirty = 1; }
    if ((e = encoder(ENC_KNOB4)) != 0) { int v = (int)bpm + (int)e; bpm = (uint32_t)(v < 40 ? 40 : v > 240 ? 240 : v); clock_tempo(bpm * 100); dirty = 1; }
  } else {
    static const int KN[4] = { ENC_KNOB1, ENC_KNOB2, ENC_KNOB3, ENC_KNOB4 };
    for (int k = 0; k < 4; k++) if ((e = encoder(KN[k])) != 0) { if (page == 1) gen_adjust(k, (int)e); else if (page == 2) drum_adjust(k, (int)e); else sys_adjust(k, (int)e); dirty = 1; }
  }
  if (!playing) { /* keys play manually; bottom octave also sets the root */
  { uint8_t st, a, b;
    while (midi_read(&st, &a, &b)) {
      if (!notes_in) continue;
      if ((st & 0xF0) == 0x90 && b > 0) { midi_send(st, a, b); if (!playing) { P.key = a % 12; regen(); dirty = 1; } }
      else if ((st & 0xF0) == 0x80 || ((st & 0xF0) == 0x90 && b == 0)) midi_send(st, a, b);
    } }
    for (int k = 0; k < KEY_COUNT; k++) if (key_pressed(k)) {
      midi_note_on(MELO_CH, (uint8_t)(KEY_FIRST_NOTE + k), 100);
      if (k < 12) { P.key = (uint8_t)k; regen(); dirty = 1; }
    }
    for (int k = 0; k < KEY_COUNT; k++) if (key_released(k)) midi_note_off(MELO_CH, (uint8_t)(KEY_FIRST_NOTE + k));
  }
  static uint32_t last_draw; static uint32_t last_step = 99;
  if (dirty || tick32 / 2 != last_step || millis() - last_draw > 250) { draw(); last_draw = millis(); last_step = tick32 / 2; }
}
