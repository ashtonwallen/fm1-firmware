/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * TIN ROOF: ashtonwallen, 2026 */
/* The place on the host: the presets' chime sets (no semitone between any two rods, the drone's tones in the set),
 * the worlds (fresh ones valid, a day of storms keeps them valid and brings storms, thunder and the kettle), the
 * chimes (busier in gusts and storms, quiet in lulls), and the render: every preset makes sound, nothing is NaN, the
 * peaks stay under -1 dBFS over long runs, resting is silent, the keys strike, events sound, each mix part alone
 * sounds and all off is silence. Then the render's cost in ns a frame (the CPU check: compare with AMB-1's busiest
 * piece, Low Tide, timed the same way: app/build/bench/).
 *   roof_test                          the checks
 *   roof_test dump STYLE MINUTES       what a preset plays, strike by strike, with the storm and the events
 *   roof_test parts STYLE MINUTES      each mix part's level, minute by minute
 *   roof_test demos DIR                the demo clips: NN-<preset>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   roof_test wav STYLE SEC FILE [MIX] [FF] one preset from power-on (MIX: four levels, "80,80,80,80"; FF minutes on first) */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "roof.h"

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
static double rms(const stats_t *s) { return db(sqrt(s->sum2 / (s->n ? s->n : 1))); }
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

/* ---- the ear: strikes and events as they come */
static const char *const ROLE[] = {"chime", "key", "DRONE", "kettle"};
static const char *const PH[] = {"lull", "build", "PEAK", "pass"};
static int cur_style, verbose;
static uint32_t n_strikes, n_events, n_thunder, n_kettle, n_gust, n_storm, n_drone, n_bad;
static uint32_t rod_hits[EN_NROD];
static void dbg_note(uint32_t ms, int cents, float vel, int role, int rod)
{
    char t[24];
    if (role == R_CHIME || role == R_KEY) {
        n_strikes++;
        if (rod >= 0 && rod < EN_NROD) {
            rod_hits[rod]++;
            if (cents != en_rod_cents(cur_style, rod))
                n_bad++;
        }
    }
    if (role == R_DRONE)
        n_drone++;
    if (verbose) {
        cname(cents, t);
        printf("%3u:%04.1f  %-7s %.2f %-6s r%d\n", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0, t, (double)vel,
               ROLE[role], rod);
    }
}
static void dbg_event(uint32_t ms, int kind, const char *what)
{
    n_events++;
    n_thunder += kind == EV_THUNDER;
    n_kettle += kind == EV_KETTLE;
    n_gust += kind == EV_GUST;
    n_storm += kind == EV_STORM;
    if (verbose)
        printf("%3u:%04.1f  ==== %s (rain %.2f wind %.2f)\n", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0, what,
               (double)en_rain, (double)en_wind);
}
static void ear(int st, int v)
{
    cur_style = st;
    verbose = v;
    en_dbg_note = dbg_note;
    en_dbg_event = dbg_event;
}
static void ear_reset(void)
{
    n_strikes = n_events = n_thunder = n_kettle = n_gust = n_storm = n_drone = n_bad = 0;
    memset(rod_hits, 0, sizeof rod_hits);
}

static void print_world(void)
{
    en_world_t w;
    en_world_get(&w);
    printf("# world: %u min, %s (%u of %u min left), rain %u, wind %u, gutters %u, peak %u, storms %u, thunders %u, "
           "kettles %u, gusts %u, fire %u\n",
           (unsigned)w.minutes, PH[w.phase & 3], w.ph_left, w.ph_len, w.rain, w.wind, w.gutter, w.peak, w.storms,
           w.thunders, w.kettles, w.gusts, w.fire);
}

static int dump(int st, int minutes, int seed)
{
    stats_t a = {0};
    int m, r;
    char t[24];
    ear(st, 1);
    en_init();
    style(st);
    if (seed)
        en_ff(seed * 37);
    en_play(1);
    run(0.05, &a);
    printf("# %s: %s on %s, %s. rods:", en_style_name(st), en_style_scale(st), EN_NOTE_NAME[en_style_tonic(st) % 12],
           en_style_time(st));
    for (r = 0; r < en_style_nrod(st); r++) {
        cname(en_rod_cents(st, r), t);
        printf(" %s", t);
    }
    cname(en_drone_cents(st, 0), t);
    printf(" | drone %s", t);
    cname(en_drone_cents(st, 1), t);
    printf("/%s\n", t);
    print_world();
    for (m = 0; m < minutes; m++) {
        uint32_t s0 = n_strikes;
        stats_t b = {0};
        run(60.0, &b);
        printf("# minute %d: %u strikes, rain %.2f, wind %.2f, gutters %.2f, %s, rms %.1f dB, peak %.1f dB\n", m + 1,
               n_strikes - s0, (double)en_rain, (double)en_wind, (double)en_gutter, PH[en_phase & 3], rms(&b),
               db(b.peak));
    }
    print_world();
    printf("# rods struck:");
    for (r = 0; r < en_style_nrod(st); r++)
        printf(" %u", rod_hits[r]);
    printf("\n");
    return 0;
}

