/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SPACE-AGE LOUNGE: ashtonwallen, 2027 */
/* The instrument: a late 1950s studio band, playing one short arrangement after another. Each piece is one of the
 * written tunes (space_tunes.c): an A part with two endings and a B part, their chords, the answers that fill the
 * tune's gaps, an intro, a solo on the A part and a tag that ends it. A seed picks the tune from the preset's list, its
 * key and its arrangement (space_band.c): who has the tune, who answers from the other side, when the strings and the
 * choir come in, and where the key moves up.
 *
 *   LEAD         vibraphone, marimba, celesta, xylophone (struck bars: a few ringing partials each), a theremin (one
 *                gliding near-sine), the piano in octaves
 *   STRINGS      a muted section of five desks, three players each with their own vibrato, sliding between notes; a
 *                wordless choir made the same way; plucked strings; a harp and its glissandos
 *   RHYTHM       upright bass (a plucked string), piano or guitar
 *   PERCUSSION   bongos, congas, guiro, maracas, claves and blocks, brushes, finger cymbal, a cymbal's swell
 *   ROOM         an eight-line chamber
 *
 * Threads: en_render() runs in the audio interrupt. Everything else posts commands, which the render drains at
 * the start of a block; the state below marked (UI) is written by the render and only read elsewhere. Float only,
 * no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13
#define MIX_OFF (-30)                            /* a mix level at its bottom: off */

/* parameters: ranges in en_param_info(). The first nine are a preset's own (each keeps them as left); the rest are
 * the player's, the same for every preset */
enum {
    P_TEMPO, P_SPARKLE, P_STEREO, P_ROOM,             /* the play page */
    P_MALLETS, P_VIBRATO, P_MUTE, P_CHOIR,            /* the sound page */
    P_WARMTH,                                         /* the setup page ... */
    P_LENGTH, P_KEYS,                                 /* ... how long a piece runs, the keys' sound */
    P_LEAD, P_STRINGS, P_RHYTHM, P_PERC,              /* the mix page: dB, MIX_OFF .. 6 */
    P_NPARAMS
};
#define P_NSTYLE P_LENGTH                      /* the ones a preset keeps */
typedef struct {
    const char *name;
    int16_t lo, hi, def;
} en_param_t;
const en_param_t *en_param_info(int i);
void en_param_text(int i, int v, char *buf);   /* the value as the screen shows it (12 bytes) */
float en_mix_gain(int v);                      /* a mix level's gain (0 at MIX_OFF) */

extern const char *const EN_NOTE_NAME[12];

/* commands (main loop -> render) */
void en_init(void);
void en_set(int param, int value);
void en_style(int i);                          /* a preset: from the next piece */
void en_play(int on);                          /* playing / resting */
void en_skip(void);                            /* a short fade, the next piece */
void en_repeat(int on);                        /* the piece goes round again instead of ending */
void en_track(uint32_t no, uint32_t seed);     /* where the set is: the next piece starts from no + 1 */
void en_note(int note, int vel);               /* keys played along (vel 0: off) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { PH_BODY, PH_END, PH_GAP };              /* a piece: its sections, its last chord ringing, the break after it */
enum { S_INTRO, S_A, S_B, S_SOLO, S_KEY, S_TAG, S_END, S_GAP, S_N };   /* the sections */
enum { I_VIBES, I_MARIMBA, I_CELESTA, I_XYLO, I_THEREMIN, I_STRINGS, I_CHOIR, I_PIANO, I_PIZZ, I_N };
enum { HIT_BASS, HIT_COMP, HIT_BONGO_H, HIT_BONGO_L, HIT_CONGA_H, HIT_CONGA_L, HIT_GUIRO, HIT_SHAKER, HIT_WOOD, HIT_BRUSH,
       HIT_BELL, HIT_CYMBAL, HIT_STRINGS, HIT_CHOIR, NHITS };
#define EN_MAXSEC 24
extern volatile uint8_t en_playing, en_phase, en_repeat_on;
extern volatile uint32_t en_track_no;          /* the piece playing (1, 2, ...) */
extern volatile uint32_t en_seed_base;         /* the set's seed (the pieces to come) */
extern volatile uint32_t en_track_ms;          /* time into the piece */
extern volatile uint32_t en_track_len_ms;      /* about how long it will run */
extern volatile uint8_t en_tune;               /* which written tune */
extern volatile uint8_t en_key, en_minor;      /* its key now (pitch class), whether it is minor */
extern volatile uint8_t en_rhythm;             /* its rhythm (en_rhythm_name) */
extern volatile uint8_t en_bpm;                /* its tempo */
extern volatile uint8_t en_section;            /* S_*: where it is */
extern volatile uint8_t en_nsec, en_sec;       /* how many sections, which one now */
extern volatile uint8_t en_form[EN_MAXSEC];    /* each section's kind (S_*) */
extern volatile uint8_t en_bar, en_nbar;       /* the bar in the section, its length */
extern volatile uint16_t en_chord_pcs;         /* the harmony now, as pitch classes (bit i) */
extern volatile uint8_t en_side_hit[2], en_side_note[2], en_side_inst[2];   /* the tune's and the answers' strokes, left
                                                                               and right: counts, notes, I_* */
extern volatile uint8_t en_hits[NHITS];        /* counts, the other instruments' strokes */
extern volatile uint8_t en_str_note[5], en_nstr;   /* the strings' notes, from the top */
extern volatile float en_str_lvl, en_cho_lvl;  /* how loud the strings and the choir are, 0..1 */
extern volatile float en_ther_lvl, en_ther_pitch;   /* the theremin: 0..1, its pitch (MIDI) */
extern volatile uint8_t en_harp_n;             /* the harp's strings plucked (a count), ... */
extern volatile float en_harp_x;               /* ... where the last was, -1 (left) .. 1 */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock */
extern volatile uint32_t en_notes_played;      /* notes struck since the start (tests) */
extern volatile uint32_t en_tracks_played;     /* pieces begun since the start (tests) */
extern volatile uint8_t en_voices;             /* ringing voices (tests) */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a preset's own settings (P_NSTYLE of them) */
int en_style_look(int i);                      /* its colours on the screen */
const char *en_section_name(int s);
const char *en_rhythm_name(int r);
int en_ntunes(void);
int en_nrhythms(void);
const char *en_title(int tune);
uint32_t en_track_rand(uint32_t base, uint32_t no);  /* piece no's seed from the set's */

enum { R_MEL, R_ANS, R_STR, R_CHO, R_BASS, R_COMP, R_HARP, R_PERC, R_PLAYER };   /* a note's part */
#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (bar, tick of twelve a beat, note, velocity 0..1, role, length in
 * ticks; a drum's note is its letter), every chord (its root and bass as pitch classes, its name as written in C),
 * the arrangement's marks */
extern void (*en_dbg_note)(int bar, int tick, int note, float vel, int role, int len);
extern void (*en_dbg_chord)(int bar, int tick, int root, int bass, uint16_t pcs, uint16_t scale, const char *name);
extern void (*en_dbg_mark)(int bar, int section, int secbar, const char *what);
int en_check_tunes(int verbose);               /* every written bar adds up, every chord is known: the faults found */
void en_force_tune(int t);                     /* this tune whatever the seed says (-1: none) */
const char *en_plan_text(void);                /* the piece's arrangement, as words */
void en_solo_voice(int inst, int note, float vel, float sec);   /* one sound alone (the tests' voice check) */
#endif
