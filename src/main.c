/* main.c — Melodrum v1.5: Melogen + DrumMap on the M-Vave FM-1, on the foma platform.
 * Pages: MAIN (roll) / GEN (generator params) / DRUM (fills, chaos, parts) — EDIT cycles, HOME returns.
 * Everything except this file is platform-free C99 (see tests/).
 * MIDI out: USB (TRS on the FM-1 is input-only). Melody ch 1, drums ch 10.
 * Sequencing runs in audio() at 32nd-note resolution; loop() owns panel+screen. */
#include "fm1.h"
#include "melogen.h"
#include "drummap.h"
#include "ui.h"

#define MELO_CH 0   /* MIDI channel 1 */
#define DRUM_CH 9   /* MIDI channel 10 */

mg_params_t P;
mg_note_t pattern[MG_MAX_NOTES];
int pattern_n;
dm_t DM;
volatile int playing;
volatile uint32_t bpm = 120;
static volatile int step_ticks = 3;   /* clock ticks until the next 32nd step (swing stretches/shrinks it) */
int clock_ext;                 /* 0: own tempo, 1: follow incoming MIDI clock */
int sync_out = 1;              /* send clock + transport out over USB */
int notes_in = 1;              /* MIDI in: notes thru + root-set when stopped */
int ble_on;                    /* BLE MIDI (GLO toggles); applied in loop via bt_enable */
uint32_t pattern_ticks(void) { return P.length64 / 8; } /* 32nd notes in the pattern */
uint32_t cur_bpm(void) { if (clock_ext) { uint32_t b = clock_bpm() / 100; if (b) return b; } return bpm; }
void apply_clock(void) { clock_follow(clock_ext ? MIDI_ANY : 0); clock_send(sync_out); clock_tempo(bpm * 100); }
volatile uint32_t tick32;      /* current 32nd-note index in the pattern */
static uint32_t seed_counter = 1;

/* ---- synth voice (v0.7): osc -> resonant lowpass (SVF) + filter env -> ADSR.
 * Integer-only; filter coefficients recomputed per audio block, envelopes
 * per sample. Drums keep their tiny placeholder voices. ---- */
