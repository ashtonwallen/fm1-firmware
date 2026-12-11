/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LOON LAKE: ashtonwallen, 2026 */
/* The place on the host: the lakes' tunings and chords (no semitones in a set, every chord built from its set), the
 * music (every loon's note, every drone and frog note a tone of the chord sounding, the chords moving, the loons
 * calling and answering), the worlds (fresh ones valid; a day goes through every part of the night, the chords move,
 * events come), and the render: every lake makes sound within seconds, the lakes within a few dB of each other,
 * nothing NaN, the peaks under -1 dBFS over long runs, resting silent, the keys play, events sound, each mix part
 * alone sounds and all off is silence. Then the render's cost in ns a frame (compare with AMB-1's busiest piece).
 *   loon_test                          the checks
 *   loon_test dump STYLE MINUTES [N]   what a lake plays: chords, calls note by note, frogs, events (N: the world
 *                                      first runs on N x 40 minutes, silently; peeps with a fifth argument)
 *   loon_test night STYLE              a lake's night (fast): the clock, the light, the moon, the breeze, the chord
 *   loon_test demos DIR                the demo clips: NN-<lake>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   loon_test wav STYLE SEC FILE [MIX] one lake from power-on (MIX: four levels, "66,80,80,80") */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "loon.h"

static int fails;
#define CHECK(c, ...)                                                                                              \
    do {                                                                                                           \
        if (!(c)) {                                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                            \
            printf(__VA_ARGS__);                                                                                   \
            printf("\n");                                                                                          \
            fails++;                                                                                               \
        }                                                                                                          \
    } while (0)

static void style(int i)
{
    int16_t p[P_NPARAMS];
    int k;
    en_style_recipe(i, p);
    en_style(i);
    for (k = 0; k < P_NSTYLE; k++)
        en_set(k, p[k]);
    for (k = P_NSTYLE; k < P_NPARAMS; k++)
        en_set(k, en_param_info(k)->def);
}

typedef struct {
    double peak, sum2, lo2, hi2;
    uint32_t n, nan, maxv;
} stats_t;

static FILE *wav;
static uint32_t wav_n;
static void wav_open(const char *path)
{
    static const uint8_t H[44] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0,
                                  1, 0, 2, 0, 0x44, 0xAC, 0, 0, 0x10, 0xB1, 2, 0, 4, 0, 16, 0,
                                  'd', 'a', 't', 'a', 0, 0, 0, 0};
    wav = fopen(path, "wb");
    if (wav)
        fwrite(H, 1, 44, wav);
    wav_n = 0;
}
static void wav_close(void)
{
    uint32_t d = wav_n * 4u, r = d + 36u;
    if (!wav)
        return;
    fseek(wav, 4, SEEK_SET);
    fwrite(&r, 4, 1, wav);
    fseek(wav, 40, SEEK_SET);
    fwrite(&d, 4, 1, wav);
    fclose(wav);
    wav = 0;
}

static void run(double sec, stats_t *s)
{
    static int32_t buf[512];
    static double lpa, lpb, hpa;
    uint32_t b, nb = (uint32_t)(sec * 44100.0 / 256.0), j;
    for (b = 0; b < nb; b++) {
        en_render(buf, 256, 4096);
        if (en_voices > s->maxv)
            s->maxv = en_voices;
        for (j = 0; j < 512; j++) {
            double v = (double)buf[j] / 8388608.0;
            if (v != v)
                s->nan++;
            if (fabs(v) > s->peak)
                s->peak = fabs(v);
            s->sum2 += v * v;
            if (j & 1) {                         /* (a rough spectrum: under 150 Hz, over 6 kHz) */
                lpa += (v - lpa) * 0.021;
                lpb += (lpa - lpb) * 0.021;
                hpa += (v - hpa) * 0.58;
                s->lo2 += lpb * lpb;
                s->hi2 += (v - hpa) * (v - hpa);
            }
            s->n++;
            if (wav) {
                int16_t x = (int16_t)(buf[j] >> 8);
                fwrite(&x, 2, 1, wav);
            }
        }
        if (wav)
            wav_n += 256u;
    }
}
static double db(double x) { return 20.0 * log10(x + 1e-12); }
static double rms(const stats_t *a) { return db(sqrt(a->sum2 / (a->n ? a->n : 1))); }
static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

