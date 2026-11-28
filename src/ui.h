/* ui.h — shared state between main.c (panel input, audio, settings)
 * and ui.c (everything drawn, plus the pages' parameter editors). */
#ifndef UI_H
#define UI_H
#include "melogen.h"
#include "drummap.h"

extern mg_params_t P;
extern dm_t DM;
extern mg_note_t pattern[];
extern int pattern_n;
extern uint8_t drum_hits[32];
extern volatile int playing;
extern volatile uint32_t bpm;
extern volatile uint32_t tick32;
extern int clock_ext, sync_out, notes_in, ble_on;
extern int page, about, dirty;
typedef struct { uint8_t cutoff, reso, fenv, fdec, atk, dec, sus, rel, wave; } synth_t;
extern synth_t SYN;
extern const char *WAVE_NAMES[4];
typedef struct { uint8_t lvl[3]; uint8_t acc; uint8_t tune, kdec, sdec, hdec, swing; } drumctl_t;
extern drumctl_t DCT;
extern uint8_t drum_mute[3];
extern uint16_t xox[2], xox_acc[2]; /* XOX step patterns: kick + snare, on/accent masks */
extern uint8_t xox_ch;              /* STEP page: channel being edited (0 kick, 1 snare) */
void step_adjust(int i, int e);
extern const char *GEN_NAMES[4];
extern const char *SCALE_NAMES[];
extern const char *PART_NAMES[4];

uint32_t pattern_ticks(void);
uint32_t cur_bpm(void);
void apply_clock(void);
void regen(void);
void compute_drum_hits(void);
int clampi(int v, int lo, int hi);

void show_popup(const char *a, const char *b);
void draw(void);
void draw_splash(void);
void gen_adjust(int i, int e);
void drum_adjust(int i, int e);
void sys_adjust(int i, int e);
void synth_adjust(int i, int e);
void synth_bank_toggle(void);
void drum_bank_toggle(void);
#endif
