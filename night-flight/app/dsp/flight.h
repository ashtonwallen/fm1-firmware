/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * NIGHT FLIGHT: ashtonwallen, 2026 */
/* The instrument: a window seat after midnight. Each flight comes from a seed and is flown in legs (climb, cloud,
 * city, ocean, peaks, dawn), in the order its preset's route gives. A leg has its own few chords; the notes of every
 * phrase come from a pentatonic that sits on all of them. A flight has two short written themes. What passes below
 * plays them: a hamlet the first two notes, a town the theme and a reply, a city a whole sixteen bars (the theme, its
 * other ending, an answer that reaches higher, a close). Over sea, cloud and mountains the pads open out and there is
 * a lone light, a line of coast lights, or one long phrase on a distant lead.
 *
 * Every phrase is written about four bars before it sounds, so the screen can show its lights coming: a light sounds
 * as it goes under the wing.
 *
 * Four manners, by preset:
 *   TOWNS  themes on the electric piano over a slow pulse
 *   GRID   cities as soft broken-chord patterns, the theme over them
 *   SONG   the lead sings the theme, the electric piano answers and keeps the chords
 *   DRIFT  no pulse: single notes and short figures, long chords
 *
 *   PAD    two detuned waves a note through a low-pass that breathes and opens with the leg
 *   LIGHTS an electric piano (an FM pair and a glassy tine), glass (resonators), the muted lead (a mono synth, far off)
 *   BASS   a mono sine with a filtered saw
 *   CABIN  steady filtered noise, a very low hum on the key's tonic, a two-note chime about once a flight
 *
 * Mix: four part levels, off to +6 dB; off silences the part and its sends.
 *
 * Threads: en_render() runs in the audio interrupt. Everything else posts commands, which the render drains at the
 * start of a block; the state below marked (UI) is written by the render and only read elsewhere. Float only, no
 * libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13

/* instruments (the Keys knob picks one for the keys) */
enum { I_EP, I_GLASS, I_LEAD, I_CHIME, I_N };
/* the mix's parts */
enum { PT_PAD, PT_LIGHT, PT_BASS, PT_CABIN, PT_KEYS, PT_N };
#define MIX_OFF (-30)                          /* a mix level at its bottom: off */

/* parameters: ranges in en_param_info(). The first nine are a preset's own (each keeps them as left); Length, Keys and
 * the mix are the player's (global) */
enum {
    P_SPEED, P_TOWNS, P_TONE, P_SPACE,                /* the flight page */
    P_ECHO, P_CHORUS, P_GLASS, P_SWELL,               /* the sound page */
    P_WIDTH,                                          /* the setup page (with Length, Keys) */
    P_LENGTH, P_KEYS,                                 /* how long a flight is; the keys' instrument */
    P_PAD, P_LIGHTS, P_BASS, P_CABIN,                 /* the mix page: dB, MIX_OFF .. 6 */
    P_NPARAMS
};
#define P_NSTYLE (P_WIDTH + 1)                 /* the ones a preset keeps */
typedef struct {
    const char *name;
    int16_t lo, hi, def;
} en_param_t;
const en_param_t *en_param_info(int i);
void en_param_text(int i, int v, char *buf);   /* the value as the screen shows it (12 bytes) */