/* each part alone at its default, minute by minute */
static int parts(int st, int minutes)
{
    int m, k;
    stats_t s[4];
    ear(st, 0);
    printf("# %s: each part's rms a minute (rain, chimes, storm, cabin)\n", en_style_name(st));
    for (m = 0; m < minutes; m++) {
        for (k = 0; k < 4; k++) {
            int j;
            memset(&s[k], 0, sizeof s[k]);
            en_init();
            style(st);
            for (j = 0; j < 4; j++)
                en_set(P_MRAIN + j, j == k ? EN_MIX0 : 0);
            en_ff(m);
            en_play(1);
            run(5.0, &s[k]);
            memset(&s[k], 0, sizeof s[k]);
            run(25.0, &s[k]);
        }
        printf("  minute %3d: %6.1f %6.1f %6.1f %6.1f dB  (rain %.2f wind %.2f)\n", m, rms(&s[0]), rms(&s[1]),
               rms(&s[2]), rms(&s[3]), (double)en_rain, (double)en_wind);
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
        en_ff(14 + 3 * i % 11);                  /* (into the storm a way: a moment with rain and wind in it) */
        en_play(1);
        run(30.0, &a);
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

static int one_wav(int st, double sec, const char *path, const char *mix, int ffm)
{
    stats_t a = {0};
    en_init();
    style(st);
    if (mix) {
        int m[4] = {80, 80, 80, 80}, k;
        sscanf(mix, "%d,%d,%d,%d", &m[0], &m[1], &m[2], &m[3]);
        for (k = 0; k < 4; k++)
            en_set(P_MRAIN + k, m[k]);
    }
    if (ffm)
        en_ff(ffm);
    en_play(1);
    wav_open(path);
    run(sec, &a);
    wav_close();
    printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), rms(&a));
    return 0;
}

static double rms_of(int st, int mixmask, int ffm, double warm, double sec)   /* the mix: bit k on (default level) */
{
    stats_t a = {0};
    int k;
    en_init();
    style(st);
    for (k = 0; k < 4; k++)
        en_set(P_MRAIN + k, (mixmask >> k & 1) ? en_param_info(P_MRAIN + k)->def : 0);
    if (ffm)
        en_ff(ffm);
    en_play(1);
    en_event(EV_GUST);
    run(warm, &a);
    en_event(EV_GUST);
    memset(&a, 0, sizeof a);
    run(sec, &a);
    return rms(&a);
}

