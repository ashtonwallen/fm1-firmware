/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SINGING ICE: ashtonwallen, 2026 */
/* The instrument on the host: the presets' tunings and chords (no semitones in a set, every chord's tones in its
 * set, none a minor ninth over its root), the worlds (fresh ones valid, a day keeps them valid and brings events),
 * the music (every note in the set; booms, groans, the drone, the pad, the glints and the phrases' strong notes on
 * the chord; phrases that come and go), and the render: every preset makes sound, nothing is NaN, the peaks stay
 * under -1 dBFS over long runs, the presets sit within 4 dB of each other, resting is silent, the keys play, events
 * sound, each mix part alone sounds and all off is silence. Then the render's cost in ns a frame.
 *   ice_test                          the checks
 *   ice_test dump STYLE MINUTES [SEED] what a preset plays, chord by chord and note by note, with the events
 *   ice_test hours STYLE HOURS        a preset's world over hours (fast)
 *   ice_test demos DIR                the demo clips: NN-<preset>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   ice_test wav STYLE SEC FILE [MIX] one preset from power-on (MIX: four levels, "80,56,80,80")
 *   ice_test levels [MIN]             each preset's long-run level and its spread (the brief's 4 dB) */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "ice.h"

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
    double peak, sum2;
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
static double rms_db(const stats_t *s) { return db(sqrt(s->sum2 / (s->n ? s->n : 1))); }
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
static const char *const ROLE[] = {"pew",   "PEW",   "far",   "FAR",  "BOOM",  "groan",
                                   "tinkle", "drone", "sky",   "glint", "key",  "cascade"};
static int16_t cur_t[3];
static int cur_style, verbose;
static uint32_t n_notes, off_set, n_strong, off_chord, n_pews, n_chords, n_booms, n_groans, n_tinkles;
static int in_set(int cents)
{
    int d, n = en_style_nset(cur_style);
    for (d = 0; d < n; d++) {
        int x = ((cents - en_deg_cents(cur_style, d)) % 1200 + 1200) % 1200;
        if (x < 5 || x > 1195)
            return 1;
    }
    return 0;
}
static int is_tone(int cents)
{
    int k, rel = ((cents - en_style_tonic(cur_style) * 100) % 1200 + 1200) % 1200;
    for (k = 0; k < 3; k++) {
        int d = rel - cur_t[k];
        d = d < 0 ? -d : d;
        if (d < 30 || d > 1170)
            return 1;
    }
    return 0;
}
static void dbg_note(uint32_t ms, int cents, float vel, int role)
{
    char t[24];
    int tone = is_tone(cents), strong = role == R_PEW_S || role == R_FAR_S || role == R_BOOM || role == R_GROAN ||
                                         role == R_DRONE || role == R_SKY || role == R_GLINT || role == R_CASCADE;
    if (role == R_KEY)
        return;
    n_notes++;
    if (!in_set(cents))
        off_set++;
    if (strong) {
        n_strong++;
        if (!tone)
            off_chord++;
    }
    if (role <= R_FAR_S || role == R_CASCADE)
        n_pews++;
    if (role == R_BOOM)
        n_booms++;
    if (role == R_GROAN)
        n_groans++;
    if (role == R_TINKLE)
        n_tinkles++;
    if (verbose && (verbose > 1 || (role != R_DRONE && role != R_SKY && role != R_GLINT))) {
        cname(cents, t);
        printf("%3u:%04.1f  %-8s %.3f %-7s%s\n", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0, t, (double)vel,
               ROLE[role], tone ? "" : "  (passing)");
    }
}
static void dbg_chord(uint32_t ms, const int16_t *tones)
{
    char a[24], b[24], c[24];
    int t = en_style_tonic(cur_style) * 100 + 4800;
    memcpy(cur_t, tones, sizeof cur_t);
    n_chords++;
    if (verbose) {
        cname(t + tones[0], a);
        cname(t + tones[1], b);
        cname(t + tones[2], c);
        a[strlen(a) - 1] = 0, b[strlen(b) - 1] = 0, c[strlen(c) - 1] = 0;
        printf("%3u:%04.1f  ---- chord %s %s %s\n", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0, a, b, c);
    }
}
static uint32_t n_events, n_phrases;
static void dbg_event(uint32_t ms, int kind, const char *what)
{
    (void)kind;
    n_events++;
    if (!strncmp(what, "phrase", 6))
        n_phrases++;
    if (verbose)
        printf("%3u:%04.1f  ==== %s\n", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0, what);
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
    n_notes = off_set = n_strong = off_chord = n_pews = n_chords = n_booms = n_groans = n_tinkles = 0;
    n_events = n_phrases = 0;
}