extern const char *const EN_NOTE_NAME[12];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                          /* a preset: from the next flight */
void en_play(int on);                          /* playing / resting (what rings, rings on) */
void en_skip(void);                            /* a quick fade and on to the next flight */
void en_repeat(int on);                        /* circling: this leg goes on */
void en_track(uint32_t no, uint32_t seed);     /* where the player is: the next flight is no + 1 */
void en_visit(uint32_t seed);                  /* a power-on: its own flights, joined somewhere along the way */
void en_note(int note, int vel);               /* keys played along (vel 0: off) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { PH_FLY, PH_END, PH_GAP };               /* flying; the last chord ringing; the quiet after */
enum { MN_TOWNS, MN_GRID, MN_SONG, MN_DRIFT, MN_N };
enum { LG_CLIMB, LG_CLOUD, LG_CITY, LG_OCEAN, LG_PEAKS, LG_DAWN, LG_N };
#define EN_TPB 480                             /* ticks a beat; a block is four bars of four */
#define EN_BLOCK (16 * EN_TPB)
#define EN_MAXLEG 8
extern volatile uint8_t en_playing, en_phase, en_repeat_on;
extern volatile uint32_t en_track_no;          /* the flight playing (1, 2, ...) */
extern volatile uint32_t en_track_seed;        /* its seed: its title */
extern volatile uint32_t en_seed_base;         /* the player's seed (saved: the flights to come) */
extern volatile uint32_t en_track_ms;          /* time into the flight */
extern volatile uint32_t en_track_len_ms;      /* about how long it will take */
extern volatile uint8_t en_key, en_mode;       /* the leg's key: pitch class; its mode (en_mode_name) */
extern volatile uint8_t en_manner, en_bpm;
extern volatile uint8_t en_leg;                /* the leg now: LG_* */
extern volatile uint8_t en_leg_i, en_nlegs;    /* its place in the route, the route's legs */
extern volatile uint8_t en_route[EN_MAXLEG];   /* the route */
extern volatile uint8_t en_leg_at[EN_MAXLEG + 1];   /* each leg's first block (the last entry: the flight's blocks) */
extern volatile uint8_t en_block;              /* the block of the plan playing */
extern volatile int32_t en_pos;                /* ticks since this flight began */
extern volatile uint16_t en_chord_pcs;         /* the harmony now, as pitch classes (bit i) */
extern volatile uint8_t en_chord_root;         /* its root (pitch class) */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_notes_played;      /* notes struck since the start (tests) */
extern volatile uint32_t en_tracks_played;     /* flights begun since the start (tests) */
extern volatile uint32_t en_chimes;            /* cabin chimes so far */
extern volatile uint32_t en_chime_ms;          /* when the last one rang */
extern volatile uint8_t en_voices;             /* voices sounding (tests: the polyphony) */

/* the lights: every note of the LIGHTS part, from when it is written (before it sounds). A ring: en_light_w counts
 * them; entry i is EN_LIGHT[i % EN_NLIGHT] */
#define EN_NLIGHT 160
typedef struct {
    int32_t tick;                              /* when it sounds (en_pos) */
    uint8_t note, vel, inst, big;              /* MIDI note, 0..127, I_*, the size of its place (0..3) */
} en_light_t;
extern volatile en_light_t EN_LIGHT[EN_NLIGHT];
extern volatile uint32_t en_light_w;
/* the places: what each block of the plan has below, for the lights that make no sound */
#define EN_NTOWN 8
typedef struct {
    int32_t tick;                              /* its first note's */
    uint16_t len;                              /* ticks */
    uint8_t big, leg;                          /* 0 a lone light, 1 a hamlet, 2 a town, 3 a city, 4 a coast road */
    uint32_t seed;
} en_town_t;
extern volatile en_town_t EN_TOWN[EN_NTOWN];
extern volatile uint32_t en_town_w;
/* the keys played along: when (en_now_ms), which */
#define EN_NKLOG 8
extern volatile uint32_t EN_KLOG_T[EN_NKLOG];
extern volatile uint8_t EN_KLOG_N[EN_NKLOG];
extern volatile uint32_t en_klog_w;

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a preset's own settings (P_NSTYLE of them) */
int en_style_manner(int i);
const char *en_manner_name(int m);             /* "Towns", "Grid", ... */
const char *en_leg_name(int l);                /* "Climb", "Cloud", ... */
const char *en_mode_name(int m);               /* "major", "Lydian", "minor", ... */
const char *en_inst_name(int i);
void en_title(uint32_t seed, char *buf);       /* a flight's title (lower case, 28 bytes) */
uint32_t en_track_rand(uint32_t base, uint32_t no);   /* flight no's seed from the player's */
float en_mix_gain(int v);                      /* a mix level's gain (0 at MIX_OFF) */

#ifdef EN_HOST
/* the tests' ear: every note as it is written (block of the plan, tick in it, note, velocity, a source letter, its
 * instrument, length in ticks), every harmony, and each block's place in the leg's script */
extern void (*en_dbg_note)(int block, int tick, int note, float vel, int src, int inst, int dur);
extern void (*en_dbg_chord)(int block, int tick, int root_pc, uint16_t pcs, const int8_t *vc, int nvc, int bass);
extern void (*en_dbg_block)(int block, int leg, char c);
int en_dbg_nfields(void);
int en_dbg_field(int i, uint16_t *chords, int *nch, uint16_t *pent);
#endif
