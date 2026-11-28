#include "drummap.h"
#include "drummap_data.h"

static int con(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
typedef struct { const uint8_t *data; const uint16_t *offsets; const uint8_t *map; } dm_set_t;
static const dm_set_t SETS[2] = {
  { DM_GRIDS2_DATA, DM_GRIDS2_OFFSETS, DM_GRIDS2_MAP },
  { DM_CLASSIC_DATA, DM_CLASSIC_OFFSETS, DM_CLASSIC_MAP },
};

void dm_init(dm_t *d) {
  d->mode[0] = DM_PART_KICK; d->mode[1] = DM_PART_SNARE;
  d->fill[0] = d->fill[1] = 128; d->x = d->y = d->chaos = 0;
  d->cv_mode = DM_CV_FILL; d->cv[0] = d->cv[1] = 0;
  d->pattern_set = DM_SET_GRIDS2; d->step = 0;
  d->randomness[0] = d->randomness[1] = d->randomness[2] = 0; d->rng = 0x2F6E2B1Du;
}

uint8_t dm_read_map(const dm_t *d, uint8_t step, uint8_t part, uint8_t x, uint8_t y) {
  const dm_set_t *s = &SETS[d->pattern_set > 1 ? 0 : d->pattern_set];
  int i = x >> 6, j = y >> 6, offset = part * 32 + step;
  uint8_t a = s->data[s->offsets[s->map[i * 5 + j]] + offset];
  uint8_t b = s->data[s->offsets[s->map[(i + 1) * 5 + j]] + offset];
  uint8_t c = s->data[s->offsets[s->map[i * 5 + (j + 1)]] + offset];
  uint8_t dd = s->data[s->offsets[s->map[(i + 1) * 5 + (j + 1)]] + offset];
  uint8_t quadX = (uint8_t)(x << 2), quadY = (uint8_t)(y << 2); /* uint8 truncation, as the original */
  int ab = (b * quadX + a * (255 - quadX)) >> 8;
  int cd = (dd * quadX + c * (255 - quadX)) >> 8;
  return (uint8_t)((cd * quadY + ab * (255 - quadY)) >> 8);
}

static uint32_t next_rand(dm_t *d) { /* xorshift32, only for chaos rolls */
  uint32_t v = d->rng; v ^= v << 13; v ^= v >> 17; v ^= v << 5; d->rng = v; return v;
}

int dm_on_clock(dm_t *d, dm_event_t *ev) {
  /* effective (CV-modulated) values, = refreshModulation() in the JS */
  int fill[2] = { d->fill[0], d->fill[1] }, x = d->x, y = d->y, chaos = d->chaos;
  switch (d->cv_mode) {
    case DM_CV_FILL: fill[0] = con(fill[0] + d->cv[0], 0, 255); fill[1] = con(fill[1] + d->cv[1], 0, 255); break;
    case DM_CV_XY: x = con(x + d->cv[0], 0, 255); y = con(y + d->cv[1], 0, 255); break;
    case DM_CV_FILL_CHAOS: fill[0] = con(fill[0] + d->cv[0], 0, 255); chaos = con(chaos + d->cv[1], 0, 255); break;
  }
  if (d->step == 0)
    for (int i = 0; i < 3; i++) { int hb = chaos >> 2; d->randomness[i] = hb > 0 ? (uint8_t)(next_rand(d) % (uint32_t)hb) : 0; }
  int n = 0;
  for (int ch = 0; ch < 2; ch++) {
    int accent_mode = (ch == 1 && d->mode[ch] == DM_PART_ACCENT);
    uint8_t part = accent_mode ? d->mode[0] : d->mode[ch];
    int level = con(dm_read_map(d, d->step, part, (uint8_t)x, (uint8_t)y) + d->randomness[part], 0, 255);
    int threshold = (~(accent_mode ? fill[0] : fill[ch])) & 0xff;
    if (level > threshold) {
      if (d->mode[ch] < 3) { ev[n].ch = (uint8_t)ch; ev[n].part = part; ev[n].accent = 0; n++; }
      else if (level > 192) { ev[n].ch = (uint8_t)ch; ev[n].part = part; ev[n].accent = 1; n++; }
    }
  }
  if (++d->step > 31) d->step = 0;
  return n;
}

void dm_xox_overlay(uint8_t hits[32], int part, uint16_t steps, uint16_t acc) {
  uint8_t bit = (uint8_t)(1u << part);
  for (int s = 0; s < 32; s++) {
    hits[s] = (uint8_t)(hits[s] & ~bit);
    if ((steps >> (s & 15)) & 1) {
      hits[s] = (uint8_t)(hits[s] | bit);
      hits[s] = (uint8_t)((hits[s] & ~8) | (((acc >> (s & 15)) & 1) << 3));
    }
  }
}
