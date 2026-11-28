/* Smoke test: stub platform + real main.c. Presses PLAY once, runs 3 s of
 * audio, and checks that MIDI note-ons for both channels came out. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fm1.h"
static uint32_t now_ms, rng = 12345;
static int play_done, noteons_ch1, noteons_ch10;
uint32_t millis(void) { return now_ms; }
int key_held(int k) { (void)k; return 0; } int key_pressed(int k) { (void)k; return 0; } int key_released(int k) { (void)k; return 0; }
int button_held(int b) { (void)b; return 0; }
int button_pressed(int b) { if (b == BTN_PLAY && !play_done && now_ms > 2000) { play_done = 1; return 1; } return 0; } /* after the boot splash times out */
int button_released(int b) { (void)b; return 0; }
int32_t encoder(int e) { (void)e; return 0; } uint32_t master_knob(void) { return 512; }
void led_key(int k, int on) { (void)k; (void)on; } void led_backlight(int level) { (void)level; } void led_button(int b, int on) { (void)b; (void)on; }
void clear(uint16_t c) { (void)c; } void pixel(int x, int y, uint16_t c) { (void)x; (void)y; (void)c; }
void rect(int x, int y, int w, int h, uint16_t c) { (void)x; (void)y; (void)w; (void)h; (void)c; }
int text(int x, int y, const char *s, uint16_t c, int f) { (void)y; (void)s; (void)c; (void)f; return x; }
int text_width(const char *s, int f) { int n = 0; while (s[n]) n++; return n * (f == FONT_BIG ? 16 : 8); }
int text_height(int f) { return f == FONT_BIG ? 32 : 16; }
int midi_read(uint8_t *s, uint8_t *a, uint8_t *b) { (void)s; (void)a; (void)b; return 0; }
void midi_send(uint8_t status, uint8_t d1, uint8_t d2) {
  (void)d1; (void)d2;
  if ((status & 0xf0) == 0x90 && d2 > 0) { if ((status & 0xf) == 0) noteons_ch1++; if ((status & 0xf) == 9) noteons_ch10++; }
}
static clock_event_t evbuf[40]; static int ck_running, ck_pstart, ck_pstop; static uint32_t ck_acc;
void clock_follow(int f) { (void)f; } void clock_send(int o) { (void)o; } void clock_tempo(uint32_t b) { (void)b; }
void clock_start(void) { ck_pstart = 1; } void clock_continue(void) { } void clock_stop(void) { ck_pstop = 1; }
uint32_t clock_bpm(void) { return 12000; }
int bt_enable(int f) { (void)f; return 0; }
int clock_events(const clock_event_t **ev) {
  int n = 0;
  if (ck_pstart) { evbuf[n].at = 0; evbuf[n].what = CLOCK_START; n++; ck_pstart = 0; ck_running = 1; ck_acc = 0; }
  if (ck_pstop) { evbuf[n].at = 0; evbuf[n].what = CLOCK_STOP; n++; ck_pstop = 0; ck_running = 0; }
  if (ck_running) { ck_acc += 256 * 100; while (ck_acc >= 91875 && n < 40) { evbuf[n].at = 0; evbuf[n].what = CLOCK_TICK; n++; ck_acc -= 91875; } }
  *ev = evbuf; return n;
}
int settings_load(void *p, uint32_t n) { (void)p; (void)n; return -1; }
int settings_save(const void *p, uint32_t n) { (void)p; (void)n; return 0; }
int32_t sine(uint32_t phase) { return (int32_t)((phase >> 16) & 0x7fff) - 16384; }
uint32_t note_inc(int note) { return (uint32_t)(440 * (1 << ((note - 69) / 12 + 1))); }
uint32_t random32(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
void format_int(char *buf, int32_t v) { sprintf(buf, "%d", (int)v); }
void print(const char *s) { puts(s); }
int main(void) {
  setup();
  loop(); /* presses PLAY */
  static int32_t buf[256 * 2];
  int32_t peak = 0;
  for (int block = 0; block < 520; block++) { memset(buf, 0, sizeof buf); audio(buf, 256); now_ms += 6; if ((block & 31) == 0) loop(); for (int i = 0; i < 512; i++) { int32_t a = buf[i] < 0 ? -buf[i] : buf[i]; if (a > peak) peak = a; } }
  printf("smoke: melody note-ons=%d drum note-ons=%d audio peak=%d\n", noteons_ch1, noteons_ch10, (int)peak);
  if (noteons_ch1 > 0 && noteons_ch10 > 0 && peak > 1000) { printf("SMOKE PASS\n"); return 0; }
  printf("SMOKE FAIL\n"); return 1;
}