static void cname(int cents, char *b)            /* "F#4", "E4-14" */
{
    int n = (cents + 50) / 100, d = cents - n * 100;
    if (d > 4 || d < -4)
        sprintf(b, "%s%d%+d", EN_NOTE_NAME[n % 12], n / 12 - 1, d);
    else
        sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1);
}

/* ---- the ear: chords and notes, judged as they come */
static const char *const ROLE[] = {"drone", "bass", "LOON", "far", "peep", "bull", "knock", "key"};
static int16_t cur_t[4];
static int cur_n, cur_style, verbose;
static uint32_t n_notes[8], bad_notes[8], n_chords, n_events, n_ex, n_beaver, n_chorus;
static int is_tone(int cents)
{
    int k, rel = ((cents - en_style_tonic(cur_style) * 100) % 1200 + 1200) % 1200;
    for (k = 0; k < cur_n; k++) {
        int d = rel - cur_t[k];
        d = d < 0 ? -d : d;
        if (d < 20 || d > 1180)
            return 1;
    }
    return 0;
}
static int in_set(int cents)
{
    int k, rel = ((cents - en_style_tonic(cur_style) * 100) % 1200 + 1200) % 1200;
    for (k = 0; k < en_style_nset(cur_style); k++) {
        int d = rel - en_style_set(cur_style, k);
        d = d < 0 ? -d : d;
        if (d < 20 || d > 1180)
            return 1;
    }
    return 0;
}
static void stamp(uint32_t ms) { printf("%3u:%04.1f  ", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0); }
static void dbg_note(uint32_t ms, int cents, float vel, int role)
{
    char t[24];
    int ok = role == R_KEY ? in_set(cents) : is_tone(cents);
    n_notes[role]++;
    if (!ok)
        bad_notes[role]++;
    if (verbose && (verbose > 1 || role != R_PEEP)) {
        cname(cents, t);
        stamp(ms);
        printf("%-6s %-8s %.3f%s\n", ROLE[role], t, (double)vel, ok ? "" : "  (OFF THE CHORD)");
    }
}
static void dbg_chord(uint32_t ms, const int16_t *tones, int n)
{
    int k, t = en_style_tonic(cur_style) * 100 + 4800;
    memcpy(cur_t, tones, sizeof cur_t);
    cur_n = n;
    n_chords++;
    if (verbose) {
        stamp(ms);
        printf("---- chord");
        for (k = 0; k < n; k++) {
            char a[24];
            cname(t + tones[k], a);
            a[strlen(a) - 1] = 0;
            printf(" %s", a);
        }
        printf("\n");
    }
}
static void dbg_event(uint32_t ms, int kind, const char *what)
{
    n_events++;
    if (!strcmp(what, "the loons"))
        n_ex++;
    if (kind == EV_BEAVER)
        n_beaver++;
    if (kind == EV_CHORUS)
        n_chorus++;
    if (verbose && kind != EV_CHORD) {
        stamp(ms);
        printf("==== %s\n", what);
    }
}
static void chord_now(void)                      /* the chord in play (en_chord_t) as the ear's */
{
    int k;
    cur_n = en_chord_n;
    for (k = 0; k < 4; k++)
        cur_t[k] = en_chord_t[k];
}
static void ear(int st, int v)
{
    cur_style = st;
    verbose = v;
    en_dbg_note = dbg_note;
    en_dbg_chord = dbg_chord;
    en_dbg_event = dbg_event;
}
static void ear_reset(void)
{
    memset(n_notes, 0, sizeof n_notes);
    memset(bad_notes, 0, sizeof bad_notes);
    n_chords = n_events = n_ex = n_beaver = n_chorus = 0;
}
/* the lake from power-on, its world set and the ear on its chord */
static void start(int st, int v)
{
    stats_t a = {0};
    ear(st, v);
    ear_reset();
    en_init();
    style(st);
    run(0.01, &a);
    chord_now();
}

static void print_world(void)
{
    en_world_t w;
    en_world_get(&w);
    printf("# world: %u min, clock %u (%s), light %.2f, moon %.2f (rises %u), breeze %u -> %u, chord %u/%u, beavers %u, "
           "choruses %u, exchanges %u, nights %u\n",
           (unsigned)w.minutes, w.clock, en_phase_name(en_phase_of(w.clock)), (double)en_light, (double)en_moon,
           w.moonrise, w.breeze, w.breeze_to, w.path, w.chord, w.beavers, w.choruses, w.calls, w.nights);
}

