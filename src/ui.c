/* ui.c — Melodrum screen: palette, pages, piano roll, splash, ABOUT.
 * State lives in main.c (declared in ui.h); this file only draws and
 * describes/edits parameters for the pages. */
#include "fm1.h"
#include "melogen.h"
#include "drummap.h"
#include "ui.h"

/* ---- panel + screen (loop) ---- */
const char *GEN_NAMES[4] = { "RANDOM", "MARKOV", "EUCLID", "CONTOUR" };
const char *SCALE_NAMES[MG_SCALE_COUNT] = { "MAJOR", "MINOR", "DORIAN", "PHRYG", "LYDIAN", "MIXOLYD",
                                                   "PENT+", "PENT-", "BLUES", "CHROM", "WHOLE", "HARM" };
#define ACCENT ((uint16_t)0x07E0u) /* PLAY green: transport/playhead ONLY (design brief rule 1) */
#define DIM    ((uint16_t)0x4208u)
#define SHADE  ((uint16_t)0x2104u)
#define MID    ((uint16_t)0x8410u) /* inactive drum dots, secondary elements */
#define SOFT   ((uint16_t)0xE75Du) /* body text (ABOUT) */
#define MELO   ((uint16_t)0xFD80u) /* amber: GEN page accent */
#define DRUMC  ((uint16_t)0x065Fu) /* cyan: DRUM page accent */
#define GENC   ((uint16_t)0xB41Fu) /* violet: SYS page accent */
int dirty = 1;
static char popup[28]; static uint32_t popup_until;
void show_popup(const char *a, const char *b) {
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
int page; /* 0 MAIN, 1 GEN, 2 DRUM, 3 SYNTH, 4 SYS */
static const char *SRC_NAMES[3] = { "AUTO", "MOTIF", "PATTERN" };
static const char *PITCH_NAMES[3] = { "WALK", "CYCLE", "RAND" };
static const char *DIR_NAMES[5] = { "UP", "DOWN", "UP-DN", "DN-UP", "RAND" };
const char *PART_NAMES[4] = { "KICK", "SNARE", "HAT", "ACCENT" };
static const char *SET_NAMES[2] = { "GRIDS2", "CLASSIC" };
static void numval(char *buf, int v) { format_int(buf, v); }
/* GEN page: 4 knob params whose meaning follows the generator */
static void gen_info(int i, char *label, char *val, int *frac) {
  switch (P.gen) {
    case MG_GEN_RANDOM:
      if (i == 0) { label[0] = 0; numval(val, (P.density_q16 * 100) / 65536); *frac = (P.density_q16 * 100) / 65536; const char *l = "DENSITY"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; }
      else if (i == 1) { const char *l = "GATE"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, (P.gate64 * 100) / 64); *frac = (P.gate64 * 100) / 120; }
      else if (i == 2) { const char *l = "VEL"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, P.velocity); *frac = P.velocity * 100 / 127; }
      else { const char *l = "WIDTH"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; val[0] = (char)('0' + P.oct_lo); val[1] = '-'; val[2] = (char)('0' + P.oct_hi); val[3] = 0; *frac = P.oct_lo * 20; }
      break;
    case MG_GEN_MARKOV:
      if (i == 0) { const char *l = "DENSITY"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, (P.density_q16 * 100) / 65536); *frac = (P.density_q16 * 100) / 65536; }
      else if (i == 1) { const char *l = "GATE"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, (P.gate64 * 100) / 64); *frac = (P.gate64 * 100) / 120; }
      else if (i == 2) { const char *l = "SOURCE"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; const char *v = SRC_NAMES[P.source % 3]; int j = 0; while (v[j]) val[j] = v[j], j++; val[j] = 0; *frac = (P.source % 3) * 50; }
      else { const char *l = "ORDER"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, P.order); *frac = P.order * 33; }
      break;
    case MG_GEN_EUCLIDEAN:
      if (i == 0) { const char *l = "PULSES"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, P.pulses); *frac = P.steps ? P.pulses * 100 / P.steps : 0; }
      else if (i == 1) { const char *l = "STEPS"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, P.steps); *frac = P.steps * 100 / 32; }
      else if (i == 2) { const char *l = "ROTATE"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, P.rotation); *frac = P.steps ? P.rotation * 100 / P.steps : 0; }
      else { const char *l = "PITCH"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; const char *v = PITCH_NAMES[P.pitch_mode % 3]; int j = 0; while (v[j]) val[j] = v[j], j++; val[j] = 0; *frac = (P.pitch_mode % 3) * 50; }
      break;
    default: /* CONTOUR */
      if (i == 0) { const char *l = "DENSITY"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, (P.density_q16 * 100) / 65536); *frac = (P.density_q16 * 100) / 65536; }
      else if (i == 1) { const char *l = "GATE"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, (P.gate64 * 100) / 64); *frac = (P.gate64 * 100) / 120; }
      else if (i == 2) { const char *l = "DIRECT"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; const char *v = DIR_NAMES[P.direction % 5]; int j = 0; while (v[j]) val[j] = v[j], j++; val[j] = 0; *frac = (P.direction % 5) * 25; }
      else { const char *l = "OCTAVES"; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; numval(val, P.octaves); *frac = P.octaves * 33; }
      break;
  }
}
void gen_adjust(int i, int e) {
  int sg = e > 0 ? 1 : -1;
  switch (P.gen) {
    case MG_GEN_RANDOM:
      if (i == 0) P.density_q16 = (uint16_t)clampi((int)P.density_q16 + e * 2048, 0, 65535);
      else if (i == 1) P.gate64 = (uint16_t)clampi((int)P.gate64 + sg * 4, 8, 120);
      else if (i == 2) P.velocity = (uint8_t)clampi((int)P.velocity + sg * 4, 40, 127);
      else { int lo = clampi(P.oct_lo + sg, 1, 5); P.oct_lo = (uint8_t)lo; P.oct_hi = (uint8_t)(lo + 1); }
      break;
    case MG_GEN_MARKOV: /* MANY LONG FLAVOUR WIDE: density gate source order */
      if (i == 0) P.density_q16 = (uint16_t)clampi((int)P.density_q16 + e * 2048, 0, 65535);
      else if (i == 1) P.gate64 = (uint16_t)clampi((int)P.gate64 + sg * 4, 8, 120);
      else if (i == 2) P.source = (uint8_t)((P.source + (sg > 0 ? 1 : 2)) % 3);
      else P.order = (uint8_t)clampi(P.order + sg, 1, 3);
      break;
    case MG_GEN_EUCLIDEAN:
      if (i == 0) P.pulses = (uint8_t)clampi(P.pulses + sg, 1, P.steps);
      else if (i == 1) { P.steps = (uint8_t)clampi(P.steps + sg, 2, 32); if (P.pulses > P.steps) P.pulses = P.steps; if (P.rotation >= P.steps) P.rotation = (uint8_t)(P.steps - 1); }
      else if (i == 2) P.rotation = (uint8_t)((P.rotation + (sg > 0 ? 1 : P.steps - 1)) % P.steps);
      else P.pitch_mode = (uint8_t)((P.pitch_mode + (sg > 0 ? 1 : 2)) % 3);
      break;
    default: /* CONTOUR — MANY LONG FLAVOUR WIDE: density gate direction octaves */
      if (i == 0) P.density_q16 = (uint16_t)clampi((int)P.density_q16 + e * 2048, 0, 65535);
      else if (i == 1) P.gate64 = (uint16_t)clampi((int)P.gate64 + sg * 4, 8, 120);
      else if (i == 2) P.direction = (uint8_t)((P.direction + (sg > 0 ? 1 : 4)) % 5);
      else P.octaves = (uint8_t)clampi(P.octaves + sg, 1, 3);
      break;
  }
  regen();
}
/* DRUM page: fills, chaos, pattern set (parts are on SEL / ARP) */
/* DRUM page banks (ENV cycles): 0 MAP (engine), 1 MIX (levels/accents),
 * 2 SOUND (preview-voice shaping). Swing lives on the ALGORITHM encoder. */
