/* main.c — Melodrum: Melogen + DrumMap on the M-Vave FM-1, on the foma platform.
 * Everything except this file is platform-free C99 (see tests/).
 * MIDI out: USB (TRS on the FM-1 is input-only). Melody ch 1, drums ch 10.
 * Sequencing runs in audio() at 32nd-note resolution; loop() owns panel+screen. */
#include "fm1.h"
#include "melogen.h"
#include "drummap.h"

#define MELO_CH 0   /* MIDI channel 1 */
#define DRUM_CH 9   /* MIDI channel 10 */
#define TICKS_PER_PATTERN 64 /* 32nd notes in 8 beats */

static mg_params_t P;
static mg_note_t pattern[MG_MAX_NOTES];
static int pattern_n;
static dm_t DM;
static volatile int playing;
static volatile uint32_t bpm = 120;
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

void setup(void) {
  mg_defaults(&P);
  P.gen = MG_GEN_EUCLIDEAN; P.scale = MG_SCALE_MINOR; P.seed = 42;
  dm_init(&DM); DM.fill[0] = 200; DM.fill[1] = 180; DM.x = 64; DM.y = 128;
  regen();
  clear(BLACK);
}

static void audio_step(uint32_t frames_per_beat) {
  /* notes starting at this 32nd tick */
  uint32_t start64 = tick32 * 8;
  for (int i = 0; i < pattern_n; i++) if (pattern[i].start64 == start64) trigger_melo(&pattern[i], frames_per_beat);
  if ((tick32 & 1) == 0) { dm_event_t ev[2]; int n = dm_on_clock(&DM, ev); for (int i = 0; i < n; i++) trigger_drum(&ev[i]); }
  tick32 = (tick32 + 1) % TICKS_PER_PATTERN;
}