static int dump(int st, int minutes, int seed, int v)
{
    stats_t a = {0};
    start(st, v);
    if (seed) {
        en_ff(seed * 40);
        run(0.01, &a);
        chord_now();
    }
    en_play(1);
    printf("# %s: %s on %s\n", en_style_name(st), en_style_scale(st), EN_NOTE_NAME[en_style_tonic(st) % 12]);
    print_world();
    run(60.0 * minutes, &a);
    print_world();
    printf("# peak %.1f dB, rms %.1f dB, max voices %u; loon notes %u (off %u), far %u (off %u), drone %u (off %u), "
           "bass %u (off %u), peeps %u (off %u), bull %u (off %u), knocks %u (off %u)\n",
           db(a.peak), rms(&a), (unsigned)a.maxv, n_notes[R_LOON], bad_notes[R_LOON], n_notes[R_FAR], bad_notes[R_FAR],
           n_notes[R_DRONE], bad_notes[R_DRONE], n_notes[R_BASS], bad_notes[R_BASS], n_notes[R_PEEP],
           bad_notes[R_PEEP], n_notes[R_BULL], bad_notes[R_BULL], n_notes[R_KNOCK], bad_notes[R_KNOCK]);
    return 0;
}

static int night(int st)
{
    int i;
    stats_t a = {0};
    start(st, 0);
    en_play(1);
    run(0.05, &a);
    for (i = 0; i < 20; i++) {
        print_world();
        en_ff(10);
        run(0.05, &a);
    }
    return 0;
}

static void file_name(int i, char *name)
{
    const char *sn = en_style_name(i);
    int j = 0, k;
    for (k = 0; sn[k] && j < 63; k++)
        if (sn[k] == ' ')
            name[j++] = '-';
        else if (sn[k] != 39 && sn[k] != ',')
            name[j++] = sn[k];
    name[j] = 0;
}

static int demos(const char *dir)
{
    char path[512], name[64];
    int i;
    stats_t a = {0};
    for (i = 0; i < EN_NSTYLES; i++) {
        en_init();
        style(i);
        en_play(1);
        run(40.0, &a);
        file_name(i, name);
        snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, i + 1, name);
        wav_open(path);
        memset(&a, 0, sizeof a);
        run(20.0, &a);
        wav_close();
        printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), rms(&a));
    }
    en_init();
    style(0);
    en_play(1);
    snprintf(path, sizeof path, "%s/00-listen.wav", dir);
    memset(&a, 0, sizeof a);
    wav_open(path);
    run(180.0, &a);
    wav_close();
    printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), rms(&a));
    return 0;
}

static int one_wav(int st, double sec, const char *path, const char *mix)
{
    stats_t a = {0};
    en_init();
    style(st);
    if (mix) {
        int m[4] = {66, 80, 80, 80}, k;
        sscanf(mix, "%d,%d,%d,%d", &m[0], &m[1], &m[2], &m[3]);
        for (k = 0; k < 4; k++)
            en_set(P_MWATER + k, m[k]);
    }
    en_play(1);
    wav_open(path);
    run(sec, &a);
    wav_close();
    printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), rms(&a));
    return 0;
}

static double rms_of(int st, int mixmask, double warm, double sec)   /* the mix: bit k on (default level) */
{
    stats_t a = {0};
    int k;
    en_init();
    style(st);
    for (k = 0; k < 4; k++)
        en_set(P_MWATER + k, (mixmask >> k & 1) ? en_param_info(P_MWATER + k)->def : 0);
    en_play(1);
    run(warm, &a);
    en_next();                                   /* (a loon calls in the window) */
    memset(&a, 0, sizeof a);
    run(sec, &a);
    return rms(&a);
}

