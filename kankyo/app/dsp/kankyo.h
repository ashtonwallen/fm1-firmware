/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * KANKYO: ashtonwallen, 2026 */
/* The instrument: endless 1980s Japanese environmental music (kankyo ongaku). Each "piece" comes from a seed and is
 * played in one of four idioms, chosen by the style (preset):
 *
 *   POSTCARD  a short motif on an electric piano or vibes, repeated over two rocking chords; an answer joins, a low
 *             figure, a bell now and then; the motif rests and returns; a held chord to close
 *   PHASING   marimba patterns of different lengths (five, six, seven, nine eighths...) over one pulse, entering
 *             one by one so they drift against each other, a low ostinato under them; then they leave one by one
 *   FLOATING  no pulse: single notes and two- or three-note figures, each repeating at its own long period, over a
 *             slow pad; they meet and part
 *   SONG      a flute sings two-bar phrases (A, A', B, A), vibes or marimba answer and keep the chords
 *
 * Every loop and phrase takes its notes from a pentatonic chosen to sit on every chord of the piece's harmonic field
 * (so loops can overlap anyhow and stay consonant); the pads voice the chords (major sevenths, ninths), a soft bass
 * under them. A piece ends on its tonic chord, rings away; a few seconds of quiet (the field sounds go on); the next.
 *
 *   VOICES  an FM electric piano (index envelope, a soft bell attack), marimba and vibraphone (tuned bars as modal
 *           resonators, the vibes' motor), a soft FM-style bell and struck glass (resonators), a flute (vibrato that
 *           fades in, breath, a chiff); warm pads (two detuned soft saws a note, filtered, breathing) and a bass
 *   FIELD   by season: a brook with bubbles and songbirds (spring); a quieter stream, frogs, a dove (summer); bell
 *           crickets, wind in leaves (autumn); drips in a buried water jar, tuned to the piece, and a soft wind
 *           (winter). Its own level
 *   SPACE   an 80s chorus on the keys and pads, a ping-pong echo, a four-line room; a leveller
 *
 * Mix: four part levels (MOTIF, PAD, BELLS, FIELD), off to +6 dB; off silences the part and its sends.
 *
 * Threads: en_render() runs in the audio interrupt. Everything else posts commands, which the render drains at the
 * start of a block; the state below marked (UI) is written by the render and only read elsewhere. Float only, no
 * libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13

/* instruments (the Keys knob picks one for the keys) */
enum { I_EP, I_MAR, I_VIB, I_BELL, I_GLASS, I_FLUTE, I_N };
/* the mix's parts */
enum { PT_MOTIF, PT_PAD, PT_BELL, PT_FIELD, PT_KEYS, PT_N };
#define MIX_OFF (-30)                          /* a mix level at its bottom: off */

/* parameters: ranges in en_param_info(). The first nine are a style's own (each style keeps them as left); Length,
 * Keys and the mix are the player's (global) */
enum {
    P_TEMPO, P_DENSITY, P_TONE, P_ROOM,               /* the piece page */
    P_ECHO, P_CHORUS, P_CHANGE, P_SEASON,             /* the colour page */
    P_WIDTH,                                          /* the setup page (with Length, Keys) */
    P_LENGTH, P_KEYS,                                 /* how long a piece runs; the keys' instrument */
    P_MOTIF, P_PAD, P_BELLS, P_FIELD,                 /* the mix page: dB, MIX_OFF .. 6 */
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
void en_skip(void);                            /* a quick close and on to the next piece */
void en_repeat(int on);                        /* the piece plays on, no next one */
void en_track(uint32_t no, uint32_t seed);     /* where the player is: the next piece starts from no + 1 */
void en_note(int note, int vel);               /* keys played along (vel 0: off) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { PH_INTRO, PH_BODY, PH_END, PH_GAP };    /* a piece: its opening, its body, its close, the quiet after */
enum { ID_POST, ID_PHASE, ID_FLOAT, ID_SONG, ID_N };
#define EN_NSRC 8                              /* a note's source: loops 0..4 (song: 0 melody, 1 answers, 2 the
                                                * chords), 5 the bells, 6 the keys */