int main(int argc, char **argv)
{
    int i;
    if (argc > 3 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), atoi(argv[3]), argc > 4 ? atoi(argv[4]) : 0);
    if (argc > 3 && !strcmp(argv[1], "parts"))
        return parts(atoi(argv[2]), atoi(argv[3]));
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 4 && !strcmp(argv[1], "wav"))
        return one_wav(atoi(argv[2]), atof(argv[3]), argv[4], argc > 5 ? argv[5] : 0, argc > 6 ? atoi(argv[6]) : 0);
    /* the presets: knobs in range, names, the chime sets */
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS];
        int k, a, b, nr = en_style_nrod(i), t0 = en_style_tonic(i) * 100;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "style %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 16, "name %s too long", en_style_name(i));
        CHECK(nr >= 5 && nr <= EN_NROD, "%s: %d rods", en_style_name(i), nr);
        for (k = i + 1; k < EN_NSTYLES; k++)
            CHECK(strcmp(en_style_name(i), en_style_name(k)), "two presets named %s", en_style_name(i));
        for (a = 0; a < nr; a++) {
            int ca = en_rod_cents(i, a);
            CHECK(ca > 5400 && ca < 9000, "%s: rod %d out of a chime's range (%d)", en_style_name(i), a, ca);
            if (a)
                CHECK(ca > en_rod_cents(i, a - 1), "%s: rods out of order", en_style_name(i));
            for (b = a + 1; b < nr; b++) {       /* no two rods a semitone (or a minor ninth, a major seventh) apart */
                int d = ((en_rod_cents(i, b) - ca) % 1200 + 1200) % 1200;
                CHECK(d < 30 || (d > 150 && d < 1050), "%s: rods %d and %d rub (%d cents)", en_style_name(i), a, b, d);
            }
        }
        for (k = 0; k < 2; k++) {                /* the drone: its root in the set, low; the set fits over it */
            int c = en_drone_cents(i, k), rel = ((c - t0) % 1200 + 1200) % 1200, ok = 0;
            for (a = 0; a < nr; a++)
                if (((en_rod_cents(i, a) - t0) % 1200 + 1200) % 1200 == rel)
                    ok = 1;
            CHECK(c >= 3600 && c < 4900, "%s: drone %d out of range (%d)", en_style_name(i), k, c);
            for (a = 0; a < nr; a++) {           /* no rod a semitone over the drone's root */
                int d = ((en_rod_cents(i, a) - c) % 1200 + 1200) % 1200;
                CHECK(d < 30 || (d > 150 && d < 1050), "%s: rod %d rubs the drone %d", en_style_name(i), a, k);
            }
            CHECK(ok, "%s: drone %d not on a note of the chimes", en_style_name(i), k);
        }
    }
    /* the worlds: fresh ones valid; a day keeps them valid, brings storms that build, peak and pass */
    for (i = 0; i < EN_NSTYLES; i++) {
        en_world_t w, w0;
        int hr, seen[4] = {0}, rmin = 1000, rmax = 0;
        ear(i, 0);
        ear_reset();
        en_world_fresh(i, &w0);
        CHECK(en_world_valid(&w0, i), "%s: fresh world invalid", en_style_name(i));
        CHECK(!en_world_valid(&w0, (i + 1) % EN_NSTYLES), "%s: world valid for another preset", en_style_name(i));
        en_init();
        style(i);
        en_play(1);
        for (hr = 0; hr < 24 * 6; hr++) {
            stats_t a = {0};
            en_ff(10);
            run(0.1, &a);
            en_world_get(&w);
            CHECK(en_world_valid(&w, i), "%s: world invalid after %d min", en_style_name(i), hr * 10);
            seen[w.phase & 3] = 1;
            rmin = w.rain < rmin ? w.rain : rmin;
            rmax = w.rain > rmax ? w.rain : rmax;
        }
        printf("  %-14s a day: %u storms, rain %d..%d\n", en_style_name(i), w.storms, rmin, rmax);
        CHECK(w.storms >= 10 && w.storms <= 50, "%s: %u storms in a day", en_style_name(i), w.storms);
        CHECK(seen[0] && seen[1] && seen[2] && seen[3], "%s: a phase never seen", en_style_name(i));
        CHECK(rmax - rmin > 300, "%s: the rain hardly changes (%d..%d)", en_style_name(i), rmin, rmax);
    }
    /* every preset over an hour and a half of storm: sound, bounded, chimes busier at the height than in a lull,
     * thunder, every strike on its rod; the presets' levels within a few dB of each other */
    double lo_db = 0.0, hi_db = -300.0;
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0}, b = {0};
        uint32_t ph_strikes[4] = {0}, ph_min[4] = {0}, m;
        ear(i, 0);
        ear_reset();
        en_init();
        style(i);
        en_play(1);
        run(60.0, &a);
        for (m = 0; m < 90; m++) {
            uint32_t s0 = n_strikes;
            int ph = en_phase & 3;
            run(60.0, &b);
            ph_strikes[ph] += n_strikes - s0;
            ph_min[ph]++;
        }
        printf("%-14s first minute rms %5.1f dB; 90 min peak %5.1f dB rms %5.1f dB; strikes/min lull %.1f build %.1f "
               "peak %.1f pass %.1f; thunder %u, kettle %u, gusts %u, drone %u, voices %u\n",
               en_style_name(i), rms(&a), db(b.peak), rms(&b),
               ph_min[0] ? (double)ph_strikes[0] / ph_min[0] : -1.0, ph_min[1] ? (double)ph_strikes[1] / ph_min[1] : -1.0,
               ph_min[2] ? (double)ph_strikes[2] / ph_min[2] : -1.0, ph_min[3] ? (double)ph_strikes[3] / ph_min[3] : -1.0,
               n_thunder, n_kettle, n_gust, n_drone, b.maxv);
        CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
        CHECK(rms(&a) > -45.0, "%s: too quiet at first (%.1f)", en_style_name(i), rms(&a));
        CHECK(rms(&b) > -36.0 && rms(&b) < -14.0, "%s: level %.1f", en_style_name(i), rms(&b));
        lo_db = rms(&b) < lo_db ? rms(&b) : lo_db;
        hi_db = rms(&b) > hi_db ? rms(&b) : hi_db;
        CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
        CHECK(n_bad == 0, "%s: a strike off its rod", en_style_name(i));
        CHECK(n_strikes > 90, "%s: hardly any chimes (%u in 90 min)", en_style_name(i), n_strikes);
        if (ph_min[0] >= 3 && ph_min[2] >= 3)
            CHECK(ph_strikes[2] * ph_min[0] > ph_strikes[0] * ph_min[2], "%s: chimes no busier in the storm",
                  en_style_name(i));
    }
    printf("levels over 90 min: %.1f .. %.1f dB (range %.1f)\n", lo_db, hi_db, hi_db - lo_db);
    CHECK(hi_db - lo_db < 4.5, "the presets' levels %.1f dB apart", hi_db - lo_db);
    /* events: each sounds; everything up stays bounded; everything down still sounds */
    for (i = 0; i < EN_NSTYLES; i += 3) {
        stats_t a = {0};
        uint32_t n0;
        int k;
        ear(i, 0);
        ear_reset();
        en_init();
        style(i);
        for (k = 0; k < P_NPARAMS; k++)
            en_set(k, en_param_info(k)->hi);
        en_play(1);
        run(5.0, &a);
        n0 = en_notes_played;
        en_event(EV_STORM);
        en_event(EV_GUST);
        run(20.0, &a);
        CHECK(en_notes_played > n0 + 3, "%s: the gust silent", en_style_name(i));
        en_event(EV_THUNDER);
        en_event(EV_KETTLE);
        run(60.0, &a);
        CHECK(n_thunder >= 1 && n_kettle >= 1, "%s: thunder or kettle missing", en_style_name(i));
        en_ff(20);
        run(600.0, &a);
        printf("%-14s everything up, every event: peak %.1f dB, voices %u\n", en_style_name(i), db(a.peak), a.maxv);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "%s everything up: peak %.1f", en_style_name(i), db(a.peak));
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->lo);
        memset(&a, 0, sizeof a);
        run(180.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything down");
        CHECK(db(a.peak) > -60.0, "%s everything down still sounds: %.1f", en_style_name(i), db(a.peak));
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
        run(40.0, &a);
        run(2.0, &b);
        CHECK(db(b.peak) < -70.0, "rested: peak %.1f dB", db(b.peak));
        en_play(1);
        memset(&b, 0, sizeof b);
        run(20.0, &b);
        CHECK(rms(&b) > -50.0, "resumed: rms %.1f", rms(&b));
    }
    /* a key: strikes the nearest rod, even resting */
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
        run(3.0, &a);
        CHECK(en_notes_played == n0 + 1 && en_voices >= 1, "a key: no rod");
        CHECK(db(a.peak) > -40.0, "a key: peak %.1f dB", db(a.peak));
    }
    /* the mix: each part alone sounds (well into a storm); all off is silence */
    for (i = 0; i < EN_NSTYLES; i += 4) {
        double all = rms_of(i, 15, 25, 30.0, 60.0), none = rms_of(i, 0, 25, 30.0, 60.0);
        double ra = rms_of(i, 1, 25, 30.0, 60.0), ch = rms_of(i, 2, 25, 30.0, 60.0), st = rms_of(i, 4, 25, 30.0, 60.0);
        double cb = rms_of(i, 8, 25, 30.0, 60.0);
        printf("%-14s mix rms: all %.1f, rain %.1f, chimes %.1f, storm %.1f, cabin %.1f, none %.1f dB\n",
               en_style_name(i), all, ra, ch, st, cb, none);
        CHECK(none < -100.0, "%s: all off still sounds (%.1f)", en_style_name(i), none);
        CHECK(ra > -50.0 && ch > -55.0 && st > -70.0 && cb > -75.0, "%s: a part alone silent", en_style_name(i));
    }
    /* all off while it plays: silence within seconds */
    {
        stats_t a = {0};
        int k;
        en_init();
        style(0);
        en_play(1);
        run(40.0, &a);
        for (k = 0; k < 4; k++)
            en_set(P_MRAIN + k, 0);
        run(10.0, &a);
        memset(&a, 0, sizeof a);
        run(15.0, &a);
        printf("all off mid-run: peak %.1f dB\n", db(a.peak));
        CHECK(db(a.peak) < -100.0, "all off mid-run still sounds (%.1f dB)", db(a.peak));
    }
    /* the cost: ns a frame at a storm's height, each preset as it is, then with everything up and every event */
    {
        static int32_t buf[512];
        double worst = 0.0;
        int wi = 0, pass;
        en_dbg_note = 0;
        en_dbg_event = 0;
        for (pass = 0; pass < 2; pass++)
            for (i = 0; i < EN_NSTYLES; i++) {
                double t0, dt;
                int b, mv = 0;
                en_init();
                style(i);
                if (pass) {
                    en_set(P_WIND, 100);
                    en_set(P_STORM, 100);
                    en_set(P_DRONE, 100);
                    en_set(P_ROOM, 100);
                }
                en_ff(25);
                en_play(1);
                for (b = 0; b < 3000; b++)
                    en_render(buf, 256, 4096);
                if (pass) {
                    en_event(EV_THUNDER);
                    en_event(EV_KETTLE);
                    en_event(EV_GUST);
                }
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
    printf(fails ? "roof_test: %d FAILED\n" : "roof_test: all passed\n", fails);
    return fails != 0;
}