static void print_world(void)
{
    en_world_t w;
    en_world_get(&w);
    printf("# world: %u min, cold %u (to %u), wind %u, chord %u path %u, phrases %u, booms %u, auroras %u, snaps %u, "
           "skaters %u\n",
           (unsigned)w.minutes, w.cold, w.cold_to, w.wind, w.chord, w.path, w.phrases, w.booms, w.auroras, w.snaps,
           w.skaters);
}

static int dump(int st, int minutes, int seed, int v)   /* seed: the world first runs on seed x 5 hours, silently */
{
    stats_t a = {0};
    ear(st, v);
    en_init();
    style(st);
    if (seed)
        en_ff(seed * 300);
    en_play(1);
    run(0.05, &a);
    printf("# %s: %s on %s\n", en_style_name(st), en_style_scale(st), EN_NOTE_NAME[en_style_tonic(st) % 12]);
    print_world();
    run(60.0 * minutes, &a);
    print_world();
    printf("# peak %.1f dB, rms %.1f dB, max voices %u; notes %u (off the set %u), strong %u (off the chord %u), "
           "pews %u, booms %u, groans %u, tinkles %u, phrases %u\n",
           db(a.peak), rms_db(&a), (unsigned)a.maxv, n_notes, off_set, n_strong, off_chord, n_pews, n_booms, n_groans,
           n_tinkles, n_phrases);
    return 0;
}

static int hours(int st, int h)
{
    int i;
    ear(st, 0);
    en_init();
    style(st);
    en_play(1);
    {
        stats_t a = {0};
        run(0.05, &a);
    }
    print_world();
    for (i = 0; i < h; i++) {
        stats_t a = {0};
        en_ff(60);
        run(0.05, &a);
        print_world();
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
        printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), rms_db(&a));
    }
    en_init();
    style(0);
    en_play(1);
    snprintf(path, sizeof path, "%s/00-listen.wav", dir);
    memset(&a, 0, sizeof a);
    wav_open(path);
    run(180.0, &a);
    wav_close();
    printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), rms_db(&a));
    return 0;
}

static int one_wav(int st, double sec, const char *path, const char *mix, const char *ev)
{
    stats_t a = {0};
    en_init();
    style(st);
    if (mix) {
        int m[4] = {80, 56, 80, 80}, k;
        sscanf(mix, "%d,%d,%d,%d", &m[0], &m[1], &m[2], &m[3]);
        for (k = 0; k < 4; k++)
            en_set(P_MICE + k, m[k]);
    }
    en_play(1);
    wav_open(path);
    if (ev) {
        run(2.0, &a);
        en_event(atoi(ev));
    }
    run(sec, &a);
    wav_close();
    printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), rms_db(&a));
    return 0;
}

static double rms_of(int st, int mixmask, double warm, double sec)   /* the mix: bit k on (default level) */
{
    stats_t a = {0};
    int k;
    en_init();
    style(st);
    for (k = 0; k < 4; k++)
        en_set(P_MICE + k, (mixmask >> k & 1) ? en_param_info(P_MICE + k)->def : 0);
    en_play(1);
    run(warm, &a);
    memset(&a, 0, sizeof a);
    run(sec, &a);
    return rms_db(&a);
}

