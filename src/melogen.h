/* melogen.h — integer port of apps/melogen (notes.js, scales.js, generators.js).
 * Beats are 1/64-beat units (MG_BEAT = 64). No floats, no malloc. See melogen.c. */
#ifndef MELOGEN_H
#define MELOGEN_H
#include <stdint.h>

#define MG_BEAT 64
#define MG_MAX_NOTES 128
#define MG_MAX_PITCHES 128

typedef struct { uint8_t pitch; uint16_t start64; uint16_t dur64; uint8_t vel; } mg_note_t;

enum { MG_GEN_RANDOM = 0, MG_GEN_MARKOV, MG_GEN_EUCLIDEAN, MG_GEN_CONTOUR };
enum { MG_SCALE_MAJOR = 0, MG_SCALE_MINOR, MG_SCALE_DORIAN, MG_SCALE_PHRYGIAN,
       MG_SCALE_LYDIAN, MG_SCALE_MIXOLYDIAN, MG_SCALE_PENT_MAJOR, MG_SCALE_PENT_MINOR,
       MG_SCALE_BLUES, MG_SCALE_CHROMATIC, MG_SCALE_WHOLE, MG_SCALE_HARMONIC, MG_SCALE_COUNT };
enum { MG_PITCH_WALK = 0, MG_PITCH_CYCLE, MG_PITCH_RANDOM };
enum { MG_DIR_UP = 0, MG_DIR_DOWN, MG_DIR_UPDOWN, MG_DIR_DOWNUP, MG_DIR_RANDOM };
enum { MG_SRC_AUTO = 0, MG_SRC_MOTIFS, MG_SRC_PATTERN };

typedef struct {
  uint8_t gen;          /* MG_GEN_* */
  uint8_t key;          /* root pitch class 0..11 */
  uint8_t scale;        /* MG_SCALE_* */
  uint16_t length64;    /* pattern length in 1/64 beats (default 8 beats = 512) */
  uint16_t density_q16; /* 0..65535 = 0..1 */
  uint8_t oct_lo, oct_hi;
  uint32_t seed;
  uint8_t velocity;
  uint16_t gate64, step64;
  /* euclidean */ uint8_t pulses, steps, rotation, pitch_mode;
  /* markov */    uint8_t order, source;
  /* contour */   uint8_t direction, octaves;
} mg_params_t;

void mg_defaults(mg_params_t *p);
uint32_t mg_mulberry32(uint32_t *state);           /* raw 32-bit output, = JS rng()*2^32 */
int mg_scale_pitches(uint8_t root, uint8_t scale, int lo, int hi, uint8_t *out, int max);
void mg_euclidean_pattern(uint8_t pulses, uint8_t steps, uint8_t rotation, uint8_t *out);
/* Generate into out (max MG_MAX_NOTES); returns note count.
 * current/current_n: pattern notes for the Markov generator (pitches only are read). */
int mg_generate(const mg_params_t *p, const mg_note_t *current, int current_n,
                mg_note_t *out, int max);

#endif
