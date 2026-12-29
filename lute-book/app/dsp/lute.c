/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LUTE BOOK: ashtonwallen, 2026 */
/* The instrument (lute.h). One compilation unit, -O2. The command queue, the render's shape and the room are
 * AMB-1's by way of FELT PIANO, and the plucked string began as NYLON GUITAR's; the lute, its left hand, the divisions and
 * the book are LUTE BOOK's own. */
#include "lute.h"
#include "fastmath.h"

#if defined EN_HOST || defined PLAT_HOST
#define EN_POOL
#else
#define EN_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")
#define NA(a) (int)(sizeof a / sizeof a[0])

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B"};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Tempo", 40, 140, 60},  {"Division", 0, 100, 45}, {"Tone", 0, 100, 45},  {"Breath", 0, 100, 50},
    {"Dynamics", 0, 100, 55}, {"Graces", 0, 100, 35}, {"Ring", 0, 100, 55}, {"Roll", 0, 100, 40},
    {"Courses", 0, 100, 50},    {"Width", 0, 100, 50},   {"Length", 0, 4, 1},
    {"Treble", 0, 36, EN_MIX_0DB}, {"Inner", 0, 36, EN_MIX_0DB}, {"Bass", 0, 36, EN_MIX_0DB},
    {"Room", 0, 36, EN_MIX_0DB},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }
static const uint8_t LEN_MIN[5] = {2, 3, 4, 6, 8};