void audio(int32_t *out, uint32_t frames) {
  static uint32_t sample_count, samples_per_tick;
  uint32_t frames_per_beat = (SAMPLE_RATE * 60u) / bpm;
  samples_per_tick = frames_per_beat / 8; /* a 32nd note */
  for (uint32_t i = 0; i < frames; i++) {
    if (playing) {
      if (sample_count == 0) audio_step(frames_per_beat);
      if (++sample_count >= samples_per_tick) sample_count = 0;
    }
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
#define ACCENT ((uint16_t)0x07E0u) /* green: playhead only, everything else monochrome */
#define DIM    ((uint16_t)0x4208u)
#define SHADE  ((uint16_t)0x2104u)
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
  rect(ROLL_X + cur * 6, ROLL_Y, 6, rows * 8, SHADE); /* playhead column */
  for (int r = 0; r < rows; r++) { /* root-row ticks on the left axis */
    int idx = anchor + (rows - 1 - r);
    if (np && pitches[idx] % 12 == P.key) rect(14, ROLL_Y + r * 8 + 3, 6, 2, DIM);
  }
  for (int b = 0; b <= 8; b++) rect(ROLL_X + b * 24, ROLL_Y, 1, rows * 8, SHADE); /* beat lines */
  for (int i = 0; i < pattern_n; i++) {
    int idx = -1;
    for (int j = 0; j < np; j++) if (pitches[j] == pattern[i].pitch) { idx = j; break; }
    if (idx < anchor || idx >= anchor + rows) continue;
    int col = pattern[i].start64 / 16, w = (pattern[i].dur64 / 16) * 6 - 1;
    if (w < 3) w = 3;
    if (col * 6 + w > 192) w = 192 - col * 6;
    int r = rows - 1 - (idx - anchor);
    rect(ROLL_X + col * 6, ROLL_Y + r * 8 + 1, w, 6, col == cur ? ACCENT : WHITE);
  }
}
static void draw_tile(int x, const char *label, int val, int max) {
  char buf[16];
  text(x, 214, label, WHITE, FONT_SMALL);
  format_int(buf, val); text(x + 38, 214, buf, WHITE, FONT_SMALL);
  rect(x, 232, 72, 5, DIM);
  rect(x, 232, (72 * val) / (max > 0 ? max : 1), 5, WHITE);
}
static void draw(void) {
  char buf[40];
  clear(BLACK);
  rect(8, 8, 14, 14, playing ? ACCENT : DIM);
  text(28, 6, GEN_NAMES[P.gen & 3], WHITE, FONT_BIG);
  format_int(buf, (int32_t)bpm); text(168, 6, buf, WHITE, FONT_BIG);
  text(8, 32, SCALE_NAMES[P.scale % MG_SCALE_COUNT], WHITE, FONT_SMALL);
  text(96, 32, "SEED ", DIM, FONT_SMALL); format_int(buf, (int32_t)P.seed); text(134, 32, buf, WHITE, FONT_SMALL);
  text(196, 32, playing ? "PLAY" : "STOP", playing ? ACCENT : DIM, FONT_SMALL);
  draw_roll();
  int cur = (int)(tick32 / 2); /* drum lane: 3 dot rows under the roll */
  text(2, 186, "K", DIM, FONT_SMALL); text(2, 196, "S", DIM, FONT_SMALL); text(2, 206, "H", DIM, FONT_SMALL);
  for (int s2 = 0; s2 < 32; s2++) for (int part = 0; part < 3; part++)
    if (drum_hits[s2] & (1u << part)) rect(ROLL_X + s2 * 6 + 1, 188 + part * 10, 4, 4, s2 == cur ? ACCENT : WHITE);
  draw_tile(8, "DENS", (int)((P.density_q16 * 100) / 65536), 100);
  draw_tile(84, "DM X", DM.x, 255);
  draw_tile(160, "DM Y", DM.y, 255);
  if ((int32_t)(popup_until - millis()) > 0) {
    rect(20, 96, 200, 44, BLACK); rect(20, 96, 200, 2, WHITE); rect(20, 138, 200, 2, WHITE);
    text(32, 108, popup, WHITE, FONT_BIG);
  }
  dirty = 0;
}

typedef struct { uint32_t seed, bpm; uint8_t gen, scale, x, y, f0, f1; uint16_t density; } saved_t;
void loop(void) {
  if (button_pressed(BTN_PLAY)) { playing = !playing; if (playing) { tick32 = 0; DM.step = 0; midi_send(0xFA, 0, 0); } else midi_send(0xFC, 0, 0); dirty = 1; }
  if (button_pressed(BTN_SEQ)) { P.seed = ++seed_counter * 2654435761u; regen(); show_popup("SEED", 0); dirty = 1; }
  if (button_pressed(BTN_REC)) { P.seed = random32() | 1; regen(); show_popup("SEED", 0); dirty = 1; }
  if (button_pressed(BTN_SAVE)) { saved_t s = { P.seed, bpm, P.gen, P.scale, DM.x, DM.y, DM.fill[0], DM.fill[1], P.density_q16 }; settings_save(&s, sizeof s); }
  int32_t e;
  if ((e = encoder(ENC_SELECT)) != 0) { P.gen = (uint8_t)((P.gen + (e > 0 ? 1 : 3)) & 3); regen(); show_popup(GEN_NAMES[P.gen & 3], 0); dirty = 1; }
  if ((e = encoder(ENC_PRESETS)) != 0) { P.scale = (uint8_t)((P.scale + (e > 0 ? 1 : MG_SCALE_COUNT - 1)) % MG_SCALE_COUNT); regen(); show_popup(SCALE_NAMES[P.scale % MG_SCALE_COUNT], 0); dirty = 1; }
  if ((e = encoder(ENC_KNOB1)) != 0) { int d = (int)P.density_q16 + (int)e * 2048; P.density_q16 = (uint16_t)(d < 0 ? 0 : d > 65535 ? 65535 : d); regen(); dirty = 1; }
  if ((e = encoder(ENC_KNOB2)) != 0) { int v = (int)DM.x + (int)e * 4; DM.x = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); compute_drum_hits(); dirty = 1; }
  if ((e = encoder(ENC_KNOB3)) != 0) { int v = (int)DM.y + (int)e * 4; DM.y = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); compute_drum_hits(); dirty = 1; }
  if ((e = encoder(ENC_KNOB4)) != 0) { int v = (int)bpm + (int)e; bpm = (uint32_t)(v < 40 ? 40 : v > 240 ? 240 : v); dirty = 1; }
  if (!playing) { /* keys play manually; bottom octave also sets the root */
    for (int k = 0; k < KEY_COUNT; k++) if (key_pressed(k)) {
      midi_note_on(MELO_CH, (uint8_t)(KEY_FIRST_NOTE + k), 100);
      if (k < 12) { P.key = (uint8_t)k; regen(); dirty = 1; }
    }
    for (int k = 0; k < KEY_COUNT; k++) if (key_released(k)) midi_note_off(MELO_CH, (uint8_t)(KEY_FIRST_NOTE + k));
  }
  static uint32_t last_draw; static uint32_t last_step = 99;
  if (dirty || tick32 / 2 != last_step || millis() - last_draw > 250) { draw(); last_draw = millis(); last_step = tick32 / 2; }
}