synth_t SYN = { 200, 70, 100, 80, 8, 100, 140, 70, 2 }; /* cutoff reso fenv fdec atk dec sus rel wave */
typedef struct {
  uint32_t phase, inc; uint8_t note; int active;
  int32_t env; int stage;              /* amp env: 0 A, 1 D, 2 S, 3 R, 4 off */
  int32_t atk_r, dec_r, rel_r, sus_l;
  int32_t fenv_v, fdec_r; int fstage;  /* filter env: attack (fast) then decay to 0 */
  int32_t flow, fband, fcoef, fdamp;   /* SVF state + per-block coefficients */
} svoice_t;
static svoice_t SV;
static int32_t env_samples(uint8_t v) { return 44 + ((int32_t)v * v * 10) / 16; } /* ~1 ms .. ~0.9 s */
static void synth_rates(void) {
  SV.atk_r = 32768 / env_samples(SYN.atk); if (SV.atk_r < 1) SV.atk_r = 1;
  SV.sus_l = (int32_t)SYN.sus * 128;
  SV.dec_r = (32768 - SV.sus_l) / env_samples(SYN.dec); if (SV.dec_r < 1) SV.dec_r = 1;
  SV.fdec_r = 32768 / env_samples(SYN.fdec); if (SV.fdec_r < 1) SV.fdec_r = 1;
}
static void synth_block_coef(void) {
  SV.sus_l = (int32_t)SYN.sus * 128; /* sustain tweaks land live */
  int32_t add = ((int32_t)SYN.fenv * (SV.fenv_v >> 7)) >> 8;
  int v = clampi((int)SYN.cutoff + (int)add, 0, 255);
  int32_t fc = 80 * (1 << (v >> 5)) * (32 + (v & 31)) / 32; if (fc > 12000) fc = 12000;
  SV.fcoef = (2 * fc * 32768) / 44100;
  SV.fdamp = 800 + ((255 - (int32_t)SYN.reso) * 24000) / 255;
}
static void synth_note_on(uint8_t pitch) {
  SV.phase = 0; SV.inc = note_inc(pitch); SV.note = pitch; SV.active = 1;
  synth_rates();
  SV.stage = 0; SV.fstage = 0; SV.fenv_v = 0;
}
static void synth_release(void) { if (SV.active && SV.stage != 3) { SV.stage = 3; SV.rel_r = SV.env / env_samples(SYN.rel) + 1; } }
static int32_t synth_osc(void) {
  uint32_t ph16 = SV.phase >> 16;
  switch (SYN.wave & 3) {
    case 1: return ph16 < 32768 ? (int32_t)(ph16 << 1) - 32768 : 32768 - (int32_t)((ph16 - 32768) << 1);
    case 2: return (int32_t)ph16 - 32768;
    case 3: return (SV.phase & 0x80000000u) ? 30000 : -30000;
    default: return sine(SV.phase) >> 1;
  }
}
static int32_t synth_step(void) {
  if (SV.stage == 0) { SV.env += SV.atk_r; if (SV.env >= 32768) { SV.env = 32768; SV.stage = 1; } }
  else if (SV.stage == 1) { SV.env -= SV.dec_r; if (SV.env <= SV.sus_l) { SV.env = SV.sus_l; SV.stage = 2; } }
  else if (SV.stage == 2) SV.env = SV.sus_l;
  else if (SV.stage == 3) { SV.env -= SV.rel_r; if (SV.env <= 0) { SV.env = 0; SV.stage = 4; SV.active = 0; } }
  if (SV.fstage == 0) { SV.fenv_v += 220; if (SV.fenv_v >= 32768) { SV.fenv_v = 32768; SV.fstage = 1; } }
  else if (SV.fstage == 1) { SV.fenv_v -= SV.fdec_r; if (SV.fenv_v < 0) SV.fenv_v = 0; }
  SV.phase += SV.inc;
  int32_t in = synth_osc();
  SV.flow += (int32_t)(((int64_t)SV.fcoef * SV.fband) >> 15);
  int32_t high = in - SV.flow - (int32_t)(((int64_t)SV.fdamp * SV.fband) >> 15);
  SV.fband += (int32_t)(((int64_t)SV.fcoef * high) >> 15);
  return (SV.flow * SV.env) >> 15;
}
static struct { int32_t env; uint32_t phase, inc; int32_t dsh; } drum_voice[3]; /* one voice per part (0 kick, 1 snare, 2 hat): hats no longer cut the kick */
static int32_t sc_env; /* sidechain: set to full by every kick hit, decays back; ducks the synth voice */
drumctl_t DCT = { { 255, 255, 255 }, 127, 45, 128, 128, 128, 0 }; /* lvl[3], acc vel, kick tune, k/s/h decay, swing */
uint8_t drum_mute[3]; /* key mutes: the first group of three black keys, top left — F#3/G#3/A#3 (keys 1/3/5) */
uint16_t xox[2], xox_acc[2]; /* XOX step patterns (kick, snare): a channel with any step set replaces DrumMap for that part */
uint8_t xox_ch;              /* STEP page: channel being edited */
static const int WHITE_KEYS[16] = { 0, 2, 4, 5, 7, 9, 11, 12, 14, 16, 17, 19, 21, 23, 24, 26 }; /* the 16 white keys = 16 steps */
static const int MUTE_KEYS[3] = { 1, 3, 5 };
static int mute_part_of_key(int k) { for (int i = 0; i < 3; i++) if (MUTE_KEYS[i] == k) return i; return -1; }
static int try_mute_key(int k) { int mp = mute_part_of_key(k); if (mp < 0) return 0;
  drum_mute[mp] = !drum_mute[mp]; led_key(k, drum_mute[mp]);
  show_popup(mp == 0 ? "KICK" : mp == 1 ? "SNARE" : "HAT", drum_mute[mp] ? "MUTED" : "ON"); return 1; }