static char *put_u(char *b, uint32_t v)
{
    char t[12];
    int n = 0;
    do {
        t[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v);
    while (n)
        *b++ = t[--n];
    *b = 0;
    return b;
}
static char *put_s(char *b, const char *s)
{
    while ((*b = *s++))
        b++;
    return b;
}

void en_param_text(int i, int v, char *buf)
{
    if (i == P_LENGTH)
        put_s(put_u(buf, LEN_MIN[v < 0 ? 0 : v > 4 ? 4 : v]), " min");
    else if (i >= P_MEL && i <= P_ROOM) {        /* a mix level: Off, or dB */
        if (v <= 0)
            put_s(buf, "Off");
        else if (v == EN_MIX_0DB)
            put_s(buf, "0 dB");
        else {
            char *e = buf;
            *e++ = v > EN_MIX_0DB ? '+' : '-';
            put_s(put_u(e, (uint32_t)(v > EN_MIX_0DB ? v - EN_MIX_0DB : EN_MIX_0DB - v)), " dB");
        }
    } else if (i == P_COURSE && v <= 0)          /* single strings: no pairs, no octaves */
        put_s(buf, "Single");
    else if ((i == P_DENSITY || i == P_GRACE || i == P_ROLL) && v <= 0)
        put_s(buf, "Off");
    else
        put_u(buf, (uint32_t)(v < 0 ? 0 : v));
}

/* -------------------------------------------------------------- chords --- */
/* the chord types: their notes (semitones above the root, bit i) and their symbols */
enum { T_MAJ, T_MIN, T_7, T_M7, T_MAJ7, T_6, T_M6, T_DIM7, T_HDIM, T_SUS4, T_DIM, T_N };
static const struct {
    const char *sym;
    uint16_t iv;
} CT[T_N] = {
    {"", 0x091},     {"m", 0x089},    {"7", 0x491},    {"m7", 0x489},  {"maj7", 0x891}, {"6", 0x291},
    {"m6", 0x289},   {"dim7", 0x249}, {"m7b5", 0x449}, {"sus4", 0x0A1}, {"dim", 0x049},
};

volatile uint8_t en_spell;                       /* the key's way of naming notes: 0 as EN_NOTE_NAME, 1 sharps, 2 flats */
static const char *note_sp(int p)
{
    static const char *const SH[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"},
                             *const FL[12] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
    p = (p % 12 + 12) % 12;
    return en_spell == 1 ? SH[p] : en_spell == 2 ? FL[p] : EN_NOTE_NAME[p];
}
void en_chord_name(int root, int type, int bass, char *b)
{
    char *e = put_s(b, note_sp(root));
    e = put_s(e, CT[(unsigned)type < T_N ? type : 0].sym);
    if (bass >= 0 && bass < 12 && bass != root % 12) {
        *e++ = '/';
        put_s(e, note_sp(bass));
    }
}

/* -------------------------------------------------------------- the book --- */
typedef struct {
    uint16_t off, soff;                          /* its notes (BNOTE) and harmonies (BSLOT) */
    uint16_t v[5];                               /* where each voice begins, from off; the end */
    uint8_t ns, bars, beats, idiom, minor;
    char sec;                                    /* its place: the strain's letter; a ground's descant */
} strain_t;
typedef struct {
    uint8_t d, root, type, inv;
    uint16_t scale;
} slot_t;
#include "book.h"

/* ------------------------------------------------------------- styles --- */
/* the user's ten (Tempo Division Tone Breath, Dynamics Graces Ring Roll, Courses Width) and the style's own: its kind,
 * mode, beats a bar (0 either), the lute's size (semitones from one in G), the keys it likes (bits of KOFF), the
 * room's size, and flags */
typedef struct {
    const char *name;
    int8_t v[P_NSTYLE];
    uint8_t idiom, minor, beats;
    int8_t lute;
    uint8_t keys, room, fl;
} style_t;
enum { SF_BROKEN = 1, SF_DOT = 2, SF_BASS = 4, SF_THREE = 8, SF_G1 = 16, SF_G2 = 32, SF_G3 = 64 };
/* the keys: where the final sits from G on the lute (G, A, F, E, D, C) */
static const int8_t KOFF[6] = {0, 2, -2, -3, -5, -7};
#define KG 1
#define KA 2
#define KF 4
#define KE 8
#define KD 16
#define KC 32
static const style_t STYLES[EN_NSTYLES] = {
    /*                   Tem Div Ton Bre  Dyn Gra Rng Rol  Cou Wid   kind      min bts lute keys          room flags */
    {"Walnut Ribs",     {70, 45, 40, 55, 50, 40, 55, 45, 50, 50}, ID_PAVANE,   1, 4,  0, KG | KD | KF,     45, 0},
    {"Linenfold",       {82, 35, 45, 45, 50, 25, 60, 25, 45, 55}, ID_FANTASIA, 1, 4,  0, KG | KD | KF,     50, 0},
    {"Slashed Sleeves", {122, 45, 60, 30, 65, 35, 40, 35, 60, 50}, ID_GALLIARD, 0, 3, 2, KG | KF | KD,     40, SF_DOT},
    {"Blotted Line",    {88, 30, 35, 65, 50, 45, 65, 30, 40, 50}, ID_SONG,     1, 3,  0, KG | KD | KF,     45, SF_BROKEN},
    {"Worn Stair",      {86, 60, 45, 45, 55, 30, 50, 35, 55, 55}, ID_GROUND,   1, 4,  0, KG | KD | KF,     50, SF_G1 | SF_BASS},
    {"Pewter Spoon",    {108, 45, 55, 35, 55, 30, 45, 25, 50, 50}, ID_ALMAIN,  0, 4,  2, KG | KF | KD,     35, 0},
    {"Figwood Pegs",    {58, 30, 25, 70, 45, 35, 75, 60, 60, 45}, ID_PAVANE,   1, 4, -5, KG | KF,          60, SF_THREE},
    {"Goose Quill",     {90, 40, 50, 45, 50, 30, 55, 25, 45, 55}, ID_FANTASIA, 0, 4,  0, KG | KF | KD,     50, 0},
    {"Rushlight",       {112, 40, 45, 35, 60, 30, 45, 30, 50, 50}, ID_GALLIARD, 1, 3, 0, KG | KD | KF,     40, 0},
    {"Barley Loaf",     {96, 60, 55, 40, 55, 30, 50, 30, 55, 55}, ID_GROUND,   0, 4,  0, KG | KF | KD,     45, SF_G1 | SF_G2 | SF_BASS},
    {"Lavender Press",  {80, 30, 35, 60, 45, 45, 65, 30, 40, 50}, ID_SONG,     0, 0,  2, KG | KF | KD,     45, SF_BROKEN | SF_THREE},
    {"Oak Settle",      {100, 45, 45, 40, 55, 35, 45, 30, 50, 50}, ID_ALMAIN,  1, 4, -2, KG | KD | KF,     40, 0},
    {"Quince Paste",    {92, 65, 50, 45, 60, 30, 50, 40, 55, 55}, ID_GROUND,   1, 3,  0, KG | KD | KF,     50, SF_G2 | SF_G3},
    {"Candle Stub",     {64, 40, 35, 60, 45, 40, 65, 50, 45, 50}, ID_PAVANE,   0, 4,  0, KG | KF | KD,     55, 0},
};
static const style_t *sty(int i) { return &STYLES[(i % EN_NSTYLES + EN_NSTYLES) % EN_NSTYLES]; }
const char *en_style_name(int i) { return sty(i)->name; }
int en_style_idiom(int i) { return sty(i)->idiom; }
void en_style_recipe(int i, int16_t *par)
{
    int k;
    for (k = 0; k < P_NSTYLE; k++)
        par[k] = sty(i)->v[k];
}
static const char *const IDIOM_NAME[ID_N] = {"Pavane", "Galliard", "Almain", "Fantasia", "Ground", "Song"};
const char *en_idiom_name(int id) { return IDIOM_NAME[(unsigned)id < ID_N ? id : 0]; }

/* -------------------------------------------------------------- titles --- */
static const char *const T_WHO[] = {
    "chandler", "glover", "cooper", "wheelwright", "saddler", "bookbinder", "fletcher", "weaver", "clockmaker",
    "joiner", "potter", "thatcher", "falconer", "ferryman", "miller", "apothecary", "beekeeper", "lacemaker",
    "scrivener", "tiler", "hatter", "bell founder", "sexton", "mapmaker"};
static const char *const T_ADJ[] = {
    "plain", "sober", "gentle", "crooked", "honest", "second", "quiet", "merry", "patient", "borrowed", "hopeful",
    "grave", "small", "idle", "constant", "winter", "homely", "tender"};
static const char *const T_NOUN[] = {
    "orchard", "staircase", "herb bed", "long table", "south window", "empty chair", "wool basket", "linen chest",
    "barley field", "mill race", "blue door", "nutwood", "chimney", "pear tree", "sundial", "bridle path",
    "dovecote", "inkhorn"};

uint32_t en_track_rand(uint32_t base, uint32_t no)
{
    uint32_t h = base ^ (no * 0x9E3779B9u);
    h ^= h >> 16;
    h *= 0x7FEB352Du;
    h ^= h >> 15;
    h *= 0x846CA68Bu;
    h ^= h >> 16;
    return h ? h : 1u;
}

void en_title(uint32_t seed, int idiom, char *b)
{
    uint32_t h = en_track_rand(seed, 77u);
    const char *w0 = T_WHO[h % (uint32_t)NA(T_WHO)], *a = T_ADJ[(h >> 8) % (uint32_t)NA(T_ADJ)];
    const char *n = T_NOUN[(h >> 16) % (uint32_t)NA(T_NOUN)];
    static const char *const ID[ID_N] = {"pavane", "galliard", "almain", "fantasia", "ground", "song"};
    const char *w = ID[(unsigned)idiom < ID_N ? idiom : 0];
    switch ((h >> 24) % 3u) {
    case 0: put_s(put_s(put_s(put_s(b, "the "), w0), "'s "), w); break;
    case 1: put_s(put_s(put_s(put_s(b, "the "), a), " "), w); break;
    default: put_s(put_s(b, "the "), n); break;
    }
}

/* ------------------------------------------------------------ commands --- */
enum { C_SET, C_STYLE, C_PLAY, C_SKIP, C_REPEAT, C_TRACK_NO, C_TRACK_SEED_HI, C_TRACK_SEED_LO, C_NOTE, C_PANIC };
#define QN 64u
static uint32_t q[QN];
static volatile uint32_t q_w, q_r;
static void post(uint32_t c, int a, int b)
{
    uint32_t w = q_w;
    if (w - q_r >= QN)
        return;
    q[w % QN] = c << 24 | ((uint32_t)a & 0xFFu) << 16 | ((uint32_t)b & 0xFFFFu);
    BARRIER();
    q_w = w + 1;
}
void en_set(int p, int v) { post(C_SET, p, v); }
void en_style(int i) { post(C_STYLE, i, 0); }
void en_play(int on) { post(C_PLAY, on, 0); }
void en_skip(void) { post(C_SKIP, 0, 0); }
void en_repeat(int on) { post(C_REPEAT, on, 0); }
void en_note(int note, int vel) { post(C_NOTE, note, vel); }
void en_panic(void) { post(C_PANIC, 0, 0); }
void en_track(uint32_t no, uint32_t seed)
{
    post(C_TRACK_SEED_HI, 0, (int)(seed >> 16));
    post(C_TRACK_SEED_LO, 0, (int)(seed & 0xFFFFu));
    post(C_TRACK_NO, (int)(no >> 16 & 0xFFu), (int)(no & 0xFFFFu));
}

/* -------------------------------------------------------------- state --- */
volatile uint8_t en_playing, en_phase, en_repeat_on, en_key, en_minor, en_idiom, en_meter = 4, en_bpm = 60;
volatile int8_t en_pitch;
volatile uint16_t en_bar;
volatile uint8_t en_section = 'I', en_pass, en_npass;
volatile uint32_t en_track_no, en_track_seed, en_seed_base = 0x4C555445u, en_track_ms, en_track_len_ms;
volatile uint16_t en_chord_pcs;
volatile uint8_t en_voices;
volatile float en_vu_l, en_vu_r;
volatile float en_part_peak[4];
volatile uint32_t en_now_ms, en_notes_played, en_tracks_played;
volatile en_logn_t EN_LOG[EN_NLOG];
volatile uint32_t en_log_w;
volatile en_chl_t EN_CHL[EN_NCH];
volatile uint32_t en_ch_w;
#ifdef EN_HOST
void (*en_dbg_note)(int bar, int tick, int voice, int note, int dur, float vel, int course, int fret);
void (*en_dbg_chord)(int bar, int tick, int root_pc, int type, uint16_t scale);
int en_dbg_cut, en_dbg_drop, en_dbg_seg, en_dbg_fast, en_dbg_thin, en_dbg_wide;
#endif

static int16_t par[P_NPARAMS];
static int style_i;
static uint32_t rng = 0x9E3779B9u, nrng = 0x2545F491u, trng = 1u;
static uint32_t ms_rem, pstart;                  /* pstart: the piece's start on the clock */

static inline uint32_t xs(uint32_t *s)          /* Marsaglia's xorshift (13, 17, 5) */
{
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}
static float frand(void) { return (float)(xs(&rng) >> 8) * (1.0f / 16777216.0f); }
static float trand(void) { return (float)(xs(&trng) >> 8) * (1.0f / 16777216.0f); }   /* the piece's own */
static int tirand(int n) { return n > 0 ? (int)((xs(&trng) >> 8) % (uint32_t)n) : 0; }
static inline float noise(void) { return (float)(int32_t)xs(&nrng) * (1.0f / 2147483648.0f); }
static float pf(int p) { return (float)par[p] * 0.01f; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int iabs(int v) { return v < 0 ? -v : v; }

static inline float mtof(float n) { return 440.0f * fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }
static inline float tau(float sec) { return fm_expf(-1.0f / (sec * EN_SR)); }
static inline float onepole(float fc) { return 1.0f - fm_expf(-FM_TWO_PI * fc / EN_SR); }
/* ------------------------------------------------------------ the courses --- */
/* A course is one or two gut strings: each a delay line a period long, read between samples, through a one-pole loss
 * filter, the loop's gain setting the fundamental's ring. The second string is a hair off the first, or an octave
 * above it in the basses. A fingertip fills both with the string's shape as it lets go: a triangle peaking where it
 * was plucked, rounded by the flesh. Each voice is a course sounding; a new note on a course stops what it rang. */
#define NV 14
#define DL 1024
#define BLK 256
#define NCO 9                                    /* the courses: six on the neck, three basses below; NCO: the keys */
static const uint8_t OPEN[NCO] = {67, 62, 57, 53, 48, 43, 41, 38, 36};
static const uint8_t TOPF[NCO] = {12, 12, 10, 9, 8, 7, 3, 4, 0};   /* how far up each one is stopped */
enum { F_SLUR = 1, F_NOLOG = 2, F_THUMB = 4, F_LAST = 8 };
typedef struct {
    float len[2], len_t[2], glide;               /* the lines' lengths, where they go to, how fast (a share a sample) */
    float c[2], g[2], lp[2];                     /* the loss filters (1 - pole), the loops' gains, their states */
    float gl, gr, amp, amp2;
    float lvl;
    int32_t gate;                                /* samples the note is held; < 0 held by the player; 0 let go */
    uint32_t log, age;
    uint16_t w;
    uint8_t on, str, fret, note, part, player, damped, two;
} gv_t;
static gv_t gv[NV];
static float gdl[NV][2][DL] EN_POOL;
static uint32_t gv_clock;
static int lute_p;                               /* the lute: semitones from one in G */
static float seg_tone;                           /* the hand nearer the bridge (+) or the rose (-), a strain at a time */

static void log_off(gv_t *v)
{
    if (en_log_w - v->log <= EN_NLOG && EN_LOG[v->log % EN_NLOG].off == 0u)
        EN_LOG[v->log % EN_NLOG].off = en_now_ms ? en_now_ms : 1u;
}
/* a course stopped: the loops' gain down (t s to 1/e), the tone darker */
static void damp(gv_t *v, float t)
{
    int k;
    for (k = 0; k < 2; k++) {
        float x = fm_expf(-v->len[k] / (t * EN_SR));
        if (x < v->g[k])
            v->g[k] = x;
        v->c[k] *= 0.75f;
    }
    if (!v->damped)
        log_off(v);
    v->damped = 1;
    v->gate = 0;
}

/* the loss filter's pole for a pitch (k: how fast the highs go), its gain and phase delay at the fundamental */
static void loss(float f0, float k, float *c_out, float *gain_out, float *pd_out)
{
    float r = k / f0, a = ((2.0f * r + 1.0f) - fm_sqrtf(4.0f * r + 1.0f)) / (2.0f * r), w = FM_TWO_PI * f0 / EN_SR;
    float cw = fm_cosf(w), sw = fm_sinf(w), den = 1.0f - a * cw, x;
    *c_out = 1.0f - a;
    *gain_out = (1.0f - a) / fm_sqrtf(1.0f - 2.0f * a * cw + a * a);
    x = a * sw / den;                            /* atan(x) / w: the filter's delay at f0 */
    *pd_out = (x - x * x * x * (1.0f / 3.0f) + x * x * x * x * x * 0.2f) / w;
}

static uint8_t log_bar_t;                        /* (the next note's place in the tablature) */
static uint16_t log_bar;
static void voice_log(gv_t *v, float vel, float t60)
{
    volatile en_logn_t *l = &EN_LOG[en_log_w % EN_NLOG];
    l->on = en_now_ms ? en_now_ms : 1u;
    l->off = 0u;
    l->tau = (uint16_t)fm_minf(t60 * (1000.0f / 6.9078f), 60000.0f);
    l->note = v->note;
    l->vel = (uint8_t)(fm_clampf(vel, 0.0f, 1.0f) * 127.0f);
    l->str = v->str;
    l->fret = v->fret;
    l->part = v->part;
    l->bar = log_bar;
    l->tick = log_bar_t;
    v->log = en_log_w;
    BARRIER();
    en_log_w = en_log_w + 1u;
}

static float ring_t60(int note) { return fm_clampf(4.6f * fm_exp2f(-((float)(note - lute_p) - 38.0f) * (1.0f / 25.0f)), 1.1f, 6.0f); }

/* a voice's strings set to a pitch: lengths, loss, gain */
static void tune(gv_t *v, int note, float t60, float len[2])
{
    int k;
    float tone = pf(P_TONE) + seg_tone, det = 1.0f + (0.0004f + 0.0022f * pf(P_COURSE));
    for (k = 0; k < 2; k++) {
        float f0 = mtof((float)note) * (k ? (v->two == 2 ? 2.0f * 1.0008f : det) : 1.0f), hg, pd;
        loss(f0, (v->str >= 5 && v->str < NCO ? 42.0f : 62.0f) * (1.3f - 0.6f * tone), &v->c[k], &hg, &pd);
        len[k] = fm_clampf(EN_SR / f0 - pd, 4.0f, (float)(DL - 4));
        v->g[k] = fm_expf(-6.9078f / (t60 * (k && v->two == 2 ? 0.7f : 1.0f) * f0)) / hg;
    }
}

/* a note on course str (NCO: the keys), sounding pitch note */
static void pluck(int str, int note, int fret, float vel, int32_t gate, int part, int flags)
{
    gv_t *v = 0;
    int i, k;
    float t60 = ring_t60(note), lo = 1e9f, tone = fm_clampf(pf(P_TONE) + seg_tone, 0.0f, 1.0f);
    if (str < NCO && (flags & F_SLUR)) {         /* the same course, a left-hand finger moving: no new pluck */
        gv_t *best = 0;
        for (i = 0; i < NV; i++)
            if (gv[i].on && !gv[i].player && gv[i].str == str && !gv[i].damped && (!best || gv[i].age > best->age))
                best = &gv[i];
        if (best) {
            tune(best, note, t60, best->len_t);
            best->glide = 1.0f / (0.004f * EN_SR);
            best->gate = gate;
            best->note = (uint8_t)note;
            best->fret = (uint8_t)fret;
            best->part = (uint8_t)part;
            best->amp *= 0.97f;
            if (!(flags & F_NOLOG)) {
                log_off(best);
                voice_log(best, vel, t60);
            }
            en_notes_played++;
            return;
        }
    }
    for (i = 0; i < NV; i++)                     /* the course plucked again: what it rang, stopped by the finger */
        if (gv[i].on && ((str < NCO && !gv[i].player && gv[i].str == str) || (str >= NCO && gv[i].player &&
                                                                                gv[i].note == note)) && !gv[i].damped)
            damp(&gv[i], 0.012f);
    for (i = 0; i < NV; i++)
        if (!gv[i].on) {
            v = &gv[i];
            break;
        }
    if (!v)                                      /* else the quietest (stopped ones first) */
        for (i = 0; i < NV; i++) {
            float l = gv[i].lvl * (gv[i].damped ? 0.3f : 1.0f) * (gv[i].player ? 4.0f : 1.0f);
            if (l < lo) {
                lo = l;
                v = &gv[i];
            }
        }
    if (v->on && !v->damped)
        log_off(v);
    vel = fm_clampf(vel, 0.02f, 1.0f);
    v->str = (uint8_t)(str < NCO ? str : NCO);
    /* the first course is a single string, the next three pairs at the unison, the basses have an octave string */
    v->two = (uint8_t)(str >= NCO ? (note - lute_p >= 62 ? 0 : note - lute_p >= 48 ? 1 : 2) : str == 0 ? 0 : str <= 3 ? 1 : 2);
    if (par[P_COURSE] <= 0)
        v->two = 0;
    tune(v, note, t60, v->len);
    v->len_t[0] = v->len[0], v->len_t[1] = v->len[1];
    v->glide = 0.0f;
    v->lp[0] = v->lp[1] = 0.0f;
    for (k = 0; k < (v->two ? 2 : 1); k++) {     /* the pluck: where (nearer the bridge brighter), the flesh's rounding */
        int n = (int)v->len[k] + 2, j;
        uint16_t w = v->w;
        float *d = gdl[v - gv][k], s = 0.0f, mean = 0.0f, pk = 0.0f;
        float beta = (flags & F_THUMB ? 0.2f : 0.15f) - 0.07f * tone + 0.015f * frand() + 0.02f * (float)k;
        float fc = (1100.0f + 3600.0f * tone + 3300.0f * vel) * (flags & F_THUMB ? 0.72f : 1.0f) * (k && v->two == 2 ? 1.3f : 1.0f);
        float cs = onepole(fm_minf(fc, 14000.0f)), edge = 0.3f + 0.45f * tone, nz = (0.03f + 0.07f * tone) * vel, s2 = 0.0f;
        if (n > DL - 2)
            n = DL - 2;
        for (j = 0; j < n; j++) {
            float x = ((float)j + 0.5f) / (float)n, tri = x < beta ? x / beta : (1.0f - x) / (1.0f - beta);
            tri += ((x < beta ? 1.0f : 0.0f) - tri) * edge + nz * noise();   /* (the pull at the bridge: a pulse) */
            s += (tri - s) * cs;
            s2 += (s - s2) * fm_minf(cs * 2.2f, 1.0f);
            d[(uint16_t)(w - n + j) & (DL - 1)] = s2;
            mean += s2;
        }
        mean /= (float)n;
        for (j = 0; j < n; j++) {
            float *p = &d[(uint16_t)(w - n + j) & (DL - 1)];
            *p -= mean;
            pk = fm_maxf(pk, fm_fabsf(*p));
        }
        for (j = 0; j < n; j++)
            d[(uint16_t)(w - n + j) & (DL - 1)] /= pk > 1e-6f ? pk : 1.0f;
    }
    v->amp = (0.05f + 0.95f * fm_powf(vel, 1.4f)) * (1.0f - 0.2f * fm_clampf(((float)(note - lute_p) - 64.0f) / 20.0f, 0.0f, 1.0f));
    if (v->two)
        v->amp *= 0.72f;
    v->amp2 = v->two == 2 ? 0.3f + 0.35f * pf(P_COURSE) : 0.95f;
    {                                            /* where it sits: the basses a little left, the trebles right */
        float p = fm_clampf(((float)(note - lute_p) - 57.0f) * (1.0f / 30.0f), -0.45f, 0.45f) * (0.3f + 1.4f * pf(P_WIDTH));
        v->gl = 0.62f * (1.0f - p);
        v->gr = 0.62f * (1.0f + p);
    }
    v->lvl = 1.0f;
    v->gate = gate;
    v->note = (uint8_t)note;
    v->fret = (uint8_t)(fret < 0 ? 0 : fret);
    v->on = 1;
    v->player = (uint8_t)(str >= NCO);
    v->part = (uint8_t)part;
    v->damped = 0;
    v->age = gv_clock++;
    if (!(flags & F_NOLOG))
        voice_log(v, vel, t60);
    en_notes_played++;
}
static void key_off_player(int note)
{
    int i;
    for (i = 0; i < NV; i++)
        if (gv[i].on && gv[i].player && gv[i].note == note && gv[i].gate < 0)
            damp(&gv[i], 0.12f);
}

/* the open basses ringing in sympathy: a line each, fed by the lute */
#define NSY 4
static float sy_d[NSY][DL] EN_POOL;
static float sy_len[NSY], sy_g[NSY], sy_c[NSY], sy_lp[NSY];
static uint16_t sy_w[NSY];
static void sym_tune(void)
{
    static const uint8_t C[NSY] = {5, 6, 7, 8};
    int s, k;
    for (s = 0; s < NSY; s++) {
        float f0 = mtof((float)(OPEN[C[s]] + lute_p)), cc, hg, pd;
        loss(f0, 260.0f, &cc, &hg, &pd);
        sy_len[s] = fm_clampf(EN_SR / f0 - pd, 4.0f, (float)(DL - 4));
        sy_c[s] = cc;
        sy_g[s] = fm_expf(-6.9078f / (2.6f * f0)) / hg;
        sy_lp[s] = 0.0f;
        for (k = 0; k < DL; k++)
            sy_d[s][k] = 0.0f;
    }
}

/* -------------------------------------------------------------- spaces --- */
/* the room: four delay lines, a Householder mix, damped; three diffusers before */
#define RV0 1361
#define RV1 1693
#define RV2 2087
#define RV3 2423
#define AP0 223
#define AP1 337
#define AP2 479
static float rv_buf[RV0 + RV1 + RV2 + RV3 + AP0 + AP1 + AP2] EN_POOL;
static float *rv_d[4], *ap_d[3];
static const int RV_N[4] = {RV0, RV1, RV2, RV3}, AP_N[3] = {AP0, AP1, AP2};
static int rv_p[4], ap_p[3];
static float rv_lp[4];
/* -------------------------------------------------------- the sequence --- */
#define NEV 160
enum { E_NOTE, E_CHORD, E_LIFT };
typedef struct {
    int32_t wait, gate;
    float vel;
    uint16_t pcs, bar;
    uint8_t type, note, used, role, str, fret, flags, tick;
    uint8_t root, ctype, bass;
} ev_t;
static ev_t evq[NEV];
static int ev_n;

static ev_t *sched(int type, int32_t wait)
{
    int i;
    for (i = 0; i < NEV; i++)
        if (!evq[i].used) {
            ev_t *e = &evq[i];
            e->used = 1;
            e->type = (uint8_t)type;
            e->wait = wait < 0 ? 0 : wait;
            e->flags = 0;
            ev_n++;
            return e;
        }
    return 0;
}

/* ------------------------------------------------------------ the piece --- */
/* a piece is a row of strains, each played one way: how much the treble is divided (0 as written, 1 quavers, 2 with
 * semiquavers, 3 running), or the bass; the inner voices broken off the beat; three voices; softly */
typedef struct {
    uint8_t st, divs, divb, fl;
    uint32_t seed;
} seg_t;
enum { SG_BROKEN = 1, SG_DOT = 2, SG_THREE = 4, SG_SOFT = 8, SG_INTRO = 16, SG_LAST = 32, SG_BRIGHT = 64 };
#define NSEG 48
static seg_t seg[NSEG];
static struct {
    int idiom, minor, koff, rsize, beats, tbar;  /* tbar: sixteenths a bar */
    float spt;                                   /* samples a sixteenth */
    int nseg, sg, bar, seg0;                     /* the strain now, the bar in it (next), its first bar in the piece */
    int nbars, pbar;
    float drift;
    int pic;
} pc;
/* the strain as it is played now: its voices' notes on the lute, its harmonies */
#define VN 208
typedef struct {
    uint8_t t, d, p, f;                          /* f: a figure's note, its place in the beat */
} vn_t;
static vn_t vo[4][VN];
static int nvo[4];
static uint8_t gr[4][161];                       /* each voice's pitch at each sixteenth (as written; then as played) */
static slot_t sl[48];
static uint8_t slt[48];
static int nsl, seg_len;
static const strain_t *cur;

static uint16_t rot(uint16_t iv, int r)
{
    uint32_t m = (uint32_t)iv << ((r % 12 + 12) % 12);
    return (uint16_t)((m | m >> 12) & 0xFFFu);
}
static const uint8_t STYPE[4] = {T_MAJ, T_MIN, T_DIM, T_SUS4};
static int slot_i(int t)
{
    int i = nsl - 1;
    while (i > 0 && slt[i] > t)
        i--;
    return i;
}
static uint16_t slot_pcs(int i) { return rot(CT[STYPE[sl[i].type & 3]].iv, sl[i].root); }   /* above the final */
static int rel(int p) { return ((p - 7 - pc.koff) % 12 + 12) % 12; }                      /* a pitch above the final */
static int in_chord(int p, int t) { return slot_pcs(slot_i(t)) >> rel(p) & 1; }
/* k steps along the scale at t */
static int step(int p, int k, int t)
{
    uint16_t sc = sl[slot_i(t)].scale;
    int dir = k < 0 ? -1 : 1;
    for (k = iabs(k); k; k--)
        do
            p += dir;
        while (!(sc >> rel(p) & 1));
    return p;
}
static int steps_to(int p, int q, int t)         /* how many steps from p to q (the nearest at or before it) */
{
    int k = 0, dir = q < p ? -1 : 1;
    while (p != q && iabs(k) < 12) {
        int n = step(p, dir, t);
        if ((dir > 0 && n > q) || (dir < 0 && n < q))
            return k + dir;                      /* (altered in between: one more step) */
        p = n;
        k += dir;
    }
    return k;
}

/* the diminutions: for each interval to the next note (a step up, a third down ...) the ways a beat may be filled on
 * the way there, in steps from the first note. Two notes a beat, and four */
#define NFG 4
#define X4 {99, 0, 0, 0}
#define X2 {99, 0}
static const int8_t FG4[8][NFG][4] = {           /* upwards; mirrored for downwards */
    {{0, 1, 2, 1}, {0, -1, -2, -1}, {0, -1, 0, 1}, {0, 1, 0, -1}},
    {{0, -2, -1, 0}, {0, 1, -1, 0}, {0, 2, 1, 0}, X4},
    {{0, -1, 0, 1}, {0, 1, 2, 1}, {0, 1, 0, 1}, X4},
    {{0, 2, 1, 2}, {0, 0, 1, 2}, {0, 1, 2, 4}, X4},
    {{0, 1, 2, 3}, {0, 2, 4, 3}, X4, X4},
    {{0, 2, 3, 4}, {0, 1, 2, 4}, X4, X4},
    {{0, 2, 4, 5}, {0, 1, 3, 5}, X4, X4},
    {{0, 4, 5, 6}, {0, 2, 4, 6}, X4, X4},
};
static const int8_t FG2[8][NFG][2] = {
    {{0, 1}, {0, -1}, {0, -2}, {0, 2}},
    {{0, -2}, {0, 2}, X2, X2},
    {{0, 1}, {0, 1}, X2, X2},
    {{0, 2}, {0, 1}, X2, X2},
    {{0, 2}, {0, 3}, X2, X2},
    {{0, 4}, {0, 2}, X2, X2},
    {{0, 5}, {0, 4}, X2, X2},
    {{0, 4}, {0, 6}, X2, X2},
};
/* three: a quaver and two semiquavers */
static const int8_t FG3[8][2][3] = {
    {{0, 1, 0}, {0, -1, 0}}, {{0, -1, 0}, {0, 2, 1}}, {{0, 0, 1}, {0, -1, 1}}, {{0, 1, 2}, {0, 1, 2}},
    {{0, 2, 3}, {0, 1, 2}}, {{0, 2, 4}, {0, 3, 4}}, {{0, 4, 5}, {0, 2, 4}}, {{0, 5, 6}, {0, 4, 6}},
};
static int perfect(int a, int b)
{
    int i = iabs(a - b) % 12;
    return i == 0 || i == 7;
}
/* going from p0 (at t - 1) to p1 (at t) in voice v: consecutive fifths or octaves with another voice? */
static int par58(int v, int p0, int p1, int t)
{
    int w;
    if (p0 == p1)
        return 0;
    for (w = 0; w < 4; w++) {
        int q0 = gr[w][t - 1], q1 = gr[w][t];
        if (w == v || !q0 || !q1 || q0 == q1)
            continue;
        if (perfect(p0, q0) && iabs(p0 - q0) % 12 == iabs(p1 - q1) % 12)
            return 1;
    }
    return 0;
}
static int room_for(int v, int p, int t)         /* a voice's pitch at t: between its neighbours, on the lute */
{
    int w;
    if (p > 79 || p < 36 || p == 37 || (v == 0 && p < 60 + (pc.koff < -4 ? pc.koff : 0)))
        return 0;
    for (w = 0; w < 4; w++) {
        int q = gr[w][t];
        if (w == v || !q)
            continue;
        if ((w < v && p >= q) || (w > v && p <= q))
            return 0;
    }
    return 1;
}
static int clash(int v, int p, int t)            /* a semitone's rub (or its octaves) against a voice sounding */
{
    int w;
    for (w = 0; w < 4; w++) {
        int q = gr[w][t], i;
        if (w == v || !q)
            continue;
        i = iabs(p - q) % 12;
        if (i == 1 || i == 11)
            return 1;
    }
    return 0;
}

static vn_t *putn(vn_t *o, int *n, int t, int d, int p, int f)
{
    if (*n < VN) {
        o[*n].t = (uint8_t)t, o[*n].d = (uint8_t)d, o[*n].p = (uint8_t)p, o[*n].f = (uint8_t)f;
        (*n)++;
    }
    return &o[*n - 1];
}
static uint32_t sh(uint32_t s, uint32_t x) { return en_track_rand(s, x + 1u); }

/* a beat filled from p to np with cnt notes (2, 3: a quaver first, 4), du the shortest; the first figure (from r on) that keeps every rule:
 * notes outside the chord only by step, no rub on a long note, no crossing, no parallels into the next beat */
static int figure(int v, int p, int np, int t, int cnt, int du, uint32_t r, int *out)
{
    int k = steps_to(p, np, t), a = iabs(k), i, j;
    if (a > 7)
        return 0;
    for (i = 0; i < NFG; i++) {
        const int8_t *f = cnt == 4 ? FG4[a][(i + (int)(r % NFG)) % NFG] : cnt == 3 ? FG3[a][(i + (int)(r % NFG)) % 2] :
                          FG2[a][(i + (int)(r % NFG)) % NFG];
        int ok = f[0] != 99;
        out[0] = p;
        for (j = 1; ok && j < cnt; j++)
            out[j] = f[j] ? step(p, k < 0 ? -f[j] : f[j], t) : p;
        for (j = 1; ok && j < cnt; j++) {
            int tt = t + (cnt == 3 ? j + 1 : j * du), nx = j + 1 < cnt ? out[j + 1] : np;
            if (!room_for(v, out[j], tt) || (du >= 2 && clash(v, out[j], tt)))
                ok = 0;
            if (!in_chord(out[j], tt) && (iabs(out[j] - out[j - 1]) > 2 || iabs(nx - out[j]) > 2 || nx == out[j]))
                ok = 0;
            if (iabs(out[j] - out[j - 1]) == 6 || iabs(nx - out[j]) == 6)
                ok = 0;
            if (gr[0][tt] && par58(v, out[j - 1], out[j], tt))
                ok = 0;
        }
        if (ok && par58(v, out[cnt - 1], np, t + 4))
            ok = 0;
        if (ok && t + 4 < seg_len && !in_chord(np, t + 4) && iabs(np - out[cnt - 1]) > 2)
            ok = 0;
        if (ok)
            return 1;
    }
    return 0;
}

/* voice v of the strain divided: long notes broken into beats on notes of the chord, the beats filled with figures.
 * The same interval takes the same figure through half a strain, so the divisions keep to a subject */
static void divide(int v, int level, uint32_t seed, int dot, int nextp)
{
    static vn_t src[VN];
    static const uint8_t B1[4][4] = {{1, 1, 1, 1}, {1, 1, 0, 1}, {0, 1, 1, 1}, {1, 0, 1, 1}};
    static const uint8_t B2[4][4] = {{2, 1, 2, 1}, {1, 2, 1, 2}, {2, 2, 1, 1}, {1, 1, 2, 2}};
    static const uint8_t B3[4][4] = {{2, 2, 2, 2}, {2, 2, 2, 1}, {1, 2, 2, 2}, {2, 2, 2, 2}};
    int i, n = nvo[v], m = 0, lastbar = seg_len - pc.tbar;
    for (i = 0; i < n; i++)
        src[i] = vo[v][i];
    for (i = 0; i < n; i++) {
        vn_t s = src[i];
        int np = i + 1 < n ? src[i + 1].p : nextp, t = s.t, end = s.t + s.d, p = s.p;
        if (!p || (!np && s.d < 8) || (s.t & 1)) {
            putn(vo[v], &m, s.t, s.d, p, 0);
            continue;
        }
        while (t < end) {
            int left = end - t, si = slot_i(t), beat = t % pc.tbar / 4, tgt, d4 = left < 4 ? left : 4, out[4], lv, got = 0;
            uint32_t h = sh(seed, (uint32_t)(t / (pc.tbar * 4)) * 64u);
            const uint8_t *pat = (level == 1 ? B1 : level == 2 ? B2 : B3)[sh(seed, 900u + (uint32_t)(t / (pc.tbar * 2))) % 4u];
            lv = pat[beat & 3];
            if (t & 3)                           /* (off the beat: as it is) */
                lv = 0, d4 = left < (4 - (t & 3)) ? left : 4 - (t & 3);
            if (sl[si].type == 3)                /* the suspension holds */
                lv = 0;
            if (t >= lastbar)                    /* the strain's last bar: the note stands, then a link to the next */
                lv = t - lastbar < pc.tbar / 2 || !nextp ? 0 : level == 1 ? 1 : 2;
            if (d4 == 2 && !(t & 3 & 1) && level >= 2 && left == 2 && np && sl[si].type != 3 && t < lastbar) {
                int k = steps_to(p, np, t), q = iabs(k) == 2 ? step(p, k / 2, t) : 0;   /* a quaver filled by step */
                if (q && room_for(v, q, t + 1) && !par58(v, q, np, t + 2) && (h >> (t / 2 % 16) & 1u)) {
                    putn(vo[v], &m, t, 1, p, 0);
                    putn(vo[v], &m, t + 1, 1, q, 1);
                    t += 2;
                    continue;
                }
            }
            /* the cadence: the leading note shaken on its way up */
            if (v == 0 && lv && d4 == 4 && rel(p) == 11 && np && rel(np) == 0 && end - s.t >= 4 && t == s.t) {
                int up = p + 1, dn = step(p, -1, t);
                if (s.d == 8 && room_for(v, dn, t + 5)) {
                    putn(vo[v], &m, t, 1, p, 0), putn(vo[v], &m, t + 1, 1, up, 1), putn(vo[v], &m, t + 2, 1, p, 2);
                    putn(vo[v], &m, t + 3, 1, up, 3), putn(vo[v], &m, t + 4, 1, p, 0), putn(vo[v], &m, t + 5, 1, dn, 1);
                    putn(vo[v], &m, t + 6, 2, p, 2);
                    t += 8;
                    continue;
                }
                if (s.d == 4) {
                    putn(vo[v], &m, t, 1, p, 0), putn(vo[v], &m, t + 1, 1, up, 1), putn(vo[v], &m, t + 2, 2, p, 2);
                    t += 4;
                    continue;
                }
            }
            /* where the next beat goes: the next note, or on the way there a note of the chord then */
            tgt = np;
            if (left > 4) {
                int c, best = p, bc = 99, t1 = t + 4;
                for (c = p - 7; c <= p + 7; c++) {
                    int cost;
                    if (!in_chord(c, t1) || !room_for(v, c, t1) || clash(v, c, t1) || par58(v, p, c, t1))
                        continue;
                    if ((sl[slot_i(t1)].type == 3 || left < 8) && c != p)
                        continue;
                    if (left == 8 && np && (par58(v, c, np, end) || (end < seg_len && !in_chord(np, end) && iabs(c - np) > 2)))
                        continue;
                    cost = iabs(c - (p + np) / 2) + (c == p ? 3 : 0) + (int)((h >> ((c + 24) % 24)) & 3u) +
                           (iabs(c - np) > 7 ? 4 : 0);
                    if (v == 3 && rel(c) == sl[slot_i(t1)].root)
                        cost -= 2;
                    if (cost < bc)
                        bc = cost, best = c;
                }
                tgt = lv || t >= lastbar ? best : p;
                if (t < lastbar && !in_chord(p, t1))
                    tgt = best;
                if (t >= lastbar && lv == 0)
                    tgt = p;
                if (left == 8 && !lv && t < lastbar && np && par58(v, p, np, end))
                    tgt = best;
            }
            if (lv && d4 == 4 && tgt && in_chord(p, t)) {
                uint32_t r = sh(h, (uint32_t)(steps_to(p, tgt, t) + 32));
                if (lv == 2 && figure(v, p, tgt, t, 4, 1, r, out)) {
                    int j;
                    for (j = 0; j < 4; j++)
                        putn(vo[v], &m, t + j, 1, out[j], j);
                    got = 1;
                } else if (pc.spt > EN_SR * 0.115f && (r >> 9 & 1u) && figure(v, p, tgt, t, 3, 1, r, out)) {
                    putn(vo[v], &m, t, 2, out[0], 0);
                    putn(vo[v], &m, t + 2, 1, out[1], 2);
                    putn(vo[v], &m, t + 3, 1, out[2], 3);
                    got = 1;
                } else if (figure(v, p, tgt, t, 2, 2, r, out)) {
                    int a = dot && (beat + (int)(h >> 20 & 1u)) % 2 == 0 && in_chord(out[1], t + 3) ? 3 : 2;
                    if (a == 3 && (!room_for(v, out[1], t + 3)))
                        a = 2;
                    putn(vo[v], &m, t, a, out[0], 0);
                    putn(vo[v], &m, t + a, 4 - a, out[1], 2);
                    got = 1;
                }
            }
            if (!got) {                          /* as it is; a repeat of what is held joins it */
                if (m && t > s.t && vo[v][m - 1].p == p && vo[v][m - 1].t + vo[v][m - 1].d == t && vo[v][m - 1].d >= 4)
                    vo[v][m - 1].d = (uint8_t)(vo[v][m - 1].d + d4);
                else
                    putn(vo[v], &m, t, d4, p, 0);
                if (left > d4 && (t & 3))
                    tgt = p;
            }
            t += d4;
            if (t < end)
                p = tgt ? tgt : p;
        }
    }
    nvo[v] = m;
}

static void grid(void)                           /* gr[] from vo[] */
{
    int v, i, t;
    for (v = 0; v < 4; v++) {
        for (t = 0; t <= 160; t++)
            gr[v][t] = 0;
        for (i = 0; i < nvo[v]; i++)
            for (t = vo[v][i].t; t < vo[v][i].t + vo[v][i].d && t < 160; t++)
                gr[v][t] = vo[v][i].p;
    }
}
/* a bass lower than the lute goes: up an octave (E and E flat share a course; it is stopped, so both are there) */
static int fold(int p) { return p < 36 || p == 37 ? p + 12 : p; }

/* the bass line, its low notes up an octave; what leads to and from them by step goes with them, under the tenor */
static void fold_bass(int n)
{
    static vn_t s[VN];
    int i, j, k;
    for (i = 0; i < n; i++)
        vo[3][i].f = fold(vo[3][i].p) != vo[3][i].p;
    for (k = 0; k < 2; k++)
        for (j = 0; j < n; j++) {
            i = k ? n - 1 - j : j;
            if (vo[3][i].f)
                continue;
            if ((i && vo[3][i - 1].f && iabs(vo[3][i].p - vo[3][i - 1].p) <= 2) ||
                (i + 1 < n && vo[3][i + 1].f && iabs(vo[3][i].p - vo[3][i + 1].p) <= 2)) {
                int a, ok = 1;
                for (a = 0; a < nvo[2]; a++)
                    if (vo[2][a].t < vo[3][i].t + vo[3][i].d && vo[2][a].t + vo[2][a].d > vo[3][i].t &&
                        vo[2][a].p <= vo[3][i].p + 12)
                        ok = 0;
                vo[3][i].f = (uint8_t)ok;
            }
        }
    for (i = k = 0; i < n; i++) {                /* a passing note its line now jumps to or from: left out */
        vn_t q = s[i] = vo[3][i];
        int b1 = i && q.f != s[i - 1].f && iabs(q.p - s[i - 1].p) <= 2;
        int b2 = i + 1 < n && q.f != vo[3][i + 1].f && iabs(q.p - vo[3][i + 1].p) <= 2;
        if ((b1 || b2) && k && q.d <= 4 && q.t % pc.tbar && !in_chord(q.p, q.t) &&
            vo[3][k - 1].t + vo[3][k - 1].d == q.t) {
            vo[3][k - 1].d = (uint8_t)(vo[3][k - 1].d + q.d);
            continue;
        }
        if (!b2 && i && i + 1 < n && !in_chord(q.p, q.t) && q.d <= 4 && q.t + q.d == vo[3][i + 1].t &&
            q.f != s[i - 1].f && iabs(q.p - vo[3][i + 1].p) <= 2) {   /* (on the beat: its resolution at once) */
            if (slt[slot_i(q.t + q.d)] == q.t + q.d && k)
                vo[3][k - 1].d = (uint8_t)(vo[3][k - 1].d + q.d);   /* (the harmony comes later: the last note holds) */
            else
                vo[3][i + 1].t = q.t, vo[3][i + 1].d = (uint8_t)(vo[3][i + 1].d + q.d);
            continue;
        }
        q.p = (uint8_t)(q.p + 12 * q.f), q.f = 0;
        vo[3][k++] = q;
    }
    nvo[3] = k;
}

/* a strain's notes and harmonies as written, on this lute */
static void decode(int st)
{
    int v, i, t;
    cur = &STRAIN[st];
    nsl = cur->ns;
    for (i = 0, t = 0; i < nsl; i++) {
        sl[i] = BSLOT[cur->soff + i];
        slt[i] = (uint8_t)t;
        t += sl[i].d;
    }
    seg_len = t;
    for (v = 0; v < 4; v++) {
        int n = 0;
        for (i = cur->v[v], t = 0; i < cur->v[v + 1]; i++) {
            const uint8_t *q = BNOTE[cur->off + i];
            if (q[0])
                putn(vo[v], &n, t, q[1], q[0] + pc.koff, 0);
            t += q[1];
        }
        nvo[v] = n;
    }
    fold_bass(nvo[3]);
}

/* a bar before the piece: the first chord touched, then as the seed has it nothing more, a run in quavers up or down to
 * the first note, or the chord opened from the bass up */
static void prelude(uint32_t seed)
{
    static strain_t one;
    int p[4], v, i, k, np = nvo[0] && !vo[0][0].t ? vo[0][0].p : 0, way = (int)(sh(seed, 1u) % 7u), st, m = 0, b;
    for (v = 0; v < 4; v++)
        p[v] = nvo[v] && !vo[v][0].t ? vo[v][0].p : 0;
    if (!p[0] || !p[3] || sl[0].root) {          /* (one voice begins: the chord of the key) */
        b = fold(43 + pc.koff);
        sl[0].root = 0, sl[0].type = (uint8_t)(pc.minor ? 1 : 0);
        p[3] = b, p[2] = b + 7, p[1] = b + 12, p[0] = b + (pc.minor ? 15 : 16);
        if (p[0] < 58)
            p[2] = b + 12, p[1] = p[0], p[0] = b + 19;
    }
    one = *cur;
    one.bars = 1;
    cur = &one;
    nsl = 1, slt[0] = 0, seg_len = pc.tbar;
    for (v = 0; v < 4; v++) {
        nvo[v] = 0;
        if (p[v] && !(v == 2 && p[2] == p[1]))
            putn(vo[v], &nvo[v], 0, pc.tbar, p[v], 0);
    }
    if (way >= 2 && way <= 5 && np) {            /* the run: by step to the strain's first note, or in the chord */
        int n, q[8], dir = way & 1 ? 1 : -1, two = (int)(sh(seed, 2u) & 1u);
        st = pc.tbar - (two ? 8 : 4) - (pc.tbar == 16 && (sh(seed, 3u) & 1u) ? 4 : 0);
        n = (pc.tbar - st) / 2;
        for (i = n - 1, k = np; i >= 0 && i < 8; i--)
            do
                q[i] = k = step(k, dir, 0);
            while (way >= 4 && !in_chord(k, 0));
        while (n > 1 && !in_chord(q[0], 0)) {    /* (it begins in the chord) */
            for (i = 1; i < n; i++)
                q[i - 1] = q[i];
            n--, st += 2;
        }
        if (n > 1 && n <= 8 && q[0] <= 77 && q[0] > p[3] + 4 && iabs(q[0] - p[0]) <= 12) {
            for (v = 0; v < 3; v++)
                if (nvo[v])
                    vo[v][0].d = (uint8_t)st;
            m = 1;
            for (i = 0; i < n; i++)
                putn(vo[0], &m, st + 2 * i, 2, q[i], (i & 1) * 2);
            nvo[0] = m;
        }
    } else if (way == 6) {                       /* opened: a note a quaver, or a crotchet in the slower pieces */
        int g = pc.tbar == 16 && (sh(seed, 4u) & 1u) ? 4 : 2;
        for (v = 2, i = 0; v >= 0; v--)
            if (nvo[v]) {
                i += g;
                vo[v][0].t = (uint8_t)i, vo[v][0].d = (uint8_t)(pc.tbar - i);
            }
    }
}

static void load_seg(void)
{
    const seg_t *g = &seg[pc.sg];
    int v, i, np = 0, nb = 0;
    if (pc.sg + 1 < pc.nseg) {                   /* where the next strain begins: this one leads there */
        decode(seg[pc.sg + 1].st);
        np = nvo[0] && !vo[0][0].t ? vo[0][0].p : 0;
        nb = nvo[3] && !vo[3][0].t ? vo[3][0].p : 0;
    }
    decode(g->st);
    if (g->fl & SG_INTRO) {
        prelude(g->seed);
        grid();
        en_section = 'I';
        en_pass = (uint8_t)(pc.sg + 1);
        seg_tone = 0.0f;
        return;
    }
    if (g->fl & SG_THREE) {                      /* three voices: the tenor out, but where it has the chord's third */
        int n = 0;
        for (i = 0; i < nvo[2]; i++) {
            int s = slot_i(vo[2][i].t), th = (sl[s].root + (sl[s].type == 0 ? 4 : sl[s].type == 3 ? 5 : 3)) % 12;
            if (rel(vo[2][i].p) == th || vo[2][i].t >= seg_len - pc.tbar)
                vo[2][n++] = vo[2][i];
        }
        nvo[2] = n;
    }
    grid();
    if (g->divs)
        divide(0, g->divs, g->seed, (g->fl & SG_DOT) != 0, np);
    grid();
    if (g->divb)
        divide(3, g->divb, g->seed ^ 0xB0B0u, 0, nb);
    else if (!g->divs && nb)                     /* a plain strain: the bass leads on */
    {
        int k = nvo[3] - 1, t0 = seg_len - pc.tbar;
        if (k >= 0 && vo[3][k].t <= t0 && vo[3][k].p && (sh(g->seed, 5u) & 3u)) {
            int out[4], p = vo[3][k].p, tt = seg_len - 4;
            if (iabs(steps_to(p, nb, tt)) <= 7 && figure(3, p, nb, tt, 2, 2, sh(g->seed, 6u), out) && out[1] != p) {
                vo[3][k].d = (uint8_t)(tt - vo[3][k].t);
                putn(vo[3], &nvo[3], tt, 2, out[0], 0);
                putn(vo[3], &nvo[3], tt + 2, 2, out[1], 2);
            }
        }
    }
    if (pc.pic && (g->fl & SG_LAST))             /* the last chord major */
        for (v = 0; v < 4; v++)
            for (i = 0; i < nvo[v]; i++)
                if (vo[v][i].t >= seg_len - pc.tbar && rel(vo[v][i].p) == 3)
                    vo[v][i].p++;
    grid();
    en_section = (uint8_t)cur->sec;
    en_pass = (uint8_t)(pc.sg + 1);
    seg_tone = g->fl & SG_BRIGHT ? 0.16f : g->fl & SG_SOFT ? -0.12f : 0.0f;
#ifdef EN_HOST
    en_dbg_seg = g->st;
#endif
}

/* the bar's time: samples from its start to a sixteenth, the bar slowing through (rit) */
static float bar_spt, bar_rit;
static int32_t at_tick(float t) { return (int32_t)((t + bar_rit * t * t / (2.0f * (float)pc.tbar)) * bar_spt); }
static int32_t ms_s(float ms) { return (int32_t)(ms * 44.1f); }

/* loudness: lo .. hi by Dynamics, x 0..1 the music's level here */
static float loud(float x)
{
    float d = pf(P_DYN), lo = 0.3f + 0.12f * (1.0f - d), hi = lo + 0.12f + 0.45f * d;
    return fm_clampf(lo + (hi - lo) * x, 0.05f, 1.0f) * (0.96f + 0.08f * frand());
}

/* ------------------------------------------------------- the left hand --- */
/* what each course holds: its pitch (0 free), the voice's, until which sixteenth of the piece */
static struct {
    uint8_t p, v, f;
    int32_t end;
} hd[NCO];
static int hand_at;                              /* the fret the hand is by */
typedef struct {
    int p, v, d, t;
    int co, fr;
} pn_t;
static int hand_cost, hand_best[4];
static void hand_try(pn_t *n, int cnt, int i, int cost, int lo, int hi, int32_t now, int used, int *pick)
{
    int c;
    if (cost >= hand_cost)
        return;
    if (i == cnt) {
        int l2 = lo, h2 = hi, held = 0;
        for (c = 0; c < NCO; c++)                /* what is held already: kept within the hand's reach, or let go */
            if (hd[c].p && hd[c].end > now && !(used >> c & 1)) {
                int f = hd[c].f, a, b;
                if (!f)
                    continue;
                a = f < l2 ? f : l2, b = f > h2 ? f : h2;
                if (b - a > 4 && l2 < 90)
                    cost += 6 + (int)(hd[c].end - now) * 2;
                else
                    l2 = a, h2 = b, held++;
            }
        if (l2 < 90)
            cost += (h2 - l2 >= 4 ? 5 : 0) + iabs(l2 - hand_at) / 2;
        if (cost < hand_cost) {
            hand_cost = cost;
            for (c = 0; c < cnt; c++)
                hand_best[c] = pick[c];
        }
        return;
    }
    for (c = 0; c < NCO; c++) {
        int f = n[i].p - OPEN[c], co = cost, l2 = lo, h2 = hi;
        if (f < 0 || f > TOPF[c] || used >> c & 1)
            continue;
        if (f) {
            l2 = f < lo ? f : lo, h2 = f > hi ? f : hi;
            if (h2 - l2 > 4)
                co += 60;
        }
        co += f > 7 ? (f - 7) * 2 + 3 : f / 3;
        if (hd[c].p && hd[c].end > now && hd[c].v != n[i].v)
            co += 5 + (int)(hd[c].end - now) * 2;
        pick[i] = c;
        hand_try(n, cnt, i + 1, co, l2, h2, now, used | 1 << c, pick);
    }
}
/* the notes that begin together, each put on a course; what the hand must leave to reach them, lifted */
static void hand(pn_t *n, int cnt, int32_t now, int32_t wait)
{
    int c, i, pick[4], lo = 99, hi = -1;
    hand_cost = 100000;
    hand_try(n, cnt, 0, 0, 99, -1, now, 0, pick);
    if (hand_cost >= 60 && cnt > 2)              /* out of reach: without an inner note another voice doubles */
        for (i = 0; i < cnt; i++)
            if (n[i].v == 1 || n[i].v == 2)
                for (c = 0; c < cnt; c++)
                    if (c != i && (n[c].p - n[i].p) % 12 == 0) {
                        pn_t m[4], x = n[i];
                        int j, k = 0;
                        for (j = 0; j < cnt; j++)
                            if (j != i)
                                m[k++] = n[j];
                        for (j = 0; j < k; j++)
                            n[j] = m[j];
                        n[k] = x;
                        n[k].co = -2;
#ifdef EN_HOST
                        en_dbg_thin++;
#endif
                        hand(n, k, now, wait);
                        return;
                    }
    if (hand_cost >= 100000) {
        for (i = 0; i < cnt; i++)
            n[i].co = -1;
        return;
    }
#ifdef EN_HOST
    en_dbg_wide += hand_cost >= 60;
#endif
    for (i = 0; i < cnt; i++) {
        n[i].co = hand_best[i];
        n[i].fr = n[i].p - OPEN[n[i].co];
        if (n[i].fr) {
            lo = n[i].fr < lo ? n[i].fr : lo;
            hi = n[i].fr > hi ? n[i].fr : hi;
        }
    }
    for (c = 0; c < NCO; c++) {
        int newc = 0;
        for (i = 0; i < cnt; i++)
            newc |= n[i].co == c;
        if (!hd[c].p || hd[c].end <= now)
            continue;
        if (newc) {
#ifdef EN_HOST
            for (i = 0; i < cnt; i++)
                if (n[i].co == c && n[i].v != hd[c].v && hd[c].end - now >= 2)
                    en_dbg_cut++;
#endif
            continue;
        }
        if (hd[c].f && lo < 90) {
            int a = hd[c].f < lo ? hd[c].f : lo, b = hd[c].f > hi ? hd[c].f : hi;
            if (b - a > 4) {
                ev_t *e = sched(E_LIFT, wait - ms_s(12.0f));
#ifdef EN_HOST
                en_dbg_cut += hd[c].end - now >= 2;
#endif
                if (e)
                    e->str = (uint8_t)c;
                hd[c].p = 0;
            } else
                lo = a, hi = b;
        }
    }
    if (lo < 90)
        hand_at = lo;
    for (i = 0; i < cnt; i++) {
        hd[n[i].co].p = (uint8_t)n[i].p;
        hd[n[i].co].v = (uint8_t)n[i].v;
        hd[n[i].co].f = (uint8_t)n[i].fr;
        hd[n[i].co].end = now + n[i].d;
    }
}

static void note_ev(int32_t wait, int32_t gate, const pn_t *n, int note, int fret, float vel, int flags, int tick)
{
    static const uint8_t PART[4] = {0, 1, 1, 2};
    ev_t *e = sched(E_NOTE, wait);
    if (!e)
        return;
    e->note = (uint8_t)(note + lute_p);
    e->vel = vel;
    e->gate = gate < 900 ? 900 : gate;
    e->role = PART[n->v];
    e->str = (uint8_t)n->co;
    e->fret = (uint8_t)fret;
    e->flags = (uint8_t)flags;
    e->tick = (uint8_t)tick;
    e->bar = (uint16_t)pc.pbar;
}

/* ------------------------------------------------------------- a bar --- */
static void play_bar(void)
{
    const seg_t *g = &seg[pc.sg];
    int b = pc.bar, t0 = b * pc.tbar, t1 = t0 + pc.tbar, t, v, i, last = b == cur->bars - 1, fin = last && (g->fl & SG_LAST);
    float br = pf(P_RUBATO), arch = b < 6 ? (float)b / 6.0f : 1.0f - (float)(b - 5) / (float)(cur->bars - 4);
    float base = g->fl & SG_SOFT ? 0.3f : 0.5f;
    if (g->divs >= 2)
        base += 0.05f;
    /* time: steady in the dances, breathing at the cadences */
    bar_spt = pc.spt * (1.0f + pc.drift) * (1.0f + br * (last ? 0.05f : b == 0 ? 0.02f : b == 4 ? 0.01f : -0.01f));
    bar_rit = b == cur->bars - 2 ? 0.1f * br : last ? 0.08f * br : 0.0f;
    if (g->fl & SG_LAST && b == cur->bars - 2)
        bar_rit = 0.16f + 0.24f * br;
    if (fin)
        bar_spt *= 1.2f + 0.2f * br, bar_rit = 0.1f;
    en_chord_pcs = en_chord_pcs;
    for (i = 0; i < nsl; i++)                    /* the harmonies */
        if (slt[i] >= t0 && slt[i] < t1) {
            ev_t *e;
            int ty = fin && pc.pic ? T_MAJ : STYPE[sl[i].type & 3], root = (7 + pc.koff + lute_p + sl[i].root + 24) % 12;
#ifdef EN_HOST
            if (en_dbg_chord)
                en_dbg_chord(pc.pbar, slt[i] - t0, root, ty, rot(sl[i].scale, 7 + pc.koff + lute_p + 24));
#endif
            if (i && sl[i].root == sl[i - 1].root && sl[i].type == sl[i - 1].type && slt[i] != t0)
                continue;
            if (!(e = sched(E_CHORD, at_tick((float)(slt[i] - t0)) - ms_s(10.0f))))
                continue;
            e->pcs = rot(CT[ty].iv, root);
            e->root = (uint8_t)root;
            e->ctype = (uint8_t)ty;
            {
                int bp = gr[3][slt[i]];
                e->bass = (uint8_t)(bp ? (bp + lute_p) % 12 : 0xFF);
            }
        }
    for (t = t0; t < t1; t++) {
        pn_t n[4];
        int cnt = 0, lowest = -1, order = 0, tt = t - t0, strong = tt == 0 ? 2 : tt % 8 == 0 ? 1 : 0, S = 0;
        int32_t w0 = at_tick((float)tt);
        for (v = 3; v >= 0; v--)
            for (i = 0; i < nvo[v]; i++) {
                const vn_t *q = &vo[v][i];
                int on = q->t, d = q->d;
                if (on > t)
                    break;
                if ((g->fl & SG_BROKEN) && !fin && (v == 1 || v == 2) && q->d >= 4 && !(on & 3) && gr[3][on] && gr[0][on] &&
                    (v == 2 || q->d >= 8)) {     /* broken: the inner voices after the bass, one by one */
                    int dl = v == 2 ? 2 : 4;
                    on += dl, d -= dl;
                }
                if (on != t || !q->p)
                    continue;
                if (v == 2 && gr[1][t] == q->p && gr[1][t])   /* two voices on one note: one course */
                    continue;
                if (v == 1 && gr[0][t] == q->p)
                    continue;
                if (g->divs >= 2 && (v == 1 || v == 2) && nvo[3] && gr[3][t] && t < seg_len - pc.tbar) {
                    int s = slot_i(t), iv = (rel(q->p) - sl[s].root + 12) % 12;
                    if (v == 2 && (iv == 0 || iv == 7) && t == slt[s])   /* under running divisions, a lighter chord */
                        continue;
                }
                n[cnt].p = q->p, n[cnt].v = v, n[cnt].d = d, n[cnt].t = t;
                if (v == 0)
                    S = 1;
                cnt++;
            }
        if (!cnt)
            continue;
        hand(n, cnt, (int32_t)pc.seg0 * pc.tbar + t, w0);
        (void)lowest;
        for (i = 0; i < cnt; i++) {              /* from the bass up, a roll as Roll and the moment ask */
            float x = base + 0.3f * arch + 0.1f * (float)strong, vel, sp;
            int32_t w, gate;
            int fl = n[i].v == 3 ? F_THUMB : 0, f = 0, k, grace = 0;
#ifdef EN_HOST
            if (n[i].co == -1) {
                en_dbg_drop++;
                if (en_dbg_note)
                    en_dbg_note(pc.pbar, tt, n[i].v, n[i].p, n[i].d, 0.0f, -1, -1);
                continue;
            }
#endif
            if (n[i].co < 0)
                continue;
            for (k = 0; k < nvo[n[i].v]; k++)
                if (vo[n[i].v][k].t == t)
                    f = vo[n[i].v][k].f;
            sp = pf(P_ROLL) * (cnt >= 3 ? (strong == 2 ? 34.0f : strong ? 20.0f : 9.0f) : 7.0f);
            if (fin && tt == 0)
                sp = 70.0f + 60.0f * pf(P_ROLL);
            w = w0 + ms_s(sp * (float)order) + ms_s((frand() * 2.0f - 1.0f) * 5.0f * br);
            order++;
            if (n[i].v == 0)
                x += 0.22f - (f & 1 ? 0.16f : f == 2 ? 0.05f : 0.0f);   /* the thumb's strong note, the finger's weak */
            else if (n[i].v == 3)
                x += (g->divb ? 0.22f : 0.08f) - (f & 1 ? 0.14f : f == 2 ? 0.04f : 0.0f);
            else
                x += (pc.idiom == ID_FANTASIA ? 0.1f : -0.12f) - (S ? 0.0f : 0.02f);
            vel = loud(fm_clampf(x, 0.0f, 1.0f));
            if (fin)
                vel *= 0.9f;
            gate = at_tick((float)(tt + n[i].d)) - w0;
            if (n[i].d <= 2 && gate > 600)
                gate -= 300;
            if (fin)
                gate = (int32_t)(EN_SR * 7.0f);
#ifdef EN_HOST
            if (en_dbg_note)
                en_dbg_note(pc.pbar, tt, n[i].v, n[i].p, n[i].d, vel, n[i].co, n[i].fr);
#endif
            /* a grace on a longer note of the treble: from the note above, or a quick shake of it, on one course */
            if (n[i].v == 0 && n[i].d >= 4 && !fin && in_chord(n[i].p, t) && trand() < pf(P_GRACE) * (strong ? 0.5f : 0.2f)) {
                int up = step(n[i].p, 1, t), uf = up - OPEN[n[i].co];
                if (uf <= TOPF[n[i].co] && up - n[i].p <= 2)
                    grace = trand() < 0.6f ? 1 : 2;
                if (grace == 1) {
                    note_ev(w, gate, &n[i], up, uf, vel * 0.95f, F_NOLOG, tt);
                    note_ev(w + ms_s(85.0f), gate - ms_s(85.0f), &n[i], n[i].p, n[i].fr, vel, F_SLUR, tt);
                } else if (grace == 2) {
                    note_ev(w, gate, &n[i], n[i].p, n[i].fr, vel, fl, tt);
                    note_ev(w + ms_s(70.0f), gate, &n[i], up, uf, vel, F_SLUR | F_NOLOG, tt);
                    note_ev(w + ms_s(135.0f), gate - ms_s(135.0f), &n[i], n[i].p, n[i].fr, vel, F_SLUR | F_NOLOG, tt);
                }
            }
            if (!grace)
                note_ev(w, gate, &n[i], n[i].p, n[i].fr, vel, fl, tt);
        }
    }
}

/* ----------------------------------------------------------- planning --- */
static int pool(int sec, int minor, int beats, uint8_t *out)   /* the book's strains of a kind (sec 0: any) */
{
    int i, n = 0;
    for (i = 0; i < NSTRAINS && n < 24; i++)
        if (STRAIN[i].idiom == pc.idiom && STRAIN[i].minor == minor && (!sec || STRAIN[i].sec == sec) &&
            (!beats || STRAIN[i].beats == beats))
            out[n++] = (uint8_t)i;
    return n;
}
static void shuffle(uint8_t *a, int n)
{
    int i;
    for (i = n - 1; i > 0; i--) {
        int j = tirand(i + 1);
        uint8_t x = a[i];
        a[i] = a[j], a[j] = x;
    }
}
static void add(int st, int divs, int divb, int fl)
{
    seg_t *g = &seg[pc.nseg];
    if (pc.nseg >= NSEG)
        return;
    g->st = (uint8_t)st;
    g->divs = (uint8_t)clampi(divs, 0, 3), g->divb = (uint8_t)clampi(divb, 0, 2);
    g->fl = (uint8_t)fl;
    g->seed = xs(&trng);
    pc.nseg++;
}
static void tempo_set(void)
{
    float bpm = (float)par[P_TEMPO];
    pc.spt = EN_SR * 60.0f / (bpm * 4.0f);
    en_bpm = (uint8_t)par[P_TEMPO];
}

/* which descants share a bass (their first harmonies): a ground's variations */
static void plan(void)
{
    const style_t *s = sty(style_i);
    uint8_t a[24], b[24], c[24];
    int na, nb, nc, i, k, bars = 0, want, beats = s->beats, dn = par[P_DENSITY], hi, mid, fl0 = 0;
    float barsec = (float)pc.spt * 4.0f / EN_SR;   /* (a beat's seconds) */
    pc.nseg = 0;
    if (!beats)
        beats = trand() < 0.5f ? 3 : 4;
    pc.beats = beats, pc.tbar = beats * 4;
    barsec *= (float)beats;
    want = (int)((float)LEN_MIN[clampi(par[P_LENGTH], 0, 4)] * 60.0f / (barsec * 8.0f) + 0.5f);   /* strains */
    if (want < 2)
        want = 2;
    /* how far the divisions go: by Division, and never faster than fingers do */
    mid = dn < 12 ? 0 : 1;
    hi = dn < 12 ? 0 : dn < 35 ? 1 : dn < 75 ? 2 : 3;
    if (pc.spt < EN_SR * 0.098f && hi > 1)
        hi = 1;
    if (s->fl & SF_DOT)
        fl0 |= SG_DOT;
    if (s->fl & SF_THREE)
        fl0 |= SG_THREE;
    switch (pc.idiom) {
    case ID_PAVANE:
    case ID_GALLIARD:
        na = pool('A', pc.minor, beats, a), nb = pool('B', pc.minor, beats, b), nc = pool('C', pc.minor, beats, c);
        shuffle(a, na), shuffle(b, nb), shuffle(c, nc);
        if (trand() < 0.6f)
            add(a[0], 0, 0, SG_INTRO);
        want = want / 6 < 1 ? 1 : (want + 2) / 6;
        for (i = 0; i < want; i++) {             /* AA BB CC, each repeat divided; round again, further */
            int A = a[(i / 2) % na], B = b[i % nb], C = c[i % nc], lift = i ? 1 : 0;
            if (i & 1)
                A = a[0];
            add(A, i ? mid : 0, 0, fl0);
            add(A, mid + (lift && hi > 1), 0, fl0);
            add(B, 0, 0, fl0 | (trand() < 0.5f ? SG_SOFT : 0));
            add(B, i ? hi : mid, 0, fl0);
            add(C, lift ? mid : 0, 0, fl0 | SG_BRIGHT);
            add(C, hi, 0, fl0);
        }
        break;
    case ID_ALMAIN:
        na = pool('A', pc.minor, beats, a), nb = pool('B', pc.minor, beats, b);
        shuffle(a, na), shuffle(b, nb);
        want = want / 4 < 1 ? 1 : (want + 1) / 4;
        if (trand() < 0.6f)
            add(a[0], 0, 0, SG_INTRO);
        for (i = 0; i < want; i++) {
            int A = a[i % na], B = b[i % nb];
            add(A, 0, 0, fl0);
            add(A, i >= na ? hi : mid, 0, fl0);
            add(B, 0, 0, fl0 | (trand() < 0.5f ? SG_SOFT : 0));
            add(B, i ? hi : mid, 0, fl0);
        }
        break;
    case ID_SONG:
        na = pool('A', pc.minor, beats, a), nb = pool('B', pc.minor, beats, b);
        shuffle(a, na), shuffle(b, nb);
        want = want / 4 < 2 ? 2 : (want + 1) / 4;
        if (s->fl & SF_BROKEN)
            fl0 |= SG_BROKEN;
        if (trand() < 0.8f)
            add(a[0], 0, 0, SG_INTRO);
        for (i = 0; i < want; i++) {             /* a verse: AABB; plain, fuller, divided, plain and soft */
            int f = i % 2 ? fl0 & ~(SG_BROKEN | SG_THREE) : fl0, d = i % 3 == 2 ? mid : 0;
            if (i == want - 1 && want > 2)
                d = 0, f = fl0;
            add(a[0], d, 0, f);
            add(a[0], i % 3 == 1 ? mid : d, 0, f | (trand() < 0.5f ? SG_SOFT : 0));
            add(b[0], d, 0, f);
            add(b[0], i == want - 1 && want > 2 ? 0 : mid, 0, f | (i == want - 1 ? SG_SOFT : 0));
        }
        break;
    case ID_GROUND: {
        uint8_t gA[16], gB[16];
        int ng = 0, kind[3], nk = 0, pairs = 0, w;
        for (k = 0; k < 3; k++)
            if (s->fl >> (4 + k) & 1)
                kind[nk++] = k;
        w = kind[tirand(nk)];
        for (i = 0; i < NSTRAINS; i++) {
            const strain_t *q = &STRAIN[i];
            if (q->idiom == ID_GROUND && q->minor == pc.minor && q->beats == beats) {
                int f = GROUND_ID[i - GROUND0];
                if (pc.minor ? (beats == 4 ? f == 0 : w == 1 ? f == 1 : f == 2) : f == (w == 0 ? 4 : 5))
                    gA[ng++] = (uint8_t)i;
                if (pc.minor && beats == 3 && w == 2 && f == 3)
                    gB[pairs++] = (uint8_t)i;
            }
        }
        if (pairs)
            want = (want + 1) / 2;
        if (want < 4)
            want = 4;
        if (want > 40 / (pairs ? 2 : 1))
            want = 40 / (pairs ? 2 : 1);
        k = tirand(ng);
        if (trand() < 0.65f)
            add(gA[k % ng], 0, 0, SG_INTRO);
        for (i = 0; i < want; i++) {             /* each descant plain, then divided; the bass has its turn */
            static const uint8_t WAY[8] = {0, 1, 2, 5, 3, 4, 1, 3};
            int way = i == 0 ? 0 : i == want - 1 ? 3 : WAY[i % 8], d = gA[(k + i / 2) % ng], j;
            for (j = 0; j < (pairs ? 2 : 1); j++) {
                int dd = j ? gB[(k + i / 2) % ng] : d;
                switch (way) {
                case 0: add(dd, 0, 0, fl0 | (i ? SG_SOFT : 0)); break;
                case 1: add(dd, mid, 0, fl0); break;
                case 2: add(dd, 0, 0, fl0 | SG_BROKEN | SG_SOFT); break;
                case 3: add(dd, hi, 0, fl0 | SG_BRIGHT); break;
                case 4: add(dd, mid, 0, fl0 | SG_DOT); break;
                default: add(dd, 0, s->fl & SF_BASS ? mid : 0, fl0 | SG_THREE); break;
                }
            }
        }
        break;
    }
    default:                                     /* points of imitation, each followed by a freer strain */
        na = pool('A', pc.minor, beats, a), nb = pool('B', pc.minor, beats, b);
        shuffle(a, na), shuffle(b, nb);
        if (want < 3)
            want = 3;
        if (trand() < 0.6f)
            add(a[0], 0, 0, SG_INTRO);
        for (i = 0; i < want; i++) {
            if (i & 1)
                add(b[(i / 2) % nb], i > 2 ? mid : 0, 0, i % 4 == 1 ? SG_SOFT : 0);
            else
                add(a[(i / 2) % na], i / 2 >= na ? mid : 0, 0, 0);
        }
        if (want > 3 && pc.nseg)
            seg[pc.nseg - 1].divs = (uint8_t)mid;
        break;
    }
    if (pc.nseg > 0)
        seg[pc.nseg - 1].fl |= SG_LAST;
    for (i = 0; i < pc.nseg; i++)
        bars += seg[i].fl & SG_INTRO ? 1 : STRAIN[seg[i].st].bars;
    pc.nbars = bars;
    en_npass = (uint8_t)pc.nseg;
    en_track_len_ms = (uint32_t)(barsec * 1000.0f * (float)bars * (1.0f + 0.02f * pf(P_RUBATO)));
}
#ifdef EN_HOST
const char *en_dbg_form(void)
{
    static char t[NSEG * 12];
    char *e = t;
    int i;
    *e = 0;
    for (i = 0; i < pc.nseg; i++) {
        e = put_u(put_s(e, i ? " " : ""), seg[i].st);
        *e++ = seg[i].fl & SG_INTRO ? 'i' : STRAIN[seg[i].st].sec;
        *e++ = (char)('0' + seg[i].divs);
        if (seg[i].divb)
            *e++ = 'b';
        if (seg[i].fl & SG_BROKEN)
            *e++ = '/';
        *e = 0;
    }
    return t;
}
#endif

static int pick_key(uint8_t mask)
{
    int i, n = 0, k;
    for (i = 0; i < 6; i++)
        n += mask >> i & 1;
    k = tirand(n);
    for (i = 0; i < 6; i++)
        if ((mask >> i & 1) && k-- == 0)
            return KOFF[i];
    return 0;
}

static void new_piece(void)
{
    uint32_t seed;
    const style_t *s = sty(style_i);
    int i;
    en_track_no++;
    seed = en_track_rand(en_seed_base, en_track_no);
    en_track_seed = seed;
    trng = seed ^ ((uint32_t)style_i * 0x9E3779B1u) ^ 0x5bd1e995u;   /* each style its own piece from the same seed */
    if (!trng)
        trng = 1u;
    for (i = 0; i < 4; i++)
        xs(&trng);
    __builtin_memset(&pc, 0, sizeof pc);
    __builtin_memset(hd, 0, sizeof hd);
    pc.idiom = s->idiom;
    pc.minor = s->minor;
    pc.rsize = s->room;
    pc.koff = pick_key(s->keys);
    lute_p = s->lute;
    pc.pic = pc.minor && pc.idiom != ID_SONG && trand() < 0.75f;
    tempo_set();
    plan();
    en_minor = (uint8_t)pc.minor;
    en_key = (uint8_t)((7 + pc.koff + lute_p + 24) % 12);
    {                                            /* the key signature: sharps, flats or none (C, A minor) */
        static const int8_t SIG[12] = {0, 7, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5};
        int sg = SIG[(en_key + (pc.minor ? 3 : 0)) % 12];
        en_spell = (uint8_t)(sg > 0 ? 1 : sg < 0 ? 2 : 0);
    }
    en_pitch = (int8_t)lute_p;
    en_idiom = (uint8_t)pc.idiom;
    en_meter = (uint8_t)pc.beats;
    hand_at = 1;
    en_track_ms = 0;
    pstart = en_now_ms;
    en_phase = PH_BODY;
    en_bar = 0;
    load_seg();
    pc.bar = 0;
    en_phase = seg[0].fl & SG_INTRO ? PH_INTRO : PH_BODY;
    pc.seg0 = 0;
    en_tracks_played++;
    sym_tune();
}

/* -------------------------------------------------------------- render --- */
static float bar_left;                           /* samples to the next bar */
static int gap_left, ring_left;                  /* the close's ringing, the quiet after: samples */
static float fade = 1.0f, fade_t = 1.0f, fade_rate;
static int skipping;

static void compose(void)
{
    if (pc.bar >= cur->bars) {                   /* the strain is over: the next, or the end */
        pc.seg0 += cur->bars;
        pc.sg++;
        if (en_repeat_on && pc.sg >= pc.nseg - 1)   /* repeat: round again, no close */
            pc.sg = seg[0].fl & SG_INTRO ? 1 : 0;
        if (pc.sg >= pc.nseg) {
            en_phase = PH_END;
            pc.sg = pc.nseg;
            ring_left = (int)(EN_SR * (3.0f + 2.0f * (float)pc.rsize * 0.01f));
            return;
        }
        en_phase = PH_BODY;
        load_seg();
        pc.bar = 0;
        __builtin_memset(hd, 0, sizeof hd);
        pc.drift = pf(P_RUBATO) * 0.02f * (trand() * 2.0f - 1.0f);   /* the tempo wanders a little */
    }
    en_bar = (uint16_t)pc.pbar;
    play_bar();
    bar_left += (float)at_tick((float)pc.tbar);
    pc.bar++;
    pc.pbar++;
}

static void body_set(void);
static void quiet(void)
{
    int i;
    for (i = 0; i < NV; i++)
        gv[i].on = 0;
    for (i = 0; i < NEV; i++)
        evq[i].used = 0;
    ev_n = 0;
}

static void play_on(int on)
{
    int i;
    if (on && !en_playing) {
        en_playing = 1;
    } else if (!on && en_playing) {              /* resting: nothing new; the strings stopped by the palm */
        en_playing = 0;
        for (i = 0; i < NEV; i++)
            evq[i].used = 0;
        ev_n = 0;
        for (i = 0; i < NV; i++)
            if (gv[i].on && !gv[i].player)
                damp(&gv[i], 0.25f);
        bar_left = 0.0f;
    }
}

static void drain(void)
{
    while (q_r != q_w) {
        uint32_t c = q[q_r % QN];
        int a = (int)(c >> 16 & 0xFFu), b = (int)(int16_t)(c & 0xFFFFu);
        uint32_t ub = c & 0xFFFFu;
        BARRIER();
        q_r++;
        switch (c >> 24) {
        case C_SET:
            if (a < P_NPARAMS) {
                const en_param_t *p = &PARAMS[a];
                par[a] = (int16_t)(b < p->lo ? p->lo : b > p->hi ? p->hi : b);
                if (a == P_TEMPO)
                    tempo_set();
            }
            break;
        case C_STYLE: style_i = a % EN_NSTYLES; break;
        case C_PLAY: play_on(a); break;
        case C_SKIP:
            if (en_phase != PH_GAP && !skipping) {
                skipping = 1;
                fade_t = 0.0f;
                fade_rate = 1.0f / (1.5f * EN_SR);
            }
            break;
        case C_REPEAT: en_repeat_on = (uint8_t)(a != 0); break;
        case C_TRACK_SEED_HI: en_seed_base = (en_seed_base & 0xFFFFu) | ub << 16; break;
        case C_TRACK_SEED_LO: en_seed_base = (en_seed_base & 0xFFFF0000u) | ub; break;
        case C_TRACK_NO:
            en_track_no = (uint32_t)a << 16 | ub;
            quiet();
            new_piece();
            body_set();
            bar_left = EN_SR * 0.5f;
            break;
        case C_NOTE:
            if (b > 0)
                pluck(NCO, a, 0, (float)b * (1.0f / 127.0f), -1, 3, 0);
            else
                key_off_player(a);
            break;
        case C_PANIC: quiet(); break;
        }
    }
}

static float bufl[BLK], bufr[BLK], bufm[BLK];
static float hp_l, hp_r, lev;
static float part_gs[4] = {1.0f, 1.0f, 1.0f, 1.0f}, room_gs = 1.0f;
static float vu_acc_l, vu_acc_r;
static uint32_t vu_n;
#define NBQ 5
static struct {                                  /* the body's resonances: band-pass biquads on the lute's sum */
    float b0, a1, a2, g, z1, z2;
} bq[NBQ];

static float mix_g(int p) { return par[p] <= 0 ? 0.0f : fm_db2lin((float)(par[p] - EN_MIX_0DB)); }

/* a light bowl: a small air mode, the thin top's low modes, and the slightly nasal ridge around 1 kHz; a larger lute's
 * all sit lower */
static void body_set(void)
{
    static const float F[NBQ] = {126.0f, 238.0f, 470.0f, 980.0f, 1750.0f}, Q[NBQ] = {4.0f, 6.0f, 5.0f, 2.6f, 2.0f};
    static const float G[NBQ] = {0.5f, 0.55f, 0.5f, 0.6f, 0.28f};
    float sc = fm_exp2f((float)lute_p * (1.0f / 16.0f));
    int i;
    for (i = 0; i < NBQ; i++) {
        float w = FM_TWO_PI * F[i] * sc / EN_SR, al = fm_sinf(w) / (2.0f * Q[i]), a0 = 1.0f + al;
        bq[i].b0 = al / a0;
        bq[i].a1 = -2.0f * fm_cosf(w) / a0;
        bq[i].a2 = (1.0f - al) / a0;
        bq[i].g = G[i];
    }
}

void en_init(void)
{
    int i;
    float *p = rv_buf;
    for (i = 0; i < P_NPARAMS; i++)
        par[i] = PARAMS[i].def;
    for (i = 0; i < 4; i++) {
        rv_d[i] = p;
        p += RV_N[i];
        rv_p[i] = 0;
        rv_lp[i] = 0.0f;
    }
    for (i = 0; i < 3; i++) {
        ap_d[i] = p;
        p += AP_N[i];
        ap_p[i] = 0;
    }
    for (i = 0; i < (int)(sizeof rv_buf / sizeof rv_buf[0]); i++)
        rv_buf[i] = 0.0f;
    for (i = 0; i < 4; i++) {
        part_gs[i] = 1.0f;
        en_part_peak[i] = 0.0f;
    }
    for (i = 0; i < NBQ; i++)
        bq[i].z1 = bq[i].z2 = 0.0f;
    for (i = 0; i < NV; i++) {
        int k;
        gv[i].on = 0;
        gv[i].w = 0;
        for (k = 0; k < DL; k++)
            gdl[i][0][k] = gdl[i][1][k] = 0.0f;
    }
    room_gs = 1.0f;
    hp_l = hp_r = lev = 0.0f;
    quiet();
    style_i = 0;
    skipping = 0;
    fade = fade_t = 1.0f;
    gap_left = ring_left = 0;
    en_track_no = 0;
    en_tracks_played = 0;
    en_notes_played = 0;
    en_ch_w = 0;
    new_piece();
    body_set();
    bar_left = EN_SR * 0.3f;
}

/* the strings: each voice's lines, its part's level ramped across the block; the open basses in sympathy; the body */
static void render_strings(uint32_t n)
{
    int i, p, s, k;
    uint32_t j;
    static const float TRIM[ID_N] = {1.06f, 0.92f, 0.92f, 1.24f, 1.02f, 1.1f};   /* each kind's level */
    const float lv = 0.29f, trim = TRIM[sty(style_i)->idiom % ID_N];
    float g1[4], tg[4], a = fm_minf((float)n / (0.03f * EN_SR), 1.0f), pk[4] = {0, 0, 0, 0};
    int voices = 0;
    float ring = pf(P_RING);
    tg[0] = mix_g(P_MEL), tg[1] = mix_g(P_ARP), tg[2] = mix_g(P_BASS), tg[3] = 1.0f;
    for (p = 0; p < 4; p++) {
        g1[p] = part_gs[p] + (tg[p] - part_gs[p]) * a;
        if (tg[p] == 0.0f && g1[p] < 1e-3f)
            g1[p] = 0.0f;
    }
    for (i = 0; i < NV; i++) {
        gv_t *v = &gv[i];
        float am, m = 0.0f;
        uint16_t w0 = v->w;
        if (!v->on)
            continue;
        voices++;
        am = v->amp * lv * (v->player ? 1.0f : trim);
        for (k = 0; k < (v->two ? 2 : 1); k++) {
            float *d = gdl[i][k], L = v->len[k], dL = 0.0f, lp = v->lp[k], c = v->c[k], g = v->g[k], gl, gr, dgl, dgr, mk = 0.0f;
            float ak = am * (k ? v->amp2 : 1.0f);
            uint16_t w = w0;
            if (v->glide != 0.0f)                /* a finger put down or lifted: the length goes there at once */
                dL = (v->len_t[k] - L) * fm_minf(v->glide, 1.0f / (float)n);
            gl = v->gl * ak * part_gs[v->part];
            gr = v->gr * ak * part_gs[v->part];
            dgl = (v->gl * ak * g1[v->part] - gl) / (float)n;
            dgr = (v->gr * ak * g1[v->part] - gr) / (float)n;
            for (j = 0; j < n; j++) {
                float rp = (float)w - L + (float)DL, fr, y;
                int32_t ip = (int32_t)rp;
                float xm, x0, x1, x2, t1, t2;
                fr = rp - (float)ip;             /* (cubic Lagrange: linear would dull the highs at every pass) */
                xm = d[(ip - 1) & (DL - 1)], x0 = d[ip & (DL - 1)], x1 = d[(ip + 1) & (DL - 1)], x2 = d[(ip + 2) & (DL - 1)];
                t1 = fr - 1.0f, t2 = fr - 2.0f;
                y = (fr + 1.0f) * (t1 * t2 * 0.5f * x0 - fr * t2 * 0.5f * x1 + fr * t1 * (1.0f / 6.0f) * x2) -
                    fr * t1 * t2 * (1.0f / 6.0f) * xm;
                lp += (y - lp) * c;
                d[w] = lp * g;
                w = (uint16_t)((w + 1u) & (DL - 1u));
                bufl[j] += y * gl;
                bufr[j] += y * gr;
                mk = fm_maxf(mk, fm_fabsf(y));
                gl += dgl, gr += dgr;
                L += dL;
            }
            v->len[k] = L;
            v->lp[k] = fm_flush(lp);
            m += mk * (k ? v->amp2 : 1.0f);
            v->w = w;
        }
        if (v->glide != 0.0f) {
            v->glide = fm_fabsf(v->len_t[0] - v->len[0]) < 0.01f ? 0.0f : v->glide;
            if (v->glide == 0.0f)
                v->len[0] = v->len_t[0], v->len[1] = v->len_t[1];
        }
        v->lvl = m * v->amp;
        {
            float l = m * v->amp * g1[v->part];
            if (l > pk[v->part])
                pk[v->part] = l;
        }
        if (v->gate > 0) {                       /* the note's time: the finger lifts; an open course rings on */
            v->gate -= (int32_t)n;
            if (v->gate <= 0)
                damp(v, v->fret > 0 ? 0.05f + 0.2f * ring : 0.12f + 0.7f * ring);
        }
        if (v->lvl < 6e-5f) {                    /* (-84 dB: gone) */
            v->on = 0;
            if (!v->damped)
                log_off(v);
        }
    }
    for (p = 0; p < 4; p++) {
        part_gs[p] = g1[p];
        en_part_peak[p] = fm_maxf(en_part_peak[p] * 0.98f, pk[p]);
    }
    en_voices = (uint8_t)voices;
    for (j = 0; j < n; j++)                      /* (the buffers are empty before the strings) */
        bufm[j] = bufl[j] + bufr[j];
    for (s = 0; s < NSY; s++) {                  /* the open basses in sympathy */
        float *d = sy_d[s], L = sy_len[s], lp = sy_lp[s], c = sy_c[s], g = sy_g[s];
        uint16_t w = sy_w[s];
        int32_t li = (int32_t)L + 1;
        float fr = (float)li - L;
        for (j = 0; j < n; j++) {
            int32_t ip = (int32_t)w - li + DL;
            float y = d[ip & (DL - 1)];
            y += (d[(ip + 1) & (DL - 1)] - y) * fr;
            lp += (y - lp) * c;
            d[w] = lp * g + bufm[j] * 0.003f;
            w = (uint16_t)((w + 1u) & (DL - 1u));
            bufl[j] += y * 0.35f;
            bufr[j] += y * 0.35f;
        }
        sy_w[s] = w;
        sy_lp[s] = fm_flush(lp);
    }
    for (i = 0; i < NBQ; i++) {                  /* the body: its resonances added, in the middle */
        float b0 = bq[i].b0 * 0.5f, a1 = bq[i].a1, a2 = bq[i].a2, g = bq[i].g, z1 = bq[i].z1, z2 = bq[i].z2;
        for (j = 0; j < n; j++) {
            float x = b0 * bufm[j], o = x + z1;  /* (b1 = 0, b2 = -b0) */
            z1 = -a1 * o + z2;
            z2 = -x - a2 * o;
            o *= g;
            bufl[j] += o;
            bufr[j] += o;
        }
        bq[i].z1 = fm_flush(z1), bq[i].z2 = fm_flush(z2);
    }
}

/* the room (its level the mix's Room) */
static void render_room(uint32_t n)
{
    uint32_t j;
    float rs = (float)pc.rsize * 0.01f, g = 0.6f + 0.3f * rs, damp_ = 0.42f, send = 0.38f;
    float tg = mix_g(P_ROOM), r1 = room_gs + (tg - room_gs) * fm_minf((float)n / (0.03f * EN_SR), 1.0f);
    float wet0 = (0.16f + 0.4f * rs) * room_gs, dw = ((0.16f + 0.4f * rs) * r1 - wet0) / (float)n, wet = wet0;
    if (tg == 0.0f && r1 < 1e-3f)
        r1 = 0.0f;
    for (j = 0; j < n; j++) {
        float in = (bufl[j] + bufr[j]) * 0.5f * send, x[4], sum, yl, yr;
        int i;
        for (i = 0; i < 3; i++) {
            float *d = ap_d[i], v = d[ap_p[i]], w = in + 0.62f * v;
            d[ap_p[i]] = w;
            in = v - 0.62f * w;
            if (++ap_p[i] >= AP_N[i])
                ap_p[i] = 0;
        }
        for (i = 0; i < 4; i++)
            x[i] = rv_d[i][rv_p[i]];
        sum = (x[0] + x[1] + x[2] + x[3]) * 0.5f;
        for (i = 0; i < 4; i++) {
            float y = (x[i] - sum) * g;
            rv_lp[i] += (y - rv_lp[i]) * (1.0f - damp_);
            rv_d[i][rv_p[i]] = rv_lp[i] + in * (i & 1 ? 0.5f : -0.5f);
            if (++rv_p[i] >= RV_N[i])
                rv_p[i] = 0;
        }
        yl = x[0] + x[2] * 0.6f;
        yr = x[1] + x[3] * 0.6f;
        bufl[j] += yl * wet;
        bufr[j] += yr * wet;
        wet += dw;
    }
    for (j = 0; j < 4; j++)
        rv_lp[j] = fm_flush(rv_lp[j]);
    room_gs = r1;
}

static void render_bus(int32_t *out, uint32_t n, float gain)
{
    uint32_t j;
    float hp_a = onepole(35.0f), lv_rel = tau(0.5f);
    for (j = 0; j < n; j++) {
        float l = bufl[j] * fade, r = bufr[j] * fade, x, vol;
        fade = fade < fade_t ? fm_minf(fade + fade_rate, fade_t) : fm_maxf(fade - fade_rate, fade_t);
        hp_l += (l - hp_l) * hp_a;
        hp_r += (r - hp_r) * hp_a;
        l -= hp_l;
        r -= hp_r;
        vu_acc_l += l * l;
        vu_acc_r += r * r;
        x = fm_maxf(fm_fabsf(l), fm_fabsf(r)) * gain;   /* the leveller: above -3 dB only */
        lev = x > lev ? x : lev * lv_rel;        /* (at once: no plucked edge gets past it) */
        vol = lev > 0.7f ? 0.7f / lev : 1.0f;
        l *= gain * vol;
        r *= gain * vol;
        out[2 * j] = (int32_t)(fm_tanhf(l) * 8300000.0f);
        out[2 * j + 1] = (int32_t)(fm_tanhf(r) * 8300000.0f);
    }
}

/* a harmony begins: the open courses still ringing that do not belong to it are stopped */
static void new_chord(const ev_t *e)
{
    int i;
    for (i = 0; i < NV; i++) {
        gv_t *v = &gv[i];
        if (v->on && !v->player && v->damped && !(e->pcs >> (v->note % 12) & 1u))
            damp(v, 0.05f);
    }
}

static void fire(ev_t *e)
{
    switch (e->type) {
    case E_NOTE:
        log_bar = e->bar, log_bar_t = e->tick;
        pluck(e->str, e->note, e->fret, e->vel, e->gate, e->role, e->flags);
        break;
    case E_CHORD: {
        volatile en_chl_t *c = &EN_CHL[en_ch_w % EN_NCH];
        new_chord(e);
        en_chord_pcs = e->pcs;
        c->on = en_now_ms ? en_now_ms : 1u;
        c->root = e->root;
        c->type = e->ctype;
        c->bass = e->bass;
        BARRIER();
        en_ch_w = en_ch_w + 1u;
        break;
    }
    case E_LIFT: {
        int i;
        for (i = 0; i < NV; i++)
            if (gv[i].on && !gv[i].player && gv[i].str == e->str && !gv[i].damped)
                damp(&gv[i], 0.05f);
        break;
    }
    default: break;
    }
}

static void clock_ms(uint32_t k)
{
    ms_rem += k * 1000u;
    en_now_ms += ms_rem / 44100u;
    ms_rem %= 44100u;
}

void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f;
    drain();
    while (n) {
        uint32_t k = n > BLK ? BLK : n, j;
        int i, seq = 0;
        if (en_playing) {
            if (en_phase == PH_GAP) {
                if (gap_left <= 0) {
                    fade = fade_t = 1.0f;
                    new_piece();
                    body_set();
                    bar_left = EN_SR * 0.2f;
                } else if ((int)k > gap_left) {
                    k = (uint32_t)gap_left;
                }
            } else if (skipping && fade < 0.002f) {   /* skipped: faded out, a short quiet */
                quiet();
                skipping = 0;
                en_phase = PH_GAP;
                gap_left = (int)(EN_SR * 1.2f);
            } else if (en_phase == PH_END && ring_left > 0 && pc.sg >= pc.nseg) {
                if (ring_left <= (int)k) {       /* the last chord has rung: the hand on the strings, the quiet */
                    for (i = 0; i < NV; i++)
                        if (gv[i].on && !gv[i].player)
                            damp(&gv[i], 0.5f);
                    ring_left = 0;
                    en_phase = PH_GAP;
                    gap_left = (int)(EN_SR * 3.5f);
                } else {
                    ring_left -= (int)k;
                }
            } else {
                if (bar_left <= 0.0f)
                    compose();
                if (en_phase != PH_GAP && !(en_phase == PH_END && ring_left > 0)) {
                    seq = 1;
                    if ((float)k > bar_left)
                        k = (uint32_t)bar_left + 1u;
                }
            }
        }
        for (i = 0; i < NEV; i++)                /* events due now fire; the chunk ends at the next one */
            if (evq[i].used) {
                if (evq[i].wait <= 0) {
                    fire(&evq[i]);
                    evq[i].used = 0;
                    ev_n--;
                } else if ((uint32_t)evq[i].wait < k) {
                    k = (uint32_t)evq[i].wait;
                }
            }
        if (k > n)
            k = n;
        if (k == 0)
            k = 1;
        for (i = 0; i < NEV; i++)
            if (evq[i].used)
                evq[i].wait -= (int32_t)k;
        if (seq)
            bar_left -= (float)k;
        if (en_playing && en_phase == PH_GAP)
            gap_left -= (int)k;
        clock_ms(k);
        if (en_playing && en_phase != PH_GAP)    /* the piece's time: held while resting */
            en_track_ms = en_now_ms - pstart;
        else
            pstart = en_now_ms - en_track_ms;
        for (j = 0; j < k; j++)
            bufl[j] = bufr[j] = 0.0f;
#ifdef EN_HOST
        if (en_dbg_fast) {                       /* (the tests: the notes, not the sound) */
            out += 2 * k, n -= k;
            continue;
        }
#endif
        render_strings(k);
        render_room(k);
        render_bus(out, k, gain);
        if (++vu_n >= 16u) {
            float l = fm_sqrtf(vu_acc_l / (float)(k * 16u)), r = fm_sqrtf(vu_acc_r / (float)(k * 16u));
            en_vu_l = en_vu_l + (fm_minf(l * 4.0f, 1.2f) - en_vu_l) * 0.45f;
            en_vu_r = en_vu_r + (fm_minf(r * 4.0f, 1.2f) - en_vu_r) * 0.45f;
            vu_acc_l = vu_acc_r = 0.0f;
            vu_n = 0;
        }
        out += 2 * k;
        n -= k;
    }
}

