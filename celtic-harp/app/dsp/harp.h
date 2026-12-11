/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * CELTIC HARP: ashtonwallen, 2026 */
/* The instrument: a lever harp by a fire, playing original airs and dance tunes in the Irish, Scottish and Welsh harp
 * traditions by itself. Each "piece" comes from a seed and is played in one of six idioms, chosen by the style
 * (preset):
 *
 *   AIR        a slow air: free, ornamented, the tune in four-bar phrases (A A B A), the left hand on open fifths
 *              and octaves at the changes, rolled
 *   PLANXTY    a planxty in 6/8 or 3/4 (the eighteenth-century harpers' style): two strains, each played twice, a
 *              bass and a chord on the off-beats, broken chords in the second time through
 *   LAMENT     slow and modal: a drone of open fifths, the tune falling to rest, A B A
 *   LULLABY    6/8 or 3/4: a rocking broken chord, a simple gapped-scale tune
 *   STRATHSPEY taken slowly: Scotch snaps and dotted rhythms over bass octaves and fifths, two strains
 *   HORNPIPE   dotted pairs, the three-note cadence, an oom-pah left hand, two strains
 *
 * Modes: Ionian, Dorian, Mixolydian, Aeolian (some styles keep the tune to the pentatonic). Ornaments: grace notes,
 * cuts, triplet rolls, slides from below, the odd glissando into a cadence, rolled chords. Strings ring on until
 * damped: the harpist damps the left hand's strings that leave the harmony at each change.
 *
 *   HARP    a plucked string (a Karplus-Strong loop, fractionally tuned): a soft-and-bright finger attack, a long
 *           ring that darkens as it fades, a faint buzz on the bass wires, the soundbox's resonance
 *   ROOM    a small four-line room, and a turf fire's crackle (Fire)
 *
 * Mix: the tune, the left hand's chords, the bass and the room (with the fire) each have a level (off .. +6 dB).
 *
 * Threads: en_render() runs in the audio interrupt. Everything else posts commands, which the render drains at
 * the start of a block; the state below marked (UI) is written by the render and only read elsewhere. Float only,
 * no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13

/* parameters: ranges in en_param_info(). The first ten are a style's own (each style keeps them as left);
 * Length and the four mix levels are global */
enum {
    P_TEMPO, P_DENSITY, P_ORN, P_RING,                /* the piece page */
    P_RUBATO, P_DYN, P_BRIGHT, P_ROLL,                /* the touch page */
    P_SPACE, P_FIRE,                                  /* the setup page */
    P_LENGTH,                                         /* how long a piece runs */
    P_TUNE, P_CHORD, P_BASS, P_ROOM,                  /* the mix page */
    P_NPARAMS
};
#define P_NSTYLE P_LENGTH                      /* the ones a style keeps */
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
void en_style(int i);                          /* a style: from the next piece */
void en_play(int on);                          /* playing / resting (what rings, rings on) */
void en_skip(void);                            /* a quick close and on to the next piece */
void en_repeat(int on);                        /* the piece plays on, no next one */
void en_track(uint32_t no, uint32_t seed);     /* where the player is: the next piece starts from no + 1 */
void en_note(int note, int vel);               /* keys played along (vel 0: off) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { PH_INTRO, PH_BODY, PH_END, PH_GAP };    /* a piece: its opening, its body, its close, the quiet after */
enum { ID_AIR, ID_PLANXTY, ID_LAMENT, ID_LULLABY, ID_STRATH, ID_HORNPIPE, ID_N };
enum { M_ION, M_DOR, M_MIX, M_AEO, M_N };
extern volatile uint8_t en_playing, en_phase, en_repeat_on;
extern volatile uint32_t en_track_no;          /* the piece playing (1, 2, ...) */
extern volatile uint32_t en_track_seed;        /* its seed: its title */
extern volatile uint32_t en_seed_base;         /* the player's seed (saved: the pieces to come) */
extern volatile uint32_t en_track_ms;          /* time into the piece */
extern volatile uint32_t en_track_len_ms;      /* about how long it will run */
extern volatile uint8_t en_key, en_mode;       /* its key: pitch class; its mode (M_*) */
extern volatile uint8_t en_idiom, en_meter;    /* ID_*; beats a bar (3, 4; 2 in 6/8 with en_compound) */
extern volatile uint8_t en_compound;           /* 6/8 */
extern volatile uint8_t en_bpm;                /* its tempo (the beat: a dotted quarter in 6/8) */
extern volatile uint8_t en_chorus, en_nchorus; /* the time through the tune (1..), of how many (0: opening or close) */
extern volatile uint8_t en_section;            /* the strain's letter: 'A', 'B'; 'I' the opening, 'E' the close */
extern volatile uint16_t en_chord_pcs;         /* the harmony now, as pitch classes (bit i) */
extern volatile uint16_t en_scale_pcs;         /* the piece's mode (the harp's levers), as pitch classes */
extern volatile uint32_t en_damp_ms;           /* when the harpist last damped strings (en_now_ms) */
extern volatile float en_fire;                 /* the fire's crackle now, 0..1 (the screen's embers) */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock (the logs' times) */
extern volatile uint32_t en_notes_played;      /* notes plucked since the start (tests) */
extern volatile uint32_t en_tracks_played;     /* pieces begun since the start (tests) */
extern volatile uint8_t en_voices;             /* strings sounding (tests: the polyphony) */
extern volatile float en_part_peak[4];         /* each mix part's level as it renders (tests: the stems) */

/* the note log, for the screen: each string plucked, when, how hard, how fast it fades, and when it was damped.
 * A ring: en_log_w counts the notes ever logged; entry i is EN_LOG[i % EN_NLOG] */
#define EN_NLOG 128
typedef struct {
    uint32_t on, off;                          /* ms (en_now_ms); off 0: still ringing */
    uint16_t tau;                              /* its natural fade: ms to 1/e */
    uint8_t note, vel;                         /* MIDI note, 0..127 */
    uint8_t part;                              /* 0 the tune, 1 the chords, 2 the bass, 3 the keys */
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;
/* the chord log: each harmony as it sounds (a ring of EN_NCH; en_ch_w counts them) */
#define EN_NCH 8
typedef struct {
    uint32_t on;                               /* ms */
    uint8_t root, type, bass;                  /* pitch classes; bass 0xFF: the root's */
} en_chl_t;
extern volatile en_chl_t EN_CHL[EN_NCH];
extern volatile uint32_t en_ch_w;
void en_chord_name(int root, int type, int bass, char *buf);   /* "D", "Em", "A5", "Gsus4" (16 bytes) */

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a style's own settings (P_NSTYLE of them) */
int en_style_idiom(int i);
const char *en_idiom_name(int id);             /* "Slow air", "Planxty", ... */
const char *en_mode_name(int m);               /* "major", "Dorian", "Mixolydian", "minor" */
void en_title(uint32_t seed, int idiom, char *buf);   /* a piece's title (lower case, 28 bytes) */
uint32_t en_track_rand(uint32_t base, uint32_t no);   /* piece no's seed from the player's */

enum { R_BASS, R_CHORD, R_TUNE, R_ORN, R_PLAYER };   /* a note's part in the piece (R_ORN: grace notes, glissandi) */
#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (bar, tick of 12 a beat, note, velocity 0..1, role, length) and
 * every harmony as it begins (the mode's scale too) */
extern void (*en_dbg_note)(int bar, int tick, int note, float vel, int role, int dur_ticks);
extern void (*en_dbg_chord)(int bar, int tick, int root_pc, int type, int bass_pc, uint16_t pcs, uint16_t scale);
#endif