static int drum_bank;
void drum_bank_toggle(void) { drum_bank = (drum_bank + 1) % 3; show_popup("DRUM", drum_bank == 1 ? "MIX" : drum_bank == 2 ? "SOUND" : "MAP"); }
static void drum_info(int i, char *label, char *val, int *frac) {
  const char *l; int v = 0, fr = 0;
  if (drum_bank == 0) {
    l = i == 0 ? "FILL A" : i == 1 ? "FILL B" : i == 2 ? "CHAOS" : "SET";
    if (i == 3) { const char *sv = SET_NAMES[DM.pattern_set & 1]; int j = 0; while (sv[j]) val[j] = sv[j], j++; val[j] = 0; *frac = (DM.pattern_set & 1) * 100; int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0; return; }
    v = i == 0 ? DM.fill[0] : i == 1 ? DM.fill[1] : DM.chaos; fr = v * 100 / 255;
  } else if (drum_bank == 1) {
    l = i == 0 ? "KICK LVL" : i == 1 ? "SNARE LVL" : i == 2 ? "HAT LVL" : "ACC VEL";
    if (i == 3) { v = DCT.acc; fr = (v - 60) * 100 / 67; }
    else { v = DCT.lvl[i]; fr = v * 100 / 255; }
  } else {
    l = i == 0 ? "KICK TUNE" : i == 1 ? "KICK DEC" : i == 2 ? "SNARE DEC" : "HAT DEC";
    v = i == 0 ? DCT.tune : i == 1 ? DCT.kdec : i == 2 ? DCT.sdec : DCT.hdec;
    fr = i == 0 ? (v - 30) * 100 / 30 : v * 100 / 255;
  }
  int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0;
  numval(val, v); *frac = fr;
}
void drum_adjust(int i, int e) {
  int sg = e > 0 ? 1 : -1;
  if (drum_bank == 0) {
    if (i == 0) DM.fill[0] = (uint8_t)clampi(DM.fill[0] + e * 4, 0, 255);
    else if (i == 1) DM.fill[1] = (uint8_t)clampi(DM.fill[1] + e * 4, 0, 255);
    else if (i == 2) DM.chaos = (uint8_t)clampi(DM.chaos + e * 4, 0, 255);
    else DM.pattern_set = (uint8_t)((DM.pattern_set + 1) & 1), (void)sg;
    compute_drum_hits();
  } else if (drum_bank == 1) {
    if (i == 3) DCT.acc = (uint8_t)clampi(DCT.acc + e * 2, 60, 127);
    else DCT.lvl[i] = (uint8_t)clampi(DCT.lvl[i] + e * 4, 0, 255);
  } else {
    if (i == 0) DCT.tune = (uint8_t)clampi(DCT.tune + sg, 30, 60);
    else if (i == 1) DCT.kdec = (uint8_t)clampi(DCT.kdec + e * 4, 0, 255);
    else if (i == 2) DCT.sdec = (uint8_t)clampi(DCT.sdec + e * 4, 0, 255);
    else DCT.hdec = (uint8_t)clampi(DCT.hdec + e * 4, 0, 255);
  }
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
void sys_adjust(int i, int e) {
  /* direction-aware: clockwise = EXT / ON, anticlockwise = INT / OFF, so a
   * brush past a knob no longer flips a setting by accident */
  if (i == 0) { int v = e > 0; if (v != clock_ext) { clock_ext = v; apply_clock(); show_popup("CLOCK", clock_ext ? "EXT" : "INT"); } }
  else if (i == 1) { int beats = (int)(P.length64 / 64); beats = beats >= 16 ? 4 : beats * 2; P.length64 = (uint16_t)(beats * 64); if (tick32 >= pattern_ticks()) tick32 = 0; regen(); }
  else if (i == 2) { int v = e > 0; if (v != sync_out) { sync_out = v; clock_send(sync_out); } }
  else { int v = e > 0; if (v != notes_in) notes_in = v; }
}
/* SYNTH page: two knob banks — FILTER (cutoff/reso/filter-env) and
 * AMP ENV (ADSR) — ENV button switches; wave is on the ALGORITHM encoder */
const char *WAVE_NAMES[4] = { "SINE", "TRI", "SAW", "SQUARE" };
static int synth_bank; /* 0 filter, 1 amp env */
void synth_bank_toggle(void) { synth_bank = !synth_bank; show_popup("SYNTH", synth_bank ? "AMP ENV" : "FILTER"); }
static void synth_info(int i, char *label, char *val, int *frac) {
  const char *l; uint8_t v;
  if (!synth_bank) { l = i == 0 ? "CUTOFF" : i == 1 ? "RESO" : i == 2 ? "FILT ENV" : "ENV DECAY"; v = i == 0 ? SYN.cutoff : i == 1 ? SYN.reso : i == 2 ? SYN.fenv : SYN.fdec; }
  else { l = i == 0 ? "ATTACK" : i == 1 ? "DECAY" : i == 2 ? "SUSTAIN" : "RELEASE"; v = i == 0 ? SYN.atk : i == 1 ? SYN.dec : i == 2 ? SYN.sus : SYN.rel; }
  int k = 0; while (l[k]) label[k] = l[k], k++; label[k] = 0;
  numval(val, v); *frac = v * 100 / 255;
}
void synth_adjust(int i, int e) {
  uint8_t *f;
  if (!synth_bank) f = i == 0 ? &SYN.cutoff : i == 1 ? &SYN.reso : i == 2 ? &SYN.fenv : &SYN.fdec;
  else f = i == 0 ? &SYN.atk : i == 1 ? &SYN.dec : i == 2 ? &SYN.sus : &SYN.rel;
  *f = (uint8_t)clampi((int)*f + e * 4, 0, 255);
}
/* STEP page (ARP opens it): two XOX channels edited with the white keys.
 * Knobs mirror the DRUM MIX bank (levels + accent velocity). */
void step_adjust(int i, int e) {
  char val[16];
  if (i == 3) { DCT.acc = (uint8_t)clampi(DCT.acc + e * 2, 60, 127); numval(val, DCT.acc); show_popup("ACC VEL", val); }
  else { DCT.lvl[i] = (uint8_t)clampi(DCT.lvl[i] + e * 4, 0, 255); numval(val, DCT.lvl[i]); show_popup(i == 0 ? "KICK LVL" : i == 1 ? "SNARE LVL" : "HAT LVL", val); }
}
static void draw_step_grid(void) {
  int cur = (int)((tick32 / 2) & 15);
  for (int ch = 0; ch < 2; ch++) {
    int y = ch == 0 ? 66 : 122;
    text(8, y - 14, ch == 0 ? "KICK" : "SNARE", ch == xox_ch ? WHITE : DIM, FONT_SMALL);
    if (!xox[ch]) text(64, y - 14, "(DRUMMAP - ADD A STEP)", DIM, FONT_SMALL);
    for (int st = 0; st < 16; st++) {
      int x = 8 + st * 13 + (st / 4) * 3;
      int on = (int)((xox[ch] >> st) & 1), acc = (int)((xox_acc[ch] >> st) & 1);
      int beat = (st % 4) == 0; /* steps 1, 5, 9, 13: brighter frame + a marker above, so the beats are easy to find */
      if (beat) rect(x + 3, y - 6, 5, 3, ch == xox_ch ? WHITE : MID);
      if (on) rect(x, y, 11, 32, acc ? MELO : ch == xox_ch ? WHITE : MID);
      else { uint16_t oc = beat ? MID : SHADE; rect(x, y, 11, 2, oc); rect(x, y + 30, 11, 2, oc); rect(x, y, 2, 32, oc); rect(x + 9, y, 2, 32, oc); }
      if (st == cur && playing) { rect(x - 1, y - 3, 13, 2, ACCENT); rect(x - 1, y + 33, 13, 2, ACCENT); }
    }
  }
}
static void draw_param_page(int kind) {
  for (int i = 0; i < 4; i++) {
    char label[12], val[16]; int frac = 0;
    if (kind == 1) drum_info(i, label, val, &frac); else if (kind == 2) sys_info(i, label, val, &frac); else if (kind == 3) synth_info(i, label, val, &frac); else gen_info(i, label, val, &frac);
    int x = 8 + (i & 1) * 114, y = 52 + (i >> 1) * 66;
    uint16_t acc = kind == 1 ? DRUMC : kind == 2 ? GENC : MELO; /* SYNTH (3) shares MELO amber: it is the melody voice */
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
    if (drum_mute[part]) { if (drum_hits[s2] & (1u << part)) rect(ROLL_X + s2 * 6 + 1, 188 + part * 10, 4, 4, SHADE); }
    else if (drum_hits[s2] & (1u << part)) rect(ROLL_X + s2 * 6 + 1, 188 + part * 10, 4, 4, s2 == cur ? ACCENT : WHITE);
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
int about;
void draw_splash(void) {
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
  text(8, 137, "ARP:STEP SEL:PICK ENV:BANK", SOFT, FONT_SMALL);
  text(8, 154, "F#3 G#3 A#3 = DRUM MUTES", SOFT, FONT_SMALL);
  text(8, 171, "MELOGEN + DRUMMAP", DIM, FONT_SMALL);
  text(8, 188, "BY YAKOV KHALINSKY", DIM, FONT_SMALL);
  text(8, 205, "GPL-3.0 - FOMA PLATFORM", DIM, FONT_SMALL);
  text(8, 222, "GRIDS (C) MUTABLE INSTRUMENTS", DIM, FONT_SMALL);
}
void draw(void) {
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
    rect(8, 35, 6, 6, MELO); text(20, 32, "GEN", WHITE, FONT_SMALL);
    text(64, 32, "SEL:GEN  ALGO:WIDTH", DIM, FONT_SMALL);
    draw_param_page(0);
  } else if (page == 2) {
    rect(8, 35, 6, 6, DRUMC); text(20, 32, "DRUM  A:", WHITE, FONT_SMALL); text(92, 32, PART_NAMES[DM.mode[0] % 3], WHITE, FONT_SMALL);
    text(128, 32, "B:", DIM, FONT_SMALL); text(152, 32, PART_NAMES[DM.mode[1] % 4], WHITE, FONT_SMALL);
    text(204, 32, drum_bank == 1 ? "MIX" : drum_bank == 2 ? "SOUND" : "MAP", DIM, FONT_SMALL);
    text(8, 224, "SEL:A  ARP:B  ENV:BANK  ALGO:SWING", DIM, FONT_SMALL);
    draw_param_page(1);
    draw_lane();
  } else if (page == 3) {
    rect(8, 35, 6, 6, MELO); text(20, 32, "SYNTH", WHITE, FONT_SMALL);
    text(72, 32, synth_bank ? "AMP ENV" : "FILTER", WHITE, FONT_SMALL);
    text(152, 32, WAVE_NAMES[SYN.wave & 3], DIM, FONT_SMALL);
    draw_param_page(3);
    text(8, 196, "ENV BTN: BANK   ALGO KNOB: WAVE", DIM, FONT_SMALL);
    text(8, 216, "MONO PREVIEW VOICE - MIDI IS CH 1", DIM, FONT_SMALL);
  } else if (page == 5) {
    rect(8, 35, 6, 6, DRUMC); text(20, 32, "STEP", WHITE, FONT_SMALL);
    text(72, 32, xox_ch ? "SNARE" : "KICK", DRUMC, FONT_SMALL);
    text(140, 32, "B:", DIM, FONT_SMALL); text(164, 32, PART_NAMES[DM.mode[1] % 4], WHITE, FONT_SMALL);
    draw_step_grid();
    draw_lane();
    text(8, 224, "KEYS:STEP SEL:CH ARP:B ALGO:SWING", DIM, FONT_SMALL);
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

