/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * AQUA GLASS: ashtonwallen, 2026 (from KANKYO) */
/* The instrument: endless early-2000s "digital calm", the music of a computer's welcome screen, a waiting-room
 * screen or a glossy screensaver. Each "piece" comes from a seed and is played in one of four forms, chosen by the
 * style (preset):
 *
 *   THEME    a short motif on electric piano, bell or flute over a slow progression, a bubbling arpeggio under
 *            it; an answer and a low figure join; a middle section lifts to a new key, then home; a held chord
 *   BUBBLES  arpeggios on the chord's own notes, in patterns of different lengths (five, six, seven steps) over one
 *            pulse, so they turn against each other; a low ostinato, a slow bell; they gather, lift, leave
 *   DRIFT    no pulse: bells and glass figures, each repeating at its own long period, over a soft pad
 *   SONG     a melody in two-bar phrases (A A' B A), the electric piano keeping the chords, an arpeggio in the
 *            B sections, the last verse lifted to a new key
 *
 * The motifs and melodies take their notes from a pentatonic chosen to sit on every chord of the piece's harmony
 * (so loops can overlap anyhow and stay consonant); the arpeggios take the chord's own notes. The pads voice the
 * chords (major sevenths, add9s, suspensions), a soft bass under them. A piece ends on its tonic chord, rings away;
 * a few seconds of quiet (the water goes on); the next.
 *
 *   VOICES  a clean FM electric piano, a glass mallet (modal), a bubble pluck (FM, a little rise in pitch as it
 *           starts), a glassy FM bell, struck glass (modal), an airy flute; pads: a soft digital saw, a glass pad
 *           (sine partials) or a breathy vocal pad (a formant that drifts); a sine bass
 *   WATER   by scene: a pool lapping, a fountain, an aquarium's bubbler, drips in a cistern tuned to the piece; soft
 *           interface clicks now and then. Its own level
 *   SPACE   a chorus on the keys and pads, a ping-pong echo, a four-line room; a leveller
 *
 * Mix: four part levels (MELODY, PAD, BUBBLES, WATER), off to +6 dB; off silences the part and its sends.
 *
 * Threads: en_render() runs in the audio interrupt. Everything else posts commands, which the render drains at the
 * start of a block; the state below marked (UI) is written by the render and only read elsewhere. Float only, no
 * libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13

/* instruments (the Keys knob picks one for the keys) */
enum { I_EP, I_MAL, I_BUB, I_BELL, I_GLASS, I_FLUTE, I_N };
/* the mix's parts */
enum { PT_MEL, PT_PAD, PT_BUB, PT_WATER, PT_KEYS, PT_N };
#define MIX_OFF (-30)                          /* a mix level at its bottom: off */

/* parameters: ranges in en_param_info(). The first nine are a style's own (each style keeps them as left); Length,
 * Keys and the mix are the player's (global) */
enum {
    P_TEMPO, P_DENSITY, P_TONE, P_ROOM,               /* the piece page */
    P_ECHO, P_CHORUS, P_CHANGE, P_SCENE,              /* the colour page */
    P_WIDTH,                                          /* the setup page (with Length, Keys) */
    P_LENGTH, P_KEYS,                                 /* how long a piece runs; the keys' instrument */
    P_MELODY, P_PAD, P_BUBBLES, P_WATER,              /* the mix page: dB, MIX_OFF .. 6 */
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
enum { ID_THEME, ID_BUBBLE, ID_DRIFT, ID_SONG, ID_N };
#define EN_NSRC 8                              /* a note's source: loops 0..4 (song: 0 melody, 1 answers, 2 the
                                                * chords, 4 the arpeggio), 5 the bells, 6 the keys */
enum { SRC_BELL = 5, SRC_KEYS = 6 };
enum { SC_POOL, SC_FOUNTAIN, SC_TANK, SC_DRIPS, SC_N };   /* the water's scenes */
extern volatile uint8_t en_playing, en_phase, en_repeat_on;
extern volatile uint32_t en_track_no;          /* the piece playing (1, 2, ...) */
extern volatile uint32_t en_track_seed;        /* its seed: its title */
extern volatile uint32_t en_seed_base;         /* the player's seed (saved: the pieces to come) */
extern volatile uint32_t en_track_ms;          /* time into the piece */
extern volatile uint32_t en_track_len_ms;      /* about how long it will run */
extern volatile uint8_t en_key, en_mode;       /* its key now (pitch class: a lift changes it); its mode */
extern volatile uint8_t en_home;               /* the key it began in (pitch class) */
extern volatile uint8_t en_idiom, en_meter;    /* ID_*; beats a bar */
extern volatile uint8_t en_bpm;                /* its tempo */
extern volatile uint16_t en_chord_pcs;         /* the harmony now, as pitch classes (bit i) */
extern volatile uint8_t en_chord_root;         /* its root (pitch class) */
extern volatile uint8_t en_scene;              /* the water's scene, SC_* */
extern volatile uint8_t en_src_inst[EN_NSRC];  /* each source's instrument (0xFF: none in this piece) */
extern volatile uint8_t en_src_live;           /* the sources playing in this section (bit i) */
extern volatile uint32_t en_field_w;           /* water events so far (a bubble, a drip, a click, a wave); */
extern volatile uint8_t en_field_kind;         /* the last one's kind: FK_* */
enum { FK_BUBBLE, FK_DRIP, FK_CLICK, FK_WAVE, FK_N };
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
const char *en_idiom_name(int id);             /* "Theme", "Bubbles", ... */
const char *en_mode_name(int m);               /* "major", "Lydian", "Dorian", ... */
const char *en_inst_name(int i);               /* "E.Piano", "Mallet", ... */
const char *en_scene_name(int s);              /* "Pool", ... */
void en_title(uint32_t seed, int idiom, char *buf);   /* a piece's title (lower case, 28 bytes) */
uint32_t en_track_rand(uint32_t base, uint32_t no);   /* piece no's seed from the player's */
float en_mix_gain(int v);                      /* a mix level's gain (0 at MIX_OFF) */

#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (bar, tick of 12 a beat from that bar's start, note, velocity 0..1,
 * source * 16 + instrument, length in ticks) and every harmony as it begins */
extern void (*en_dbg_note)(int bar, int tick, int note, float vel, int role, int dur_ticks);
extern void (*en_dbg_chord)(int bar, int tick, int root_pc, uint16_t pcs);
/* the harmonic fields, for the tests' consonance check: field i's chord k (pitch classes, absolute in C), its
 * pentatonic; the count */
int en_dbg_nfields(void);
int en_dbg_field(int i, uint16_t *chords, int *nch, uint16_t *pent);
#endif
