/* drummap.h — bit-exact C port of apps/drummap/js/engine.js
 * (Phazerville DrumMap.h / Mutable Instruments Grids). All-integer original. */
#ifndef DRUMMAP_H
#define DRUMMAP_H
#include <stdint.h>

enum { DM_PART_KICK = 0, DM_PART_SNARE, DM_PART_HAT, DM_PART_ACCENT };
enum { DM_SET_GRIDS2 = 0, DM_SET_CLASSIC };
enum { DM_CV_FILL = 0, DM_CV_XY, DM_CV_FILL_CHAOS };
/* GM drum notes for parts 0..2, as in the web app */
#define DM_GM_KICK 36
#define DM_GM_SNARE 38
#define DM_GM_HAT 42

typedef struct { uint8_t ch, part, accent; } dm_event_t;

typedef struct {
  uint8_t mode[2];   /* DM_PART_* per channel; channel B may be DM_PART_ACCENT */
  uint8_t fill[2];   /* 0..255 */
  uint8_t x, y, chaos;
  uint8_t cv_mode;   /* DM_CV_* */
  int16_t cv[2];     /* -255..255, stands in for +-6V CV */
  uint8_t pattern_set;
  uint8_t step;      /* 0..31 */
  uint8_t randomness[3];
  uint32_t rng;      /* chaos rolls; seeded, unlike Arduino random() — deterministic on purpose */
} dm_t;

void dm_init(dm_t *d);
/* Advance one step. Fills ev (max 2), returns event count. */
int dm_on_clock(dm_t *d, dm_event_t *ev);
/* Overlay a 16-step XOX pattern onto a precomputed 32-step hits array for
 * one part (bit = 1<<part, bit3 = accent): the pattern loops twice over
 * the cycle and replaces that part's DrumMap hits outright. */
void dm_xox_overlay(uint8_t hits[32], int part, uint16_t steps, uint16_t acc);
uint8_t dm_read_map(const dm_t *d, uint8_t step, uint8_t part, uint8_t x, uint8_t y);

#endif