enum { SRC_BELL = 5, SRC_KEYS = 6 };
extern volatile uint8_t en_playing, en_phase, en_repeat_on;
extern volatile uint32_t en_track_no;          /* the piece playing (1, 2, ...) */
extern volatile uint32_t en_track_seed;        /* its seed: its title */
extern volatile uint32_t en_seed_base;         /* the player's seed (saved: the pieces to come) */
extern volatile uint32_t en_track_ms;          /* time into the piece */
extern volatile uint32_t en_track_len_ms;      /* about how long it will run */
extern volatile uint8_t en_key, en_mode;       /* its key: pitch class; its mode (en_mode_name) */
extern volatile uint8_t en_idiom, en_meter;    /* ID_*; beats a bar */
extern volatile uint8_t en_bpm;                /* its tempo */
extern volatile uint16_t en_chord_pcs;         /* the harmony now, as pitch classes (bit i) */
extern volatile uint8_t en_chord_root;         /* its root (pitch class) */
extern volatile uint8_t en_season;             /* the field's season, 0..3 */
extern volatile uint8_t en_src_inst[EN_NSRC];  /* each source's instrument (0xFF: none in this piece) */
extern volatile uint8_t en_src_live;           /* the sources playing in this section (bit i) */
extern volatile uint32_t en_field_w;           /* field events so far (a bird, a frog, a drip, a gust); */
extern volatile uint8_t en_field_kind;         /* the last one's kind: FK_* */
enum { FK_BIRD, FK_FROG, FK_DRIP, FK_GUST, FK_CRICKET, FK_N };
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock (the note log's times) */
extern volatile uint32_t en_notes_played;      /* notes struck since the start (tests) */
extern volatile uint32_t en_tracks_played;     /* pieces begun since the start (tests) */
extern volatile uint8_t en_voices;             /* voices sounding (tests: the polyphony) */

/* the note log, for the screen: each note struck, when, how hard, how fast it fades, its instrument and source.
 * A ring: en_log_w counts the notes ever logged; entry i is EN_LOG[i % EN_NLOG] */
#define EN_NLOG 128
typedef struct {
    uint32_t on;                               /* ms (en_now_ms) */
    uint16_t tau;                              /* its natural fade: ms to 1/e */
    uint8_t note, vel;                         /* MIDI note, 0..127 */
    uint8_t inst, src;
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a style's own settings (P_NSTYLE of them) */
int en_style_idiom(int i);
const char *en_idiom_name(int id);             /* "Postcard", "Phasing", ... */
const char *en_mode_name(int m);               /* "major", "Lydian", "minor", ... */
const char *en_inst_name(int i);               /* "E.Piano", "Marimba", ... */
const char *en_season_name(int s);             /* "Spring", ... */
void en_title(uint32_t seed, int idiom, char *buf);   /* a piece's title (lower case, 28 bytes) */
uint32_t en_track_rand(uint32_t base, uint32_t no);   /* piece no's seed from the player's */
float en_mix_gain(int v);                      /* a mix level's gain (0 at MIX_OFF) */

#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (bar, tick of 12 a beat, note, velocity 0..1, source * 16 +
 * instrument, length in ticks) and every harmony as it begins */
extern void (*en_dbg_note)(int bar, int tick, int note, float vel, int role, int dur_ticks);
extern void (*en_dbg_chord)(int bar, int tick, int root_pc, uint16_t pcs);
/* the harmonic fields, for the tests' consonance check: field i's chord k (pitch classes, absolute in C), its
 * pentatonic; the count */
int en_dbg_nfields(void);
int en_dbg_field(int i, uint16_t *chords, int *nch, uint16_t *pent);
#endif
