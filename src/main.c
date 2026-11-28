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

static void regen(void) { pattern_n = mg_generate(&P, pattern, pattern_n, pattern, MG_MAX_NOTES); }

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
static int dirty = 1;
static void draw(void) {
  char buf[40]; int y = 8;
  clear(BLACK);
  text(8, y, "MELODRUM 0.1", WHITE, FONT_BIG); y += 40;
  text(8, y, playing ? "PLAYING" : "STOPPED", WHITE, FONT_SMALL); y += 20;
  format_int(buf, (int32_t)bpm); text(8, y, "BPM ", WHITE, FONT_SMALL); text(48, y, buf, WHITE, FONT_SMALL); y += 20;
  text(8, y, "GEN ", WHITE, FONT_SMALL); text(48, y, GEN_NAMES[P.gen & 3], WHITE, FONT_SMALL); y += 20;
  text(8, y, "SCALE ", WHITE, FONT_SMALL); text(64, y, SCALE_NAMES[P.scale % MG_SCALE_COUNT], WHITE, FONT_SMALL); y += 20;
  format_int(buf, (int32_t)P.seed); text(8, y, "SEED ", WHITE, FONT_SMALL); text(56, y, buf, WHITE, FONT_SMALL); y += 20;
  format_int(buf, (int32_t)((P.density_q16 * 100) / 65536)); text(8, y, "DENS ", WHITE, FONT_SMALL); text(56, y, buf, WHITE, FONT_SMALL); y += 20;
  format_int(buf, DM.x); text(8, y, "DM X ", WHITE, FONT_SMALL); text(56, y, buf, WHITE, FONT_SMALL);
  format_int(buf, DM.y); text(120, y, "Y ", WHITE, FONT_SMALL); text(144, y, buf, WHITE, FONT_SMALL); y += 28;
  /* step bar: 32 steps */
  for (int s = 0; s < 32; s++) rect(8 + s * 7, y, 5, 10, (tick32 / 2 == (uint32_t)s) ? WHITE : (uint16_t)0x4208u);
  dirty = 0;
}

typedef struct { uint32_t seed, bpm; uint8_t gen, scale, x, y, f0, f1; uint16_t density; } saved_t;
void loop(void) {
  if (button_pressed(BTN_PLAY)) { playing = !playing; if (playing) { tick32 = 0; DM.step = 0; midi_send(0xFA, 0, 0); } else midi_send(0xFC, 0, 0); dirty = 1; }
  if (button_pressed(BTN_SEQ)) { P.seed = ++seed_counter * 2654435761u; regen(); dirty = 1; }
  if (button_pressed(BTN_REC)) { P.seed = random32() | 1; regen(); dirty = 1; }
  if (button_pressed(BTN_SAVE)) { saved_t s = { P.seed, bpm, P.gen, P.scale, DM.x, DM.y, DM.fill[0], DM.fill[1], P.density_q16 }; settings_save(&s, sizeof s); }
  int32_t e;
  if ((e = encoder(ENC_SELECT)) != 0) { P.gen = (uint8_t)((P.gen + (e > 0 ? 1 : 3)) & 3); regen(); dirty = 1; }
  if ((e = encoder(ENC_PRESETS)) != 0) { P.scale = (uint8_t)((P.scale + (e > 0 ? 1 : MG_SCALE_COUNT - 1)) % MG_SCALE_COUNT); regen(); dirty = 1; }
  if ((e = encoder(ENC_KNOB1)) != 0) { int d = (int)P.density_q16 + (int)e * 2048; P.density_q16 = (uint16_t)(d < 0 ? 0 : d > 65535 ? 65535 : d); regen(); dirty = 1; }
  if ((e = encoder(ENC_KNOB2)) != 0) { int v = (int)DM.x + (int)e * 4; DM.x = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); dirty = 1; }
  if ((e = encoder(ENC_KNOB3)) != 0) { int v = (int)DM.y + (int)e * 4; DM.y = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); dirty = 1; }
  if ((e = encoder(ENC_KNOB4)) != 0) { int v = (int)bpm + (int)e; bpm = (uint32_t)(v < 40 ? 40 : v > 240 ? 240 : v); dirty = 1; }
  if (!playing) { /* keys play manually; bottom octave also sets the root */
    for (int k = 0; k < KEY_COUNT; k++) if (key_pressed(k)) {
      midi_note_on(MELO_CH, (uint8_t)(KEY_FIRST_NOTE + k), 100);
      if (k < 12) { P.key = (uint8_t)k; regen(); dirty = 1; }
    }
    for (int k = 0; k < KEY_COUNT; k++) if (key_released(k)) midi_note_off(MELO_CH, (uint8_t)(KEY_FIRST_NOTE + k));
  }
  static uint32_t last_draw;
  if (dirty || millis() - last_draw > 250) { draw(); last_draw = millis(); }
}
