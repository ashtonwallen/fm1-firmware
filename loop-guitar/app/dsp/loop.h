/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LOOP GUITAR: ashtonwallen, 2026 */
/* The instrument: an electric guitar through two tape machines in a long echo loop. The guitar plays slow swelled
 * notes and short phrases; each note goes round the loop (several seconds), every pass a little darker, softer and
 * wobblier, so the layers gather into a chord and then thin out.
 *
 * A "piece" comes from a seed: a key, a mode and a journey of two or three harmonic fields (a chord's worth of notes
 * that all sound well together: maj9, 6/9, m11, 9sus, maj7#11 ...). Its form: the build (the guitarist lays down a
 * low note, a fifth, a colour, a figure, a pass at a time, each where the loop has room), the plateau (sung phrases
 * on top, softer into the loop; a slow shift to the next field, the old layers ridden down), the fade (one last
 * phrase, the loop let go), a little quiet, the next.
 *
 *   GUITAR  a plucked string (Karplus-Strong) with a pick or a volume swell, finger vibrato, an amp's drive and a
 *           speaker's roll-off
 *   LOOP    the two decks: one record head, a playback head a loop away, the playback fed back. Each pass through a
 *           tape's high cut and low cut, a soft saturation, the wow and flutter of the transport (accumulating, as
 *           the tape goes round again). Stored at a quarter of the rate, 16 bits
 *   DRONE   an optional low layer: the field's root and fifth, a soft FM tone
 *   TAPE    the hiss (in the room, and a little more on the tape each pass)
 *   ROOM    a four-line reverb
 *
 * Threads: en_render() runs in the audio interrupt. Everything else posts commands, which the render drains at
 * the start of a block; the state below marked (UI) is written by the render and only read elsewhere. Float only,
 * no libm: fastmath.h. */
#pragma once
#include <stdint.h>

#define EN_SR 44100.0f
#define EN_NSTYLES 13

/* parameters: ranges in en_param_info(). The first ten are a style's own (each style keeps them as left); Length
 * and the mix are the player's */
enum {
    P_PACE, P_SUSTAIN, P_LOOP, P_WEAR,                /* the loop page */
    P_SWELL, P_TONE, P_DRIVE, P_ROOM,                 /* the guitar page */
    P_VIBRATO, P_WIDTH,                               /* the setup page */
    P_LENGTH,                                         /* how long a piece runs (global) */
    P_MGTR, P_MLOOP, P_MDRONE, P_MTAPE,               /* the mix (global): 0 off, 70 as designed, 100 +6 dB */
    P_NPARAMS
};
#define P_NSTYLE P_LENGTH                      /* the ones a style keeps */
#define EN_MIX_UNITY 70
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
void en_play(int on);                          /* playing / resting (the loop let go; on again: the piece anew) */
void en_skip(void);                            /* a quick close and on to the next piece */
void en_repeat(int on);                        /* the piece plays on, no next one */
void en_track(uint32_t no, uint32_t seed);     /* where the player is: the next piece starts from no + 1 */
void en_note(int note, int vel);               /* keys played along (vel 0: off) */
void en_panic(void);                           /* everything quiet, now */

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);

/* state for the screen (UI) */
enum { PH_INTRO, PH_BODY, PH_END, PH_GAP };    /* a piece: its build, its plateau, its fade, the quiet after */
extern volatile uint8_t en_playing, en_phase, en_repeat_on;
extern volatile uint32_t en_track_no;          /* the piece playing (1, 2, ...) */
extern volatile uint32_t en_track_seed;        /* its seed: its title */
extern volatile uint32_t en_seed_base;         /* the player's seed (saved: the pieces to come) */
extern volatile uint32_t en_track_ms;          /* time into the piece */
extern volatile uint32_t en_track_len_ms;      /* about how long it will run */
extern volatile uint8_t en_key, en_mode;       /* its key: pitch class; its mode (en_mode_name) */
extern volatile uint8_t en_field;              /* the harmonic field now (en_field_name) */
extern volatile uint16_t en_chord_pcs;         /* its notes, as pitch classes (bit i) */
extern volatile uint8_t en_chord_root;         /* its root (pitch class) */
extern volatile uint16_t en_loop_ms;           /* the loop's length now */
extern volatile uint16_t en_loop_pos;          /* where the tape is in the loop: 0..65535 */
extern volatile uint16_t en_pass;              /* passes round the loop since the piece began */
extern volatile float en_loop_lg;              /* the loop's gain so far: a natural log, going down pass by pass */
extern volatile float en_loop_level;           /* how full the loop is: its output, 0..1 */
extern volatile float en_gtr_level;            /* the guitar now, 0..1 */
extern volatile float en_vu_l, en_vu_r;        /* the output, 0..1 */
extern volatile uint32_t en_now_ms;            /* the engine's clock (the note log's times) */
extern volatile uint32_t en_notes_played;      /* notes played since the start (tests) */
extern volatile uint32_t en_tracks_played;     /* pieces begun since the start (tests) */
extern volatile uint8_t en_voices;             /* strings sounding (tests: the polyphony) */

/* the note log, for the screen: each note played, when, where on the loop, how loud into it. A ring: en_log_w
 * counts the notes ever logged; entry i is EN_LOG[i % EN_NLOG] */
#define EN_NLOG 192
typedef struct {
    uint32_t on;                               /* ms (en_now_ms) */
    float lg;                                  /* en_loop_lg then: how much it has faded since is lg now - this */
    uint16_t pos;                              /* where on the loop it went (en_loop_pos then) */
    uint16_t dur;                              /* how long it sounds, ms */
    uint8_t note, lvl;                         /* MIDI note; its level into the loop, 0..255 */
    uint8_t piece;                             /* the piece's number, low byte (an older piece's loop is gone) */
    uint8_t rsv;
} en_logn_t;
extern volatile en_logn_t EN_LOG[EN_NLOG];
extern volatile uint32_t en_log_w;

/* the pure parts, for the screen and the tests */
const char *en_style_name(int i);
void en_style_recipe(int i, int16_t *par);     /* a style's own settings (P_NSTYLE of them) */
const char *en_mode_name(int m);               /* "major", "Dorian", "Lydian", "minor", "Mixolydian" */
void en_field_name(int field, int root_pc, char *buf);   /* "Cmaj9", "F#m11", "Bb6/9" (12 bytes) */
void en_title(uint32_t seed, char *buf);       /* a piece's title (lower case, 28 bytes) */
uint32_t en_track_rand(uint32_t base, uint32_t no);   /* piece no's seed from the player's */

enum { R_LOW, R_MID, R_HIGH, R_LEAD, R_PLAYER };   /* a note's part in the piece */
#ifdef EN_HOST
/* the tests' ear: every note as it is scheduled (pass, half-slot, note, velocity 0..1, role, length in half-slots)
 * and every field as it begins */
extern void (*en_dbg_note)(int pass, int half, int note, float vel, int role, int dur_half);
extern void (*en_dbg_field)(int pass, int field, int root_pc, uint16_t pcs);
extern volatile float en_dbg_fb;               /* the loop's feedback now */
#endif