int main(int argc, char **argv)
{
    int i;
    if (argc > 3 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), atoi(argv[3]), argc > 4 ? atoi(argv[4]) : 0, argc > 5 ? 2 : 1);
    if (argc > 2 && !strcmp(argv[1], "mix")) {     /* each part alone, all together */
        int s = atoi(argv[2]);
        printf("all %.1f, water %.1f, loons %.1f, frogs %.1f, drone %.1f dB\n", rms_of(s, 15, 20.0, 120.0),
               rms_of(s, 1, 20.0, 120.0), rms_of(s, 2, 20.0, 120.0), rms_of(s, 4, 20.0, 120.0), rms_of(s, 8, 20.0, 120.0));
        return 0;
    }
    if (argc > 2 && !strcmp(argv[1], "night"))
        return night(atoi(argv[2]));
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 4 && !strcmp(argv[1], "wav"))
        return one_wav(atoi(argv[2]), atof(argv[3]), argv[4], argc > 5 ? argv[5] : 0);
    /* the tunings */
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS];
        int k, n = en_style_nset(i), a, b;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "style %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 16, "name %s too long", en_style_name(i));
        for (a = 0; a < n; a++)
            for (b = 0; b < n; b++) {
                int d = ((en_style_set(i, b) - en_style_set(i, a)) % 1200 + 1200) % 1200;
                CHECK(a == b || (d > 150 && d < 1050), "%s: a semitone in the set (%d, %d)", en_style_name(i), a, b);
            }
        for (k = i + 1; k < EN_NSTYLES; k++)
            CHECK(strcmp(en_style_name(i), en_style_name(k)), "two lakes named %s", en_style_name(i));
    }
    /* the chords: over a day (fast), every chord's tones in the set, three at least */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0};
        int h, k, seen = 0;
        uint32_t c0 = 0;
        start(i, 0);
        en_play(1);
        for (h = 0; h < 90; h++) {
            en_ff(3);
            run(0.02, &a);
            if (n_chords != c0) {
                c0 = n_chords;
                seen++;
                chord_now();
                CHECK(cur_n >= 3, "%s: a chord of %d tones", en_style_name(i), cur_n);
                for (k = 0; k < cur_n; k++) {
                    int c = en_style_tonic(i) * 100 + cur_t[k];
                    CHECK(in_set(c), "%s: chord tone %d not in the set", en_style_name(i), cur_t[k]);
                }
            }
        }
        CHECK(seen >= 20, "%s: the chord hardly moves (%d in 4.5 h)", en_style_name(i), seen);
    }
    /* the music, an hour fast (calls and pace up): every note a tone of the chord sounding */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0};
        start(i, 0);
        en_set(P_CALLS, 90);
        en_set(P_PACE, 85);
        en_set(P_CHORUS, 80);
        en_play(1);
        run(3600.0, &a);
        printf("  %-14s an hour: %u exchanges, %u chords; loon %u, far %u, drone %u, bass %u, peeps %u, bull %u, "
               "knocks %u; off the chord %u\n",
               en_style_name(i), n_ex, n_chords, n_notes[R_LOON], n_notes[R_FAR], n_notes[R_DRONE], n_notes[R_BASS],
               n_notes[R_PEEP], n_notes[R_BULL], n_notes[R_KNOCK],
               bad_notes[R_LOON] + bad_notes[R_FAR] + bad_notes[R_DRONE] + bad_notes[R_BASS] + bad_notes[R_PEEP] +
                   bad_notes[R_BULL] + bad_notes[R_KNOCK]);
        CHECK(n_ex >= 25, "%s: %u exchanges in an hour", en_style_name(i), n_ex);
        CHECK(n_notes[R_FAR] >= 20, "%s: the far loon hardly answers (%u)", en_style_name(i), n_notes[R_FAR]);
        CHECK(n_chords >= 6, "%s: %u chords in an hour", en_style_name(i), n_chords);
        CHECK(bad_notes[R_LOON] == 0 && bad_notes[R_FAR] == 0, "%s: loons off the chord", en_style_name(i));
        CHECK(bad_notes[R_DRONE] == 0 && bad_notes[R_BASS] == 0, "%s: the drone off the chord", en_style_name(i));
        CHECK(bad_notes[R_PEEP] == 0 && bad_notes[R_BULL] == 0, "%s: frogs off the chord", en_style_name(i));
        CHECK(bad_notes[R_KNOCK] == 0, "%s: the hull off the chord", en_style_name(i));
        CHECK(n_notes[R_PEEP] + n_notes[R_BULL] > 100, "%s: hardly a frog", en_style_name(i));
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "%s: peak %.1f", en_style_name(i), db(a.peak));
    }
    /* the worlds: fresh ones valid; a day goes through the whole night, more than once */
    for (i = 0; i < EN_NSTYLES; i++) {
        en_world_t w, w0;
        int hr, seen = 0;
        en_world_fresh(i, &w0);
        CHECK(en_world_valid(&w0, i), "%s: fresh world invalid", en_style_name(i));
        CHECK(!en_world_valid(&w0, (i + 1) % EN_NSTYLES), "%s: world valid for another lake", en_style_name(i));
        start(i, 0);
        en_play(1);
        for (hr = 0; hr < 96; hr++) {
            stats_t a = {0};
            en_ff(15);
            run(0.05, &a);
            en_world_get(&w);
            CHECK(en_world_valid(&w, i), "%s: world invalid after %d min", en_style_name(i), hr * 15);
            seen |= 1 << en_phase_of(w.clock);
        }
        printf("  %-14s a day: %u nights, %u beavers, %u choruses, breeze now %u\n", en_style_name(i), w.nights,
               w.beavers, w.choruses, w.breeze);
        CHECK(seen == 63, "%s: parts of the night never came (%x)", en_style_name(i), seen);
        CHECK(w.nights >= 6, "%s: %u nights in a day", en_style_name(i), w.nights);
        CHECK(w.beavers + w.choruses >= 4, "%s: no events in a day", en_style_name(i));
    }
    /* every lake: sound within seconds, bounded over a long run, nothing NaN, all near the same level */
    {
        double lo = 1e9, hi = -1e9;
        int li = 0, hi_i = 0;
        for (i = 0; i < EN_NSTYLES; i++) {
            stats_t a = {0}, b = {0};
            uint32_t n0;
            start(i, 0);
            en_play(1);
            run(30.0, &a);
            n0 = en_notes_played;
            run(570.0, &b);
            printf("%-14s first 30 s rms %5.1f dB peak %5.1f dB; next 9.5 min peak %5.1f dB, rms %5.1f dB (lows %5.1f, "
                   "air %5.1f), notes/min %4.1f, voices %u\n",
                   en_style_name(i), rms(&a), db(a.peak), db(b.peak), rms(&b), db(sqrt(b.lo2 * 2.0 / b.n)),
                   db(sqrt(b.hi2 * 2.0 / b.n)), (double)(en_notes_played - n0) / 9.5,
                   (unsigned)(a.maxv > b.maxv ? a.maxv : b.maxv));
            CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
            CHECK(rms(&a) > -45.0, "%s: too quiet at first", en_style_name(i));
            CHECK(rms(&b) > -32.0 && rms(&b) < -14.0, "%s: level %.1f", en_style_name(i), rms(&b));
            CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
            if (rms(&b) < lo)
                lo = rms(&b), li = i;
            if (rms(&b) > hi)
                hi = rms(&b), hi_i = i;
        }
        printf("levels: %.1f dB (%s) .. %.1f dB (%s), a spread of %.1f dB\n", lo, en_style_name(li), hi,
               en_style_name(hi_i), hi - lo);
        CHECK(hi - lo <= 4.5, "the lakes' levels spread %.1f dB", hi - lo);
    }
    /* events: each sounds; everything up stays bounded; everything down still plays */
    for (i = 0; i < EN_NSTYLES; i += 3) {
        stats_t a = {0};
        uint32_t n0;
        int k;
        start(i, 0);
        for (k = 0; k < P_NPARAMS; k++)
            en_set(k, en_param_info(k)->hi);
        en_play(1);
        run(5.0, &a);
        n0 = en_notes_played;
        en_event(EV_CHORUS);
        run(30.0, &a);
        CHECK(en_notes_played > n0 + 5, "%s: the chorus silent", en_style_name(i));
        en_event(EV_BEAVER);
        run(240.0, &a);
        CHECK(n_beaver >= 1 && n_chorus >= 1, "%s: events missing", en_style_name(i));
        printf("%-14s everything up, every event: peak %.1f dB, rms %.1f, voices %u\n", en_style_name(i), db(a.peak),
               rms(&a), a.maxv);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "%s everything up: peak %.1f", en_style_name(i), db(a.peak));
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->lo);
        memset(&a, 0, sizeof a);
        run(240.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything down");
        CHECK(db(a.peak) > -60.0, "%s everything down still plays: %.1f", en_style_name(i), db(a.peak));
    }
    /* resting: silence; playing again: sound */
    {
        stats_t a = {0}, b = {0};
        start(0, 0);
        en_play(1);
        run(30.0, &a);
        en_play(0);
        run(30.0, &a);
        run(2.0, &b);
        CHECK(db(b.peak) < -70.0, "rested: peak %.1f dB", db(b.peak));
        en_play(1);
        memset(&b, 0, sizeof b);
        run(20.0, &b);
        CHECK(rms(&b) > -50.0, "resumed: rms %.1f", rms(&b));
    }
    /* a key: a loon's wail while held (in the set), the far loon answering after */
    {
        stats_t a = {0};
        uint32_t n0;
        start(5, 0);
        en_play(0);
        run(3.0, &a);
        memset(&a, 0, sizeof a);
        n0 = n_notes[R_KEY];
        en_note(65, 100);
        run(3.0, &a);
        CHECK(n_notes[R_KEY] == n0 + 1 && bad_notes[R_KEY] == 0, "a key: no loon, or off the set");
        CHECK(db(a.peak) > -40.0, "a key: peak %.1f dB", db(a.peak));
        en_note(65, 0);
        run(20.0, &a);
        memset(&a, 0, sizeof a);
        run(1.0, &a);
        CHECK(db(a.peak) < -60.0, "a key lifted: still %.1f dB", db(a.peak));
    }
    /* the mix: each part alone sounds; all off is silence */
    for (i = 0; i < EN_NSTYLES; i += 4) {
        double all = rms_of(i, 15, 20.0, 90.0), none = rms_of(i, 0, 20.0, 60.0), wa = rms_of(i, 1, 20.0, 90.0);
        double lo = rms_of(i, 2, 20.0, 90.0), fr = rms_of(i, 4, 20.0, 90.0), dr = rms_of(i, 8, 20.0, 90.0);
        printf("%-14s mix rms: all %.1f, water %.1f, loons %.1f, frogs %.1f, drone %.1f, none %.1f dB\n",
               en_style_name(i), all, wa, lo, fr, dr, none);
        CHECK(none < -100.0, "%s: all off still sounds (%.1f)", en_style_name(i), none);
        CHECK(wa > -55.0 && lo > -55.0 && fr > -60.0 && dr > -50.0, "%s: a part alone silent", en_style_name(i));
    }
    /* all off while it plays (a key held too): silence within seconds */
    {
        stats_t a = {0};
        int k;
        en_init();
        style(0);
        en_play(1);
        en_note(74, 100);
        run(40.0, &a);
        for (k = 0; k < 4; k++)
            en_set(P_MWATER + k, 0);
        run(12.0, &a);                           /* (the room and the echo ring away first) */
        memset(&a, 0, sizeof a);
        run(15.0, &a);
        en_note(74, 0);
        printf("all off mid-run: peak %.1f dB\n", db(a.peak));
        CHECK(db(a.peak) < -100.0, "all off mid-run still sounds (%.1f dB)", db(a.peak));
    }
    /* the cost: ns a frame, each lake as it is, then dense with a loon chorus going */
    {
        static int32_t buf[512];
        double worst = 0.0;
        int wi = 0, pass;
        en_dbg_note = 0;
        en_dbg_chord = 0;
        en_dbg_event = 0;
        for (pass = 0; pass < 2; pass++)
            for (i = 0; i < EN_NSTYLES; i++) {
                double t0, dt;
                int b, mv = 0;
                en_init();
                style(i);
                if (pass) {
                    en_set(P_CALLS, 100);
                    en_set(P_CHORUS, 100);
                    en_set(P_BREEZE, 100);
                    en_set(P_SPACE, 100);
                }
                en_play(1);
                for (b = 0; b < 3000; b++)
                    en_render(buf, 256, 4096);
                if (pass)
                    en_event(EV_CHORUS);
                t0 = now();
                for (b = 0; b < 12000; b++) {
                    en_render(buf, 256, 4096);
                    mv = en_voices > mv ? en_voices : mv;
                }
                dt = (now() - t0) / (12000.0 * 256.0) * 1e9;
                printf("  %-14s %s%.1f ns/frame, %d voices at most\n", en_style_name(i), pass ? "dense: " : "", dt, mv);
                if (dt > worst)
                    worst = dt, wi = i + pass * 100;
            }
        printf("render: busiest %s%s %.1f ns/frame (AMB-1 Low Tide ~168)\n", en_style_name(wi % 100),
               wi >= 100 ? " (dense)" : "", worst);
    }
    printf(fails ? "loon_test: %d FAILED\n" : "loon_test: all passed\n", fails);
    return fails != 0;
}
