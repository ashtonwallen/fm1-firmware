/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WEATHERVANE: ashtonwallen, 2026 */
/* The instrument: an old weather station on a headland, played by the weather. Each station (preset) has a key, a
 * ring of eight curated chords round the compass (neighbours share most of their notes) and its own climate.
 *
 *   VANE       the wind's direction picks the chord: the sector of the compass it blows from. The wind backs ahead
 *              of a front and veers as it passes, so the harmony moves round the ring one smooth step at a time
 *              (backing: the darker chords; veering: the brighter ones). The vane creaks as it swings.
 *   WIRES      nine guy-wires on the mast (three anchors, three heights) hum chord tones in the wind: the ones
 *              across the wind sing, steady wind holds the low and middle ones, gusts reach the top ones. A change of
 *              chord lets the leaving wires fall quiet before they retune; the common tones sound on.
 *   WHIRR      the anemometer's cups spin up with the wind to a soft pitched whirr: its pitch follows the wind's
 *              speed, snapped to the chord, so gusts climb the chord and lulls fall back down it.
 *   BUOY       a radio buoy offshore pings a soft tuned tone, a slow four-note figure on the chord, echoing off the
 *              cliffs.
 *   STATION    the vane's creak, the barometer ticking as the pressure moves, the teleprinter chattering gently now
 *              and then (a soft bell, tuned, at the end of each message).
 *   WEATHER    wind, the sea on the rocks below, rain in the fronts: the ambience, with its own level.
 *   DAY        calm, a front coming (the wind backs and rises, the glass falls, rain), a gale (or just a fresh
 *              wind, as the day's fronts go), the front passing (a veer), clearing, settling. Over and over, each
 *              day its own.
 *   KEYS       a wire hums the chord tone nearest the key's note, for as long as it is held.
 *
 * Threads: en_render() runs in the audio interrupt, and runs the world too. Everything else posts commands, which
 * the render drains at the start of a block. Float only, no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 12

/* parameters: ranges in en_param_info(). The first ten are a station's own (each keeps them as left); Touch (the
 * keys' level) and the mix are the player's */
enum {
    P_WIND, P_GUSTS, P_FRONTS, P_DAY,                 /* the weather page */
    P_TONE, P_BREATH, P_WHIRR, P_ROOM,                /* the sound page */
    P_WIDTH, P_PINGS,                                 /* the setup page */
    P_TOUCH,                                          /* the keys' level (global) */
    P_MWIRES, P_MBUOY, P_MSTATION, P_MWEATHER,        /* the mix page (global): 80 is the designed level, 0 off */
    P_NPARAMS
};
#define P_NSTYLE P_TOUCH                       /* the ones a station keeps */
#define EN_MIX0 80                             /* a mix level of 0 dB */
typedef struct {
    const char *name;
    int16_t lo, hi, def;
} en_param_t;
const en_param_t *en_param_info(int i);
void en_param_text(int i, int v, char *buf);   /* the value as the screen shows it (12 bytes) */
float en_mix_gain(int v);                      /* a mix level as a gain: 0 off, EN_MIX0 1, 100 about +6 dB */
float en_day_minutes(int v);                   /* Day: a whole day's length in minutes */

extern const char *const EN_NOTE_NAME[12];

/* ---- the world (saved: where the day is, the wind's way, today's weather) */
#define EN_NW 9                                /* guy-wires: anchors 0..2 at three heights (low, middle, top) */
#define EN_WORLD_MAGIC 0x314E5657u             /* "WVN1" */
typedef struct {
    uint32_t magic;                            /* EN_WORLD_MAGIC: a world; anything else: a fresh one */
    uint32_t minutes;                          /* the station's own time */
    uint32_t rng;
    uint16_t dp;                               /* where the day is: 0..65535 */
    uint16_t days;                             /* days so far */
    int16_t prev;                              /* today's prevailing wind (degrees it blows from) */
    int16_t dir;                               /* the vane now */
    uint8_t style;
    uint8_t gale;                              /* today's strength, 0..100 */
    uint8_t back, veer;                        /* how far today's front backs and veers the wind (degrees / 2) */
    uint8_t hold;                              /* the weather held (REC) */
    uint8_t sector;                            /* the chord's sector (0 N .. 7 NW) */
    uint8_t rsv[2];
    uint16_t fronts, rsv2;                     /* fronts so far */
    uint32_t pings;                            /* the buoy's pings so far */
} en_world_t;
typedef char en_world_small[sizeof(en_world_t) <= 48 ? 1 : -1];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                          /* a station: a fresh world for it (en_world_put after, to restore) */
void en_world_put(const en_world_t *w);        /* this world (if valid for the station playing); w must stay as it is
                                                  until the next block has run */
