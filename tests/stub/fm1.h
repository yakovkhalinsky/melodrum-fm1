/* Minimal stub of foma's platform/fm1.h — ONLY what main.c uses, for host
 * compile/smoke tests. The real header comes with a foma checkout. */
#ifndef FM1_H
#define FM1_H
#include <stdint.h>
void setup(void); void loop(void); void audio(int32_t *out, uint32_t frames);
#define SAMPLE_RATE 44100u
uint32_t millis(void);
#define KEY_COUNT 27
#define KEY_FIRST_NOTE 53
int key_held(int k); int key_pressed(int k); int key_released(int k);
enum { BTN_OCT_DOWN, BTN_OCT_UP, BTN_FX, BTN_SEL, BTN_ENV, BTN_LFO, BTN_EDIT, BTN_GLO,
       BTN_HOME, BTN_SAVE, BTN_ARP, BTN_SEQ, BTN_PLAY, BTN_REC, BTN_COUNT };
int button_held(int b); int button_pressed(int b); int button_released(int b);
enum { ENC_SELECT, ENC_ALGORITHM, ENC_KNOB1, ENC_KNOB2, ENC_KNOB3, ENC_KNOB4, ENC_PRESETS, ENC_COUNT };
int32_t encoder(int e); uint32_t master_knob(void);
void led_key(int k, int on); void led_backlight(int level); void led_button(int b, int on);
#define SCREEN_W 240
#define SCREEN_H 240
#define BLACK 0x0000u
#define WHITE 0xFFFFu
enum { FONT_SMALL, FONT_BIG };
void clear(uint16_t color); void pixel(int x, int y, uint16_t color);
void rect(int x, int y, int w, int h, uint16_t color);
int text(int x, int y, const char *s, uint16_t color, int font);
int text_width(const char *s, int font); int text_height(int font);
#ifndef APP_VER
#define APP_VER "test"
#endif
#ifndef FELUCCA_ID
#define FELUCCA_ID "FM-1_00000"
#endif
enum { MIDI_USB = 1, MIDI_TRS = 2, MIDI_BLE = 4, MIDI_ANY = 7 };
int midi_read(uint8_t *status, uint8_t *d1, uint8_t *d2);
enum { CLOCK_TICK = 1, CLOCK_START, CLOCK_CONTINUE, CLOCK_STOP };
typedef struct { uint16_t at; uint8_t what; } clock_event_t;
void clock_follow(int from); void clock_send(int on); void clock_tempo(uint32_t bpm100);
void clock_start(void); void clock_continue(void); void clock_stop(void);
int clock_events(const clock_event_t **ev); uint32_t clock_bpm(void);
#define BT_MIDI 2
int bt_enable(int features); /* BLE MIDI: 0 off, BT_MIDI on */
void midi_send(uint8_t status, uint8_t d1, uint8_t d2);
#define SETTINGS_MAX 12276u
int settings_load(void *p, uint32_t n); int settings_save(const void *p, uint32_t n);
int32_t sine(uint32_t phase); uint32_t note_inc(int note); uint32_t random32(void);
void format_int(char *buf, int32_t v); void print(const char *s);
#endif
