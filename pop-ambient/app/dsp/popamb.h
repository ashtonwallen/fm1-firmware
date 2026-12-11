/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * POP AMBIENT: ashtonwallen, 2026 (from KANKYO's engine) */
/* The instrument: endless hazy loop ambient in the manner of the German micro-house ambient of the 2000s. Each
 * "piece" comes from a seed: a key, a progression (a slowly falling or rising bass line under major or minor chords
 * with suspensions), and two or three short loops (strings, horns, guitar, choir or piano) that repeat over it while
 * the chords move underneath. A loop gains a note or loses one every few bars; a piece builds for minutes, breaks
 * down, comes back and fades. A muffled kick far away (and soft hats) carries some styles; others float without it.
 *
 * Every loop takes its notes from a pentatonic chosen to sit on every chord of the piece's progression (a loop that
 * stays still while the bass walks under it, the genre's sound, always stays consonant: the tests check).
 *
 *   VOICES  strings (three detuned saws, slow swell), horns (two saws, a filter that opens with the swell, a small
 *           scoop), choir (hollow waves through two moving formants), guitar (plucked: modes and a noise pick),
 *           piano (soft FM tine). A bed of warm or hollow pads with a sub bass under it
 *   PULSE   a kick far away (a low sine, muffled, in the room), offbeat hats, a shaker; the loops duck a little
 *   SPACE   a granular smear on the loops (grains of the last half second, overlapping: attacks blurred), tape wow on
 *           the music, a ping-pong echo, a four-line room, a low-pass that opens in the builds; a leveller
 *   HAZE    hiss, a soft room tone and the room's return: its own level
 *
 * Mix: four part levels (LOOPS, CHORDS, PULSE, HAZE), off to +6 dB; off silences the part and its sends.
 *
 * Threads: en_render() runs in the audio interrupt. Everything else posts commands, which the render drains at the
 * start of a block; the state below marked (UI) is written by the render and only read elsewhere. Float only, no
 * libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13

/* instruments (the Keys knob picks one for the keys) */
enum { I_STR, I_HORN, I_GTR, I_CHOIR, I_PIANO, I_N };
/* the mix's parts */
enum { PT_LOOPS, PT_CHORDS, PT_PULSE, PT_HAZE, PT_KEYS, PT_N };
#define MIX_OFF (-30)                          /* a mix level at its bottom: off */

/* parameters: ranges in en_param_info(). The first nine are a style's own (each style keeps them as left); Length,
 * Keys and the mix are the player's (global) */
enum {
    P_TEMPO, P_DENSITY, P_TONE, P_ROOM,               /* the piece page */
    P_BLUR, P_WOW, P_ECHO, P_CHANGE,                  /* the haze page */
    P_WIDTH,                                          /* the setup page (with Length, Keys) */
    P_LENGTH, P_KEYS,                                 /* how long a piece runs; the keys' instrument */
    P_LOOPS, P_CHORDS, P_PULSE, P_HAZE,               /* the mix page: dB, MIX_OFF .. 6 */
    P_NPARAMS
};
#define P_NSTYLE (P_WIDTH + 1)                 /* the ones a style keeps */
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
void en_style(int i);                          /* a style: from the next piece */
void en_play(int on);                          /* playing / resting (what rings, rings on) */
void en_skip(void);                            /* a quick fade and on to the next piece */
void en_repeat(int on);                        /* the piece plays on, no next one */
void en_track(uint32_t no, uint32_t seed);     /* where the player is: the next piece starts from no + 1 */
void en_note(int note, int vel);               /* keys played along (vel 0: off) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { PH_INTRO, PH_BODY, PH_END, PH_GAP };    /* a piece: its opening, its body, its close, the quiet after */
enum { SEC_INTRO, SEC_BUILD, SEC_RISE, SEC_FULL, SEC_BREAK, SEC_RETURN, SEC_FADE, SEC_N };
#define EN_NSRC 8                              /* a note's source: 0 loop A, 1 loop B, 2 loop C, 3 the close, 6 keys */
enum { SRC_A, SRC_B, SRC_C, SRC_END, SRC_KEYS = 6 };
extern volatile uint8_t en_playing, en_phase, en_repeat_on;
extern volatile uint32_t en_track_no;          /* the piece playing (1, 2, ...) */
extern volatile uint32_t en_track_seed;        /* its seed: its title */
extern volatile uint32_t en_seed_base;         /* the player's seed (saved: the pieces to come) */
extern volatile uint32_t en_track_ms;          /* time into the piece */
extern volatile uint32_t en_track_len_ms;      /* about how long it will run */
extern volatile uint8_t en_key, en_mode;       /* its key: pitch class; its mode (en_mode_name) */
extern volatile uint8_t en_bpm;                /* its tempo */
extern volatile uint8_t en_section;            /* SEC_* */
extern volatile uint8_t en_pulse;              /* the drums now: 0 none, 1 kick, 2 and hats, 3 and shaker */
extern volatile uint8_t en_has_pulse;          /* the style has drums at all */
extern volatile uint16_t en_chord_pcs;         /* the harmony now, as pitch classes (bit i) */
extern volatile uint8_t en_chord_root;         /* its root (pitch class) */
extern volatile uint8_t en_bass_pc;            /* its bass (pitch class) */
extern volatile uint8_t en_src_inst[EN_NSRC];  /* each source's instrument (0xFF: none in this piece) */
extern volatile uint8_t en_src_live;           /* the sources playing now (bit i) */
extern volatile uint8_t en_src_count[3];       /* the loops' notes now (how many of theirs sound) */
extern volatile uint32_t en_kick_w;            /* kicks so far (the screen pulses with them) */
extern volatile uint32_t en_kick_ms;           /* the last one's time (en_now_ms) */
extern volatile float en_bloom;                /* how open the piece is now, 0..1 (the builds) */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock (the note log's times) */
extern volatile uint32_t en_notes_played;      /* notes struck since the start (tests) */
extern volatile uint32_t en_tracks_played;     /* pieces begun since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests: the polyphony) */

/* the note log, for the screen: each note struck, when, how hard, how long it lasts, its instrument and source.
 * A ring: en_log_w counts the notes ever logged; entry i is EN_LOG[i % EN_NLOG] */
#define EN_NLOG 128
typedef struct {
    uint32_t on;                               /* ms (en_now_ms) */
    uint16_t tau;                              /* how long it lasts: ms */
    uint8_t note, vel;                         /* MIDI note, 0..127 */
    uint8_t inst, src;
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a style's own settings (P_NSTYLE of them) */
int en_style_pulse(int i);                     /* its drums: 0 none .. 3 */
const char *en_mode_name(int m);               /* "major", "minor", "Dorian" */
const char *en_inst_name(int i);               /* "Strings", "Horns", ... */
const char *en_section_name(int s);            /* "intro", "build", ... */
void en_title(uint32_t seed, char *buf);       /* a piece's title (lower case, 28 bytes) */
uint32_t en_track_rand(uint32_t base, uint32_t no);   /* piece no's seed from the player's */
float en_mix_gain(int v);                      /* a mix level's gain (0 at MIX_OFF) */

#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (bar, tick of 12 a beat, note, velocity 0..1, source * 16 +
 * instrument, length in ticks), every harmony as it begins (its notes and its bass), every drum hit (kind 0 kick, 1
 * hat, 2 shaker) */
extern void (*en_dbg_note)(int bar, int tick, int note, float vel, int role, int dur_ticks);
extern void (*en_dbg_chord)(int bar, int tick, int root_pc, uint16_t pcs);
extern void (*en_dbg_drum)(int bar, int tick, int kind, float vel);
extern void (*en_dbg_section)(int bar, int sec, int pulse);
/* the progressions, for the tests' consonance check: field i's chord k (pitch classes, absolute in C, the bass
 * included), its pentatonic; the count */
int en_dbg_nfields(void);
int en_dbg_field(int i, uint16_t *chords, int *nch, uint16_t *pent);
#endif