static int step_adj(uint32_t fired) { /* swing: odd 16ths late — step 1 of each 4 lasts longer, step 3 shorter */
  int sw = (DCT.swing * 2) / 255;
  return (fired % 4 == 1) ? sw : (fired % 4 == 3) ? -sw : 0;
}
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
  synth_note_on(n->pitch);
}
static void trigger_drum(const dm_event_t *e) {
  static const uint8_t GM[3] = { DM_GM_KICK, DM_GM_SNARE, DM_GM_HAT };
  int part = e->part < 3 ? e->part : 0;
  int lvl = DCT.lvl[part];
  if (!lvl || drum_mute[part]) return; /* muted (level 0 or key mute): no MIDI, no voice */
  uint8_t note = GM[part];
  int vel = (e->accent ? DCT.acc : 100) * lvl / 255; if (vel < 1) vel = 1;
  midi_note_on(DRUM_CH, note, (uint8_t)vel);
  for (int i = 0; i < 24; i++) if (!live[i].frames_left) {
    live[i].note = note; live[i].ch = DRUM_CH; live[i].frames_left = 2205; break;
  }
  if (part == 0) sc_env = 32767; /* the kick ducks the voice */
  { int dec = part == 0 ? DCT.kdec : part == 1 ? DCT.sdec : DCT.hdec;
    int base = part == 0 ? 10 : part == 1 ? 9 : 8; /* decay law: env -= env>>dsh per sample, tau = 2^dsh samples */
    drum_voice[part].env = (e->accent ? 26000 : 20000) * lvl / 255;
    drum_voice[part].phase = 0; drum_voice[part].inc = note_inc(part == 0 ? DCT.tune : 90);
    drum_voice[part].dsh = base + (dec * 4) / 255; }
}

uint8_t drum_hits[32]; /* per 16th step: bit0 kick, bit1 snare, bit2 hat, bit3 any-accent */
void compute_drum_hits(void) {
  dm_t c = DM; c.step = 0; /* clone: chaos is 0, so the clone's pattern is exact */
  for (int s = 0; s < 32; s++) {
    dm_event_t ev[2]; int n = dm_on_clock(&c, ev); uint8_t m = 0;
    for (int i = 0; i < n; i++) { m |= (uint8_t)(1u << (ev[i].part < 3 ? ev[i].part : 0)); if (ev[i].accent) m |= 8; }
    drum_hits[s] = m;
  }
  if (xox[0]) dm_xox_overlay(drum_hits, 0, xox[0], xox_acc[0]);
  if (xox[1]) dm_xox_overlay(drum_hits, 1, xox[1], xox_acc[1]);
}
void regen(void) { pattern_n = mg_generate(&P, pattern, pattern_n, pattern, MG_MAX_NOTES); compute_drum_hits(); }

typedef struct { uint32_t magic, seed, bpm; uint8_t gen, scale, key, oct_lo, oct_hi;
                 uint8_t pulses, steps, rotation, pitch_mode, order, source, direction, octaves;
                 uint8_t x, y, f0, f1, chaos, pattern_set, mode0, mode1;
                 uint16_t density, gate64; uint8_t velocity, clock_ext, sync_out, notes_in; uint16_t length64, pad;
                 uint8_t cutoff, reso, fenv, fdec, atk, dec, sus, rel, wave; uint8_t lvl0, lvl1, lvl2, acc, tune, kdec, sdec, hdec, swing, spad0; uint16_t xox0, xox1, xa0, xa1; } saved_t;