void en_play(int on);                          /* playing / resting (what rings, rings away) */
void en_next(void);                            /* on to the next part of the day */
void en_hold(int on);                          /* the weather held: the day stands still */
void en_ff(int minutes);                       /* the world runs on this long, silently (tests) */
void en_event(int kind);                       /* an event now: EV_* (tests) */
void en_note(int note, int vel);               /* a key: a wire on the nearest chord tone (vel 0: lifted) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { EV_NONE, EV_GUST, EV_FRONT, EV_TELE };
enum { PH_CALM, PH_FRONT, PH_GALE, PH_CLEAR, PH_SETTLE, PH_N };
int en_world_get(en_world_t *w);               /* a consistent copy of the world playing (0 = copied) */
extern volatile uint8_t en_playing, en_style_i, en_held, en_phase, en_sector, en_beaufort, en_voices;
extern volatile float en_dir;                  /* the vane: degrees the wind blows from (0 N, 90 E) */
extern volatile float en_wind, en_gust;        /* the wind now (0..1.2), a gust's strength (0..1) */
extern volatile float en_rot;                  /* the cups' turns (a phase that wraps at 1) */
extern volatile float en_rain;                 /* 0..1 */
extern volatile float en_press, en_trend;      /* the glass (hPa), its trend (hPa an hour) */
extern volatile float en_dp, en_gale;          /* where the day is (0..1), today's strength (0..1) */
extern volatile float en_wire_amp[EN_NW];      /* each wire's hum now, 0..1 */
extern volatile uint8_t en_wire_pc[EN_NW];     /* its pitch class */
extern volatile float en_whirr;                /* the whirr's level, 0..1 */
extern volatile uint8_t en_whirr_pc;
extern volatile uint32_t en_ping_ms;           /* the buoy's last ping (en_now_ms) */
extern volatile uint8_t en_ping_pc;
extern volatile uint32_t en_tick_ms;           /* the barometer's last tick */
extern volatile float en_tele;                 /* the teleprinter running, 0..1 */
extern volatile float en_creak;                /* the vane creaking, 0..1 */
extern volatile float en_swell_ph, en_swell;   /* the sea's swell: its phase, its height (0..1) */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_n_chords, en_n_gusts, en_n_pings, en_n_onsets, en_n_ticks, en_n_teles, en_n_creaks;
int en_lull(void);                             /* a quiet moment (the UI saves then) */
void en_chord_text(char *b);                   /* the chord the wires are on: "Dm9", "C 4:5:6:9" */
void en_chord_words(char *b);                  /* the same for a screen reader: "D minor nine" */
uint16_t en_chord_pcs(void);                   /* its pitch classes, a bit each */
const char *en_phase_name(int ph, float gale); /* "calm", "front coming", "gale", ... */
const char *en_compass(int deg);               /* "SW", "NNE" */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
const char *en_style_mode(int i);              /* "Dorian", "just tuning", ... */
void en_style_recipe(int i, int16_t *par);     /* a station's own settings (P_NSTYLE of them) */
int en_style_tonic(int i);                     /* pitch class */
int en_style_sky(int i);
int en_style_ring(int i, int sector, int16_t *cents);   /* the chord of a sector (relative to the station's home):
                                                           its tones in cents above the tonic; returns how many */
void en_world_fresh(int style, en_world_t *w); /* a station as it is first set */
int en_world_valid(const en_world_t *w, int style);
uint32_t en_hash(uint32_t base, uint32_t no);

enum { R_WIRE, R_WHIRR, R_BUOY, R_BELL, R_CREAK, R_HUM, R_KEY };   /* a note's role (the tests' ear) */
#ifdef EN_HOST
/* the tests' ear: every note as it begins (ms, MIDI as a float, level 0..1, R_*), every chord the wires take (its
 * tones in cents above MIDI 0 mod 1200, the safe ones a bit each) and every world event */
extern void (*en_dbg_note)(uint32_t ms, float midi, float vel, int role);
extern void (*en_dbg_chord)(uint32_t ms, int sector, const int16_t *pcs, int n, unsigned safe);
extern void (*en_dbg_event)(uint32_t ms, const char *what);
int en_dbg_sounding(float *midi, int *role);   /* every voice sounding now (the clash check) */
float en_dbg_ride(void);                       /* the rider's gain now */
#endif
