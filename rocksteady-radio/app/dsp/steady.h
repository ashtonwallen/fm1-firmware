/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * ROCKSTEADY RADIO: ashtonwallen, 2026 */
/* The instrument: a late-sixties Jamaican rocksteady group playing original songs by itself. Each piece takes one
 * written song (st_songs.c) of the preset's own list, in one of its keys, and gives its parts to the band:
 *
 *   BASS    a plucked string with its highs rolled off, playing a written line; a muted guitar doubles it an octave up
 *   CHOPS   guitar and piano, short, on the off-beats
 *   DRUMS   one-drop: the kick and a cross-stick together on two and four, quiet hats, a fill at a corner
 *   LEAD    the organ (the tune, and a bubble under everything), a tenor sax and a trombone (the tune, the answers, the
 *           solos), three voices singing long notes behind a chorus
 *   SPACE   a little spring reverb and a small room
 *
 * Mix: the lead (organ, horns, voices), the chops (guitars, piano), the bass and the drums each have a level (off .. +6 dB).
 *
 * Threads: en_render() runs in the audio interrupt. Everything else posts commands, which the render drains at
 * the start of a block; the state below marked (UI) is written by the render and only read elsewhere. Float only,
 * no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 14

/* parameters: ranges in en_param_info(). The first eleven are a preset's own (each keeps them as left); Length and the
 * four mix levels are global */
enum {
    P_TEMPO, P_SWING, P_TONE,                         /* the song page (with Length) */
    P_LEAD, P_ANS, P_BUB, P_VOX,                      /* the band page */
    P_SPRING, P_ROOM, P_DBL, P_DYN,                   /* the studio page (P_DYN has no knob: each preset's own) */
    P_LENGTH,                                         /* how long a piece runs */
    P_MLEAD, P_MCHOP, P_MBASS, P_MDRUM,               /* the mix page */
    P_NPARAMS
};
#define P_NSTYLE P_LENGTH                      /* the ones a preset keeps */
#define EN_MIX_0DB 30                          /* a mix level: 0 off, else (v - 30) dB */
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
void en_style(int i);                          /* a preset: from the next piece */
void en_play(int on);                          /* playing / resting */
void en_skip(void);                            /* a quick fade and on to the next piece */
void en_repeat(int on);                        /* the piece plays on, no next one */
void en_track(uint32_t no, uint32_t seed);     /* where the player is: the next piece starts from no + 1 */
void en_note(int note, int vel);               /* keys played along (vel 0: off) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { PH_INTRO, PH_BODY, PH_END, PH_GAP };    /* a piece: its opening, its body, its close, the quiet after */
enum { LD_ORGAN, LD_SAX, LD_BONE, LD_PAIR, LD_N };   /* who has the tune: the organ, the sax, the trombone, both horns */
extern volatile uint8_t en_playing, en_phase, en_repeat_on;
extern volatile uint32_t en_track_no;          /* the piece playing (1, 2, ...) */
extern volatile uint32_t en_track_seed;        /* its seed */
extern volatile uint32_t en_seed_base;         /* the player's seed (the pieces to come) */
extern volatile uint32_t en_track_ms;          /* time into the piece */
extern volatile uint32_t en_track_len_ms;      /* about how long it will run */
extern volatile uint8_t en_key, en_minor;      /* its home note: a pitch class; home is minor */
extern volatile uint8_t en_song;               /* which written song */
extern volatile uint8_t en_who;                /* who has the tune in this section (LD_*) */
extern volatile uint8_t en_bpm;                /* its tempo */
extern volatile uint8_t en_paint;              /* the preset's colours on the screen (the piece playing) */
extern volatile uint8_t en_section;            /* 'J' bass and drums alone, 'I' intro, 'A' verse, 'B' chorus, 'S' solo, 'T' the
                                                * intro's figure again between two parts, 'E' the ending */
extern volatile uint16_t en_chord_pcs;         /* the harmony now, as pitch classes (bit i) */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile float en_bass_env;             /* the bass as it sounds, 0..1: the big cones */
extern volatile uint32_t en_now_ms;            /* the engine's clock (the logs' times) */
extern volatile uint32_t en_bar_on, en_bar_ms; /* the bar playing: when it began, how long it is */
extern volatile uint32_t en_notes_played;      /* notes since the start (tests) */
extern volatile uint32_t en_tracks_played;     /* pieces begun since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests: the polyphony) */
extern volatile float en_part_peak[4];         /* each mix part's level as it renders (tests: the stems) */

/* the note log, for the screen: every note as it sounds: whose, when, how long. A ring: en_log_w counts the
 * notes ever logged; entry i is EN_LOG[i % EN_NLOG] */
enum { L_BASS, L_DBL, L_CHOP, L_PIANO, L_BUB, L_ORGAN, L_SAX, L_BONE, L_VOX, L_KICK, L_STICK, L_HAT, L_FILL, L_KEYS, L_N };
#define EN_NLOG 256
typedef struct {
    uint32_t on;                               /* ms (en_now_ms) */
    uint16_t len;                              /* ms */
    uint8_t lane, note, vel, x;                /* L_*; MIDI note (a drum: D_*), 0..127; its place in the lane */
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;
/* the chord log: each harmony as it sounds (a ring of EN_NCH; en_ch_w counts them); bar: it opens a bar */
#define EN_NCH 16
typedef struct {
    uint32_t on;                               /* ms */
    uint8_t root, type, bar;
} en_chl_t;
extern volatile en_chl_t EN_CHL[EN_NCH];
extern volatile uint32_t en_ch_w;
void en_chord_name(int root, int type, char *buf);   /* "G", "A7", "Cm" (12 bytes) */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a preset's own settings (P_NSTYLE of them) */
const char *en_style_line(int i);              /* what it is, in a few words */
int en_style_paint(int i);
const char *en_lead_name(int who);             /* "Organ", "Tenor sax", ... */
int en_nsongs(void);
const char *en_song_title(int s);
uint32_t en_track_rand(uint32_t base, uint32_t no);   /* piece no's seed from the player's */

#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (bar, tick of 48 a bar, lane, note, velocity 0..1, length in ticks,
 * its place in the lane) and every harmony as it begins (its notes and its scale) */
extern void (*en_dbg_note)(int bar, int tick, int lane, int note, float vel, int dur, int x);
extern void (*en_dbg_chord)(int bar, int tick, int root_pc, int type, uint16_t pcs, uint16_t scale, int section, int ib);
enum { LN_IN, LN_INB, LN_A, LN_A2, LN_BA, LN_HA, LN_B, LN_BB, LN_PB, LN_S1, LN_S2, LN_N };   /* a song's written lines */
int en_check_songs(void);                      /* every written thing read: the number of problems */
int en_song_note(int s, int line, int n, int *on, int *du, int *semi, uint16_t *pcs);   /* how many notes the line has */
int en_song_key(int s, int k);
int en_song_minor(int s);
void en_dbg_play(int what, int note, float vel, float sec);   /* one sound alone (DB_*) */
enum { DB_BASS, DB_CHOP, DB_MUTE, DB_PIANO, DB_ORGAN, DB_BUB, DB_SAX, DB_BONE, DB_OOH, DB_AAH, DB_DRUM = 20 };
float en_dbg_level(void);                      /* the leveller: it works above 0.62 */
extern int en_force_song;                      /* >= 0: every piece takes this song */
#endif