#define SAVE_MAGIC 0x4D453037u /* "ME07" */
int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void save_settings(void) {
  saved_t v = { SAVE_MAGIC, P.seed, bpm, P.gen, P.scale, P.key, P.oct_lo, P.oct_hi,
                P.pulses, P.steps, P.rotation, P.pitch_mode, P.order, P.source, P.direction, P.octaves,
                DM.x, DM.y, DM.fill[0], DM.fill[1], DM.chaos, DM.pattern_set, DM.mode[0], DM.mode[1],
                P.density_q16, P.gate64, P.velocity, (uint8_t)clock_ext, (uint8_t)sync_out, (uint8_t)notes_in, P.length64, (uint16_t)(ble_on ? 1 : 0),
                SYN.cutoff, SYN.reso, SYN.fenv, SYN.fdec, SYN.atk, SYN.dec, SYN.sus, SYN.rel, SYN.wave,
                DCT.lvl[0], DCT.lvl[1], DCT.lvl[2], DCT.acc, DCT.tune, DCT.kdec, DCT.sdec, DCT.hdec, DCT.swing, (uint8_t)(drum_mute[0] | (drum_mute[1] << 1) | (drum_mute[2] << 2)), xox[0], xox[1], xox_acc[0], xox_acc[1] };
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
  SYN.cutoff = v.cutoff; SYN.reso = v.reso; SYN.fenv = v.fenv; SYN.fdec = v.fdec;
  SYN.atk = v.atk; SYN.dec = v.dec; SYN.sus = v.sus; SYN.rel = v.rel; SYN.wave = v.wave & 3;
  DCT.lvl[0] = v.lvl0; DCT.lvl[1] = v.lvl1; DCT.lvl[2] = v.lvl2;
  DCT.acc = (uint8_t)clampi(v.acc, 60, 127); DCT.tune = (uint8_t)clampi(v.tune, 30, 60);
  DCT.kdec = v.kdec; DCT.sdec = v.sdec; DCT.hdec = v.hdec; DCT.swing = v.swing;
  drum_mute[0] = v.spad0 & 1; drum_mute[1] = (v.spad0 >> 1) & 1; drum_mute[2] = (v.spad0 >> 2) & 1;
  xox[0] = v.xox0; xox[1] = v.xox1; xox_acc[0] = v.xa0; xox_acc[1] = v.xa1;
}
void setup(void) {
  mg_defaults(&P);
  P.gen = MG_GEN_EUCLIDEAN; P.scale = MG_SCALE_MINOR; P.seed = 42;
  dm_init(&DM); DM.fill[0] = 200; DM.fill[1] = 180; DM.x = 64; DM.y = 128;
  load_settings();
  led_backlight(1); /* every key glows dimly, so unselected keys stay readable */
  for (int i = 0; i < 3; i++) led_key(MUTE_KEYS[i], drum_mute[i]);
  apply_clock();
  regen();
  clear(BLACK);
}

static void audio_step(uint32_t frames_per_beat) {
  /* notes starting at this 32nd tick */
  uint32_t start64 = tick32 * 8;
  for (int i = 0; i < pattern_n; i++) if (pattern[i].start64 == start64) trigger_melo(&pattern[i], frames_per_beat);
  if ((tick32 & 1) == 0) {
    dm_event_t ev[2]; int n = dm_on_clock(&DM, ev);
    int s16 = (int)((tick32 / 2) & 15);
    for (int part = 0; part < 2; part++) if (xox[part] && ((xox[part] >> s16) & 1)) {
      dm_event_t xe; xe.ch = (uint8_t)part; xe.part = (uint8_t)part; xe.accent = (uint8_t)((xox_acc[part] >> s16) & 1);
      trigger_drum(&xe);
    }
    for (int i = 0; i < n; i++) { int p2 = ev[i].part < 3 ? ev[i].part : 0; if (p2 < 2 && xox[p2]) continue; trigger_drum(&ev[i]); }
  }
  tick32 = (tick32 + 1) % pattern_ticks();
}