/* each preset's level over a long run (a minute's warm-up, then MIN minutes): within 4 dB of each other */
static double levels(int minutes, int print)
{
    double lo = 1e9, hi = -1e9;
    int i;
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0};
        double r;
        ear(i, 0);
        en_init();
        style(i);
        en_play(1);
        run(60.0, &a);
        memset(&a, 0, sizeof a);
        run(60.0 * minutes, &a);
        r = rms_db(&a);
        if (print)
            printf("  %-16s %d min: rms %5.1f dB, peak %5.1f dB\n", en_style_name(i), minutes, r, db(a.peak));
        lo = r < lo ? r : lo;
        hi = r > hi ? r : hi;
    }
    if (print)
        printf("  spread %.1f dB\n", hi - lo);
    return hi - lo;
}

int main(int argc, char **argv)
{
    int i;
    if (argc > 3 && !strncmp(argv[1], "dump", 4))
        return dump(atoi(argv[2]), atoi(argv[3]), argc > 4 ? atoi(argv[4]) : 0, argv[1][4] ? 2 : 1);
    if (argc > 3 && !strcmp(argv[1], "hours"))
        return hours(atoi(argv[2]), atoi(argv[3]));
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 4 && !strcmp(argv[1], "wav"))
        return one_wav(atoi(argv[2]), atof(argv[3]), argv[4], argc > 5 ? argv[5] : 0, argc > 6 ? argv[6] : 0);
    if (argc > 2 && !strcmp(argv[1], "mix")) {
        int s = atoi(argv[2]);
        printf("%s mix rms: all %.1f, ice %.1f, air %.1f, drone %.1f, sky %.1f, none %.1f dB\n", en_style_name(s),
               rms_of(s, 15, 30.0, 60.0), rms_of(s, 1, 30.0, 60.0), rms_of(s, 2, 30.0, 60.0), rms_of(s, 4, 30.0, 60.0),
               rms_of(s, 8, 30.0, 60.0), rms_of(s, 0, 30.0, 60.0));
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "levels"))
        return levels(argc > 2 ? atoi(argv[2]) : 10, 1) > 4.0;
    /* the tunings and the chords */
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS], ch[3];
        int k, n = en_style_nset(i), a, b, path;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "style %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 16, "name %s too long", en_style_name(i));
        for (a = 0; a < n; a++)
            for (b = 0; b < n; b++) {
                int d = ((en_deg_cents(i, b) - en_deg_cents(i, a)) % 1200 + 1200) % 1200;
                CHECK(a == b || d > 150, "%s: a semitone in the set (%d, %d)", en_style_name(i), a, b);
            }
        for (k = i + 1; k < EN_NSTYLES; k++)
            CHECK(strcmp(en_style_name(i), en_style_name(k)), "two presets named %s", en_style_name(i));
        cur_style = i;
        for (path = 0; path < 2; path++)
            for (k = 0; k < en_style_nchord(i, path); k++) {
                int j;
                en_style_chord(i, path, k, ch);
                for (j = 0; j < 3; j++) {
                    int iv = ((ch[j] - ch[0]) % 1200 + 1200) % 1200;
                    CHECK(in_set(en_style_tonic(i) * 100 + ch[j]), "%s: chord tone %d not in the set",
                          en_style_name(i), ch[j]);
                    CHECK(!(iv > 60 && iv < 160), "%s: a minor ninth over the root", en_style_name(i));
                }
            }
    }
    /* every note over 20 minutes (fast): in the set; the strong ones on the chord; phrases come and go */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0};
        ear(i, 0);
        ear_reset();
        en_init();
        style(i);
        en_play(1);
        run(1200.0, &a);
        printf("  %-16s 20 min: %u phrases, %u chords, %u notes (%u off the set), %u strong (%u off the chord), %u "
               "pews, %u booms, %u groans, %u tinkles\n",
               en_style_name(i), n_phrases, n_chords, n_notes, off_set, n_strong, off_chord, n_pews, n_booms,
               n_groans, n_tinkles);
        CHECK(n_phrases >= 12, "%s: %u phrases in 20 min", en_style_name(i), n_phrases);
        CHECK(n_chords >= 10, "%s: the chord hardly moves (%u)", en_style_name(i), n_chords);
        CHECK(off_set == 0, "%s: notes off the set", en_style_name(i));
        CHECK(off_chord == 0, "%s: strong notes off the chord", en_style_name(i));
        CHECK(n_booms + n_groans >= 4, "%s: the lake hardly booms (%u)", en_style_name(i), n_booms + n_groans);
    }
    /* the worlds: fresh ones valid; a day keeps them valid, moves the cold, brings events */
    for (i = 0; i < EN_NSTYLES; i++) {
        en_world_t w, w0;
        int hr, cmin = 1000, cmax = 0;
        ear(i, 0);
        en_world_fresh(i, &w0);
        CHECK(en_world_valid(&w0, i), "%s: fresh world invalid", en_style_name(i));
        CHECK(!en_world_valid(&w0, (i + 1) % EN_NSTYLES), "%s: world valid for another preset", en_style_name(i));
        en_init();
        style(i);
        en_play(1);
        for (hr = 0; hr < 24; hr++) {
            stats_t a = {0};
            en_ff(60);
            run(0.3, &a);
            en_world_get(&w);
            CHECK(en_world_valid(&w, i), "%s: world invalid after %d h", en_style_name(i), hr);
            cmin = w.cold < cmin ? w.cold : cmin;
            cmax = w.cold > cmax ? w.cold : cmax;
        }
        printf("  %-16s a day: cold %d..%d, %u auroras, %u snaps, %u skaters\n", en_style_name(i), cmin, cmax,
               w.auroras, w.snaps, w.skaters);
        CHECK(cmax - cmin >= 100, "%s: the cold hardly moves in a day", en_style_name(i));
        CHECK(w.auroras + w.snaps + w.skaters >= 4, "%s: hardly any events in a day", en_style_name(i));
    }
    /* every preset: sound within seconds, bounded over a long run, nothing NaN */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0}, b = {0};
        uint32_t n0;
        ear(i, 0);
        en_init();
        style(i);
        en_play(1);
        run(60.0, &a);
        n0 = en_notes_played;
        run(540.0, &b);
        printf("%-16s first minute rms %5.1f dB peak %5.1f dB; next 9 min peak %5.1f dB, rms %5.1f dB, notes/min %4.1f, "
               "voices %u\n",
               en_style_name(i), rms_db(&a), db(a.peak), db(b.peak), rms_db(&b), (double)(en_notes_played - n0) / 9.0,
               (unsigned)(a.maxv > b.maxv ? a.maxv : b.maxv));
        CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
        CHECK(rms_db(&a) > -40.0, "%s: too quiet", en_style_name(i));
        CHECK(rms_db(&b) > -36.0 && rms_db(&b) < -14.0, "%s: level %.1f", en_style_name(i), rms_db(&b));
        CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
    }
    CHECK(levels(8, 1) <= 4.0, "the presets' levels spread over 4 dB");
    /* events: each sounds; everything up stays bounded; everything down still plays */
    for (i = 0; i < EN_NSTYLES; i += 3) {
        stats_t a = {0};
        uint32_t n0;
        int k;
        ear(i, 0);
        en_init();
        style(i);
        for (k = 0; k < P_NPARAMS; k++)
            en_set(k, en_param_info(k)->hi);
        en_play(1);
        run(5.0, &a);
        n0 = en_notes_played;
        en_event(EV_SNAP);
        run(160.0, &a);
        CHECK(en_notes_played > n0 + 10, "%s: the cold snap silent", en_style_name(i));
        en_event(EV_AURORA);
        en_event(EV_SKATER);
        run(240.0, &a);
        printf("%-16s everything up, every event: peak %.1f dB, voices %u\n", en_style_name(i), db(a.peak), a.maxv);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "%s everything up: peak %.1f", en_style_name(i), db(a.peak));
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->lo);
        memset(&a, 0, sizeof a);
        run(180.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything down");
        CHECK(db(a.peak) > -60.0, "%s everything down still plays: %.1f", en_style_name(i), db(a.peak));
    }
    /* resting: silence; playing again: sound */
    {
        stats_t a = {0}, b = {0};
        ear(0, 0);
        en_init();
        style(0);
        en_play(1);
        run(30.0, &a);
        en_play(0);
        run(30.0, &a);
        run(2.0, &b);
        CHECK(db(b.peak) < -70.0, "rested: peak %.1f dB", db(b.peak));
        en_play(1);
        memset(&b, 0, sizeof b);
        run(20.0, &b);
        CHECK(rms_db(&b) > -50.0, "resumed: rms %.1f", rms_db(&b));
    }
    /* a key: a pew onto the nearest note, rings away */
    {
        stats_t a = {0};
        uint32_t n0;
        ear(5, 0);
        en_init();
        style(5);
        en_play(0);
        run(3.0, &a);
        memset(&a, 0, sizeof a);
        n0 = en_notes_played;
        en_note(65, 100);
        run(2.0, &a);
        CHECK(en_notes_played == n0 + 1, "a key: no pew");
        CHECK(db(a.peak) > -40.0, "a key: peak %.1f dB", db(a.peak));
        en_note(65, 0);
        run(20.0, &a);
        memset(&a, 0, sizeof a);
        run(1.0, &a);
        CHECK(db(a.peak) < -60.0, "a key rang away: still %.1f dB", db(a.peak));
    }
    /* the mix: each part alone sounds; all off is silence */
    for (i = 0; i < EN_NSTYLES; i += 4) {
        double all = rms_of(i, 15, 30.0, 60.0), none = rms_of(i, 0, 30.0, 60.0), ic = rms_of(i, 1, 30.0, 60.0);
        double ai = rms_of(i, 2, 30.0, 60.0), dr = rms_of(i, 4, 30.0, 60.0), sk = rms_of(i, 8, 30.0, 60.0);
        printf("%-16s mix rms: all %.1f, ice %.1f, air %.1f, drone %.1f, sky %.1f, none %.1f dB\n", en_style_name(i),
               all, ic, ai, dr, sk, none);
        CHECK(none < -100.0, "%s: all off still sounds (%.1f)", en_style_name(i), none);
        CHECK(ic > -50.0 && ai > -60.0 && dr > -50.0 && sk > -60.0, "%s: a part alone silent", en_style_name(i));
    }
    /* all off while it plays (a key too): silence within seconds */
    {
        stats_t a = {0};
        int k;
        en_init();
        style(0);
        en_play(1);
        run(40.0, &a);
        for (k = 0; k < 4; k++)
            en_set(P_MICE + k, 0);
        en_note(62, 100);
        run(12.0, &a);                           /* (the lake rings away first) */
        memset(&a, 0, sizeof a);
        run(15.0, &a);
        printf("all off mid-run: peak %.1f dB\n", db(a.peak));
        CHECK(db(a.peak) < -100.0, "all off mid-run still sounds (%.1f dB)", db(a.peak));
    }
    /* the cost: ns a frame, each preset as it is, then dense with every event going */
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
                    en_set(P_ICE, 100);
                    en_set(P_BOOMS, 100);
                    en_set(P_PACE, 100);
                    en_set(P_ECHO, 100);
                    en_set(P_MAIR, 100);
                    en_set(P_MSKY, 100);
                }
                en_play(1);
                for (b = 0; b < 3000; b++)
                    en_render(buf, 256, 4096);
                if (pass) {
                    en_event(EV_SNAP);
                    en_event(EV_SKATER);
                    en_event(EV_AURORA);
                }
                t0 = now();
                for (b = 0; b < 12000; b++) {
                    en_render(buf, 256, 4096);
                    mv = en_voices > mv ? en_voices : mv;
                }
                dt = (now() - t0) / (12000.0 * 256.0) * 1e9;
                printf("  %-16s %s%.1f ns/frame, %d voices at most\n", en_style_name(i), pass ? "dense: " : "", dt, mv);
                if (dt > worst)
                    worst = dt, wi = i + pass * 100;
            }
        printf("render: busiest %s%s %.1f ns/frame (AMB-1 Low Tide ~168)\n", en_style_name(wi % 100),
               wi >= 100 ? " (dense)" : "", worst);
    }
    printf(fails ? "ice_test: %d FAILED\n" : "ice_test: all passed\n", fails);
    return fails != 0;
}