void audio(int32_t *out, uint32_t frames) {
  uint32_t frames_per_beat = (SAMPLE_RATE * 60u) / cur_bpm();
  /* the platform clock helper (24 ticks/beat) drives the sequencer: its own
   * tempo, or the followed clock. 3 ticks = a 32nd note. Events are applied
   * at block start (<= 1 block of jitter). */
  synth_block_coef();
  const clock_event_t *ev; int nev = clock_events(&ev);
  for (int i = 0; i < nev; i++) {
    if (ev[i].what == CLOCK_START) { tick32 = 0; step_ticks = 3; DM.step = 0; playing = 1; }
    else if (ev[i].what == CLOCK_STOP) { playing = 0; synth_release(); }
    else if (ev[i].what == CLOCK_CONTINUE) playing = 1;
    else if (ev[i].what == CLOCK_TICK && playing && --step_ticks <= 0) { uint32_t fired = tick32; audio_step(frames_per_beat); step_ticks = 3 + step_adj(fired); }
  }
  for (uint32_t i = 0; i < frames; i++) {
    int32_t s = 0;
    if (SV.active) { int32_t vs = synth_step(); int32_t gain = 32767 - ((sc_env * 5) >> 3); s += (vs * gain) / 98301; }
    if (sc_env > 0) { sc_env -= sc_env >> 13; if (sc_env < 8) sc_env = 0; } /* release, tau ~190 ms */
    for (int v = 0; v < 3; v++) if (drum_voice[v].env > 64) {
      drum_voice[v].phase += drum_voice[v].inc;
      if (v == 0) { s += (sine(drum_voice[v].phase) * drum_voice[v].env) / 32768; drum_voice[v].inc = (drum_voice[v].inc * 999) / 1000; }
      else { int32_t nz = (int32_t)(random32() & 0xffff) - 32768; s += (nz * drum_voice[v].env) / 32768 / (v == 2 ? 4 : 3); }
      drum_voice[v].env -= drum_voice[v].env >> drum_voice[v].dsh;
    }
    out[2 * i] += s; out[2 * i + 1] += s;
  }
  for (int i = 0; i < 24; i++) if (live[i].frames_left > 0) {
    live[i].frames_left -= (int32_t)frames;
    if (live[i].frames_left <= 0) { midi_note_off(live[i].ch, live[i].note); if (live[i].ch == MELO_CH && live[i].note == SV.note) synth_release(); live[i].frames_left = 0; }
  }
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
  int dirty_at_entry = dirty; static uint32_t last_change; static int settings_pending;
  if (button_pressed(BTN_GLO)) { ble_on = !ble_on; show_popup("BLE", ble_on ? "ON" : "OFF"); dirty = 1; }
  if (button_pressed(BTN_PLAY)) {
    if (clock_ext) show_popup("EXT CLOCK", 0);
    else if (playing) clock_stop(); else clock_start();
    dirty = 1;
  }
  if (button_pressed(BTN_SEQ)) { P.seed = ++seed_counter * 2654435761u; regen(); show_popup("SEED", 0); dirty = 1; }
  if (button_pressed(BTN_REC)) { P.seed = random32() | 1; regen(); show_popup("SEED", 0); dirty = 1; }
  if (button_pressed(BTN_SAVE)) { save_settings(); settings_pending = 0; show_popup("SAVED", 0); dirty = 1; }
  int32_t e;
  if (button_pressed(BTN_EDIT)) {
    static const uint8_t ORDER[6] = { 0, 2, 5, 1, 3, 4 }; /* MAIN DRUM STEP GEN SYNTH SYS: performance first, drum pages together */
    int oi = 0; for (int i = 0; i < 6; i++) if (ORDER[i] == page) oi = i;
    page = ORDER[(oi + 1) % 6];
    show_popup(page == 1 ? "GEN PARAMS" : page == 2 ? "DRUM" : page == 3 ? "SYNTH" : page == 4 ? "SYS" : page == 5 ? "STEP" : "MAIN", 0); dirty = 1;
  }
  if (button_pressed(BTN_HOME)) { if (page == 0) about = 1; else page = 0; dirty = 1; }
  { int ou = button_pressed(BTN_OCT_UP), od = button_pressed(BTN_OCT_DOWN);
    if (ou || od) {
    int d = ou ? 1 : -1;
    int lo = clampi(P.oct_lo + d, 1, 5); P.oct_lo = (uint8_t)lo; P.oct_hi = (uint8_t)(lo + 1); regen(); show_popup("SHIFT", 0); dirty = 1;
    } }
  if (page == 2 && button_pressed(BTN_ENV)) { drum_bank_toggle(); dirty = 1; }
  if ((page == 0 || page == 2 || page == 5) && (e = encoder(ENC_ALGORITHM)) != 0) { char sb[8]; DCT.swing = (uint8_t)clampi((int)DCT.swing + (int)e * 4, 0, 255); { int n = 0; format_int(sb, (DCT.swing * 100) / 255); while (sb[n]) n++; sb[n] = '%'; sb[n + 1] = 0; } show_popup("SWING", sb); dirty = 1; }
  if (page == 3 && button_pressed(BTN_ENV)) { synth_bank_toggle(); dirty = 1; }
  if (page == 3 && (e = encoder(ENC_ALGORITHM)) != 0) { SYN.wave = (uint8_t)((SYN.wave + (e > 0 ? 1 : 3)) & 3); show_popup("WAVE", WAVE_NAMES[SYN.wave & 3]); dirty = 1; }
  if (page == 2 && button_pressed(BTN_SEL)) { DM.mode[0] = (uint8_t)((DM.mode[0] + 1) % 3); compute_drum_hits(); show_popup("A", PART_NAMES[DM.mode[0]]); dirty = 1; }
  if (button_pressed(BTN_ARP)) {
    if (page == 5) { DM.mode[1] = (uint8_t)((DM.mode[1] + 1) % 4); compute_drum_hits(); show_popup("B", PART_NAMES[DM.mode[1]]); }
    else { page = 5; show_popup("STEP", xox_ch ? "SNARE" : "KICK"); }
    dirty = 1;
  }
  if (page == 5 && button_pressed(BTN_SEL)) { xox_ch = (uint8_t)(xox_ch ^ 1); show_popup("XOX", xox_ch ? "SNARE" : "KICK"); dirty = 1; }
  if (page == 1 && button_pressed(BTN_SEL)) { P.gen = (uint8_t)((P.gen + 1) & 3); regen(); show_popup(GEN_NAMES[P.gen & 3], 0); dirty = 1; }
  if (page == 1 && (e = encoder(ENC_ALGORITHM)) != 0) { int lo = clampi(P.oct_lo + (e > 0 ? 1 : -1), 1, 5); P.oct_lo = (uint8_t)lo; P.oct_hi = (uint8_t)(lo + 1); regen(); show_popup("WIDTH", 0); dirty = 1; }
  if ((e = encoder(ENC_SELECT)) != 0) { P.gen = (uint8_t)((P.gen + (e > 0 ? 1 : 3)) & 3); regen(); show_popup(GEN_NAMES[P.gen & 3], 0); dirty = 1; }
  if ((e = encoder(ENC_PRESETS)) != 0) { P.scale = (uint8_t)((P.scale + (e > 0 ? 1 : MG_SCALE_COUNT - 1)) % MG_SCALE_COUNT); regen(); show_popup(SCALE_NAMES[P.scale % MG_SCALE_COUNT], 0); dirty = 1; }
  if (page == 0) {
    if ((e = encoder(ENC_KNOB1)) != 0) { int d = (int)P.density_q16 + (int)e * 2048; P.density_q16 = (uint16_t)(d < 0 ? 0 : d > 65535 ? 65535 : d); regen(); dirty = 1; }
    if ((e = encoder(ENC_KNOB2)) != 0) { int v = (int)DM.x + (int)e * 4; DM.x = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); compute_drum_hits(); dirty = 1; }
    if ((e = encoder(ENC_KNOB3)) != 0) { int v = (int)DM.y + (int)e * 4; DM.y = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); compute_drum_hits(); dirty = 1; }
    if ((e = encoder(ENC_KNOB4)) != 0) { int v = (int)bpm + (int)e; bpm = (uint32_t)(v < 40 ? 40 : v > 240 ? 240 : v); clock_tempo(bpm * 100); dirty = 1; }
  } else {
    static const int KN[4] = { ENC_KNOB1, ENC_KNOB2, ENC_KNOB3, ENC_KNOB4 };
    for (int k = 0; k < 4; k++) if ((e = encoder(KN[k])) != 0) { if (page == 1) gen_adjust(k, (int)e); else if (page == 2) drum_adjust(k, (int)e); else if (page == 3) synth_adjust(k, (int)e); else if (page == 5) step_adjust(k, (int)e); else sys_adjust(k, (int)e); dirty = 1; }
  }
  if (page == 5) { /* STEP page: mutes + the white keys edit steps — live while playing too */
    for (int k = 0; k < KEY_COUNT; k++) if (key_pressed(k)) {
      if (try_mute_key(k)) { dirty = 1; continue; }
      for (int i = 0; i < 16; i++) if (WHITE_KEYS[i] == k) {
        uint16_t m = (uint16_t)(1u << i);
        if (!(xox[xox_ch] & m)) xox[xox_ch] = (uint16_t)(xox[xox_ch] | m);
        else if (!(xox_acc[xox_ch] & m)) xox_acc[xox_ch] = (uint16_t)(xox_acc[xox_ch] | m);
        else { xox[xox_ch] = (uint16_t)(xox[xox_ch] & (uint16_t)~m); xox_acc[xox_ch] = (uint16_t)(xox_acc[xox_ch] & (uint16_t)~m); }
        led_key(k, (xox[xox_ch] & m) ? 1 : 0);
        compute_drum_hits(); dirty = 1;
      }
    }
  } else if (!playing) { /* keys play manually; bottom octave also sets the root */
  { uint8_t st, a, b;
    while (midi_read(&st, &a, &b)) {
      if (!notes_in) continue;
      if ((st & 0xF0) == 0x90 && b > 0) { midi_send(st, a, b); if (!playing) { P.key = a % 12; regen(); dirty = 1; } }
      else if ((st & 0xF0) == 0x80 || ((st & 0xF0) == 0x90 && b == 0)) midi_send(st, a, b);
    } }
    for (int k = 0; k < KEY_COUNT; k++) if (key_pressed(k)) {
      if (try_mute_key(k)) { dirty = 1; continue; }
      midi_note_on(MELO_CH, (uint8_t)(KEY_FIRST_NOTE + k), 100);
      if (k < 12) { P.key = (uint8_t)k; regen(); dirty = 1; }
    }
    for (int k = 0; k < KEY_COUNT; k++) if (key_released(k) && mute_part_of_key(k) < 0) midi_note_off(MELO_CH, (uint8_t)(KEY_FIRST_NOTE + k));
  } else { /* playing, other pages: mutes stay live, and the keys play along (MIDI out, as when stopped) */
    for (int k = 0; k < KEY_COUNT; k++) if (key_pressed(k)) {
      if (try_mute_key(k)) { dirty = 1; continue; }
      midi_note_on(MELO_CH, (uint8_t)(KEY_FIRST_NOTE + k), 100);
    }
    for (int k = 0; k < KEY_COUNT; k++) if (key_released(k) && mute_part_of_key(k) < 0) midi_note_off(MELO_CH, (uint8_t)(KEY_FIRST_NOTE + k));
  }
  { static int bl_play = -1, bl_arp = -1; /* button LEDs as state: PLAY lit while playing, ARP lit on the STEP page */
    if (bl_play != (int)playing) { led_button(BTN_PLAY, playing); bl_play = playing; }
    int a5 = page == 5; if (bl_arp != a5) { led_button(BTN_ARP, a5); bl_arp = a5; } }
  { static int led_page = -1, led_ch = -1; /* white-key LEDs mirror the STEP pattern on its page */
    if (led_page != page || (page == 5 && led_ch != (int)xox_ch)) {
      for (int i = 0; i < 16; i++) led_key(WHITE_KEYS[i], page == 5 && ((xox[xox_ch] >> i) & 1));
      led_page = page; led_ch = xox_ch;
    } }
  if (!dirty_at_entry && dirty) { last_change = millis(); settings_pending = 1; } /* any panel input marks settings changed */
  if (settings_pending && (int32_t)(millis() - last_change) > 2000) { save_settings(); settings_pending = 0; }
  static uint32_t last_draw; static uint32_t last_step = 99;
  if (dirty || tick32 / 2 != last_step || millis() - last_draw > 250) { draw(); last_draw = millis(); last_step = tick32 / 2; }
}
