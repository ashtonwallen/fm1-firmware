/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * RAINFOREST CANOPY: ashtonwallen, 2026 */
/* The place on the host: the presets' sets and chords (no semitones in a set, every chord tone in its set, the bass
 * lowest), the worlds (fresh ones valid, a day of weather cycles through every phase and keeps everything in range),
 * the music (every tuned note in the set, frogs and drips both busy), and the render: every preset makes sound, nothing
 * is NaN, the peaks stay under -1 dBFS, the loudness holds steady through the weather and between presets, resting is
 * silent, the keys play, events sound, each mix part alone sounds and all off is silence. Then the render's cost in ns
 * a frame (the CPU check: compare with AMB-1's busiest piece).
 *   canopy_test                          the checks
 *   canopy_test dump STYLE MINUTES [V]   what a preset plays: chords, drips, runs, birds, events (V 2: every frog too)
 *   canopy_test levels STYLE MINUTES     the loudness every 30 s, with the weather
 *   canopy_test demos DIR                the demo clips: NN-<preset>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   canopy_test wav STYLE SEC FILE [MIX] one preset from power-on (MIX: four levels, "80,80,80,80") */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "canopy.h"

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

/* ---- the ear */
static const char *const ROLE[] = {"pad", "drip", "run", "frog", "cricket", "bird", "key"};
static int cur_style, verbose;
static uint32_t n_role[8], bad_set, n_chords, n_events, n_showers, n_howls, n_birds;
static int in_set(int st, int cents)
{
    int d;
    for (d = 0; d < 60; d++) {                   /* by pitch class: bass tones go below the set's first degree */
        int e = ((en_deg_cents(st, d) - cents) % 1200 + 1200) % 1200;
        if (e <= 2 || e >= 1198)
            return 1;
    }
    return 0;
}
static void dbg_note(uint32_t ms, int cents, float vel, int role, int idx)
{
    char t[24];
    n_role[role]++;
    if (role != R_PAD && role != R_CRICKET && !in_set(cur_style, cents) && bad_set++ < 3) {
        cname(cents, t);
        printf("    off the set: %s (%d cents) %s %d\n", t, cents, ROLE[role], idx);
    }
    if (verbose && (verbose > 1 || (role != R_FROG && role != R_CRICKET))) {
        cname(cents, t);
        printf("%3u:%04.1f  %-8s %.2f %-7s %d\n", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0, t, (double)vel,
               ROLE[role], idx);
    }
}
static void dbg_chord(uint32_t ms, const int16_t *tones, int n)
{
    char t[24];
    int k;
    n_chords++;
    for (k = 0; k < n; k++)
        if (!in_set(cur_style, tones[k]) && bad_set++ < 3)
            printf("    off the set: chord tone %d cents\n", tones[k]);
    if (verbose) {
        printf("%3u:%04.1f  ---- chord", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0);
        for (k = 0; k < n; k++) {
            cname(tones[k], t);
            printf(" %s", t);
        }
        printf("\n");
    }
}
static void dbg_event(uint32_t ms, int kind, const char *what)
{
    n_events++;
    if (kind == EV_SHOWER)
        n_showers++;
    if (kind == EV_HOWL)
        n_howls++;
    if (kind == EV_BIRD)
        n_birds++;
    if (verbose)
        printf("%3u:%04.1f  ==== %s (rain %.2f, wet %.2f)\n", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0, what,
               (double)en_rain, (double)en_wet);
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
    memset(n_role, 0, sizeof n_role);
    bad_set = n_chords = n_events = n_showers = n_howls = n_birds = 0;
}

static void print_world(int st)
{
    en_world_t w;
    int i;
    char t[24];
    en_world_get(&w);
    printf("# world: %u min, %s (%u of %u min), rain %u, wet %u, river %u, showers %u, howls %u | leaves:",
           (unsigned)w.minutes, en_phase_name(w.phase), w.ph_left, w.ph_len, w.rain, w.wet, w.river, w.showers,
           w.howls);
    for (i = 0; i < EN_NLEAF; i++) {
        cname(en_deg_cents(st, w.leaf[i]), t);
        printf(" %s", t);
    }
    printf("\n");
}

static int dump(int st, int minutes, int v)
{
    stats_t a = {0};
    ear(st, v ? v : 1);
    en_init();
    style(st);
    en_play(1);
    run(0.05, &a);
    printf("# %s: %s on %s, %s\n", en_style_name(st), en_style_scale(st), EN_NOTE_NAME[en_style_tonic(st) % 12],
           en_tod_name(en_style_tod(st)));
    print_world(st);
    run(60.0 * minutes, &a);
    print_world(st);
    printf("# peak %.1f dB, rms %.1f dB; pad %u drips %u runs %u frog calls %u crickets %u birds %u; off the set %u\n",
           db(a.peak), rms_db(&a), n_role[R_PAD], n_role[R_DRIP], n_role[R_RUN], n_role[R_FROG], n_role[R_CRICKET],
           n_role[R_BIRD], bad_set);
    return 0;
}

/* the loudness in 30 s windows over a run (Drift as given): min, max, mean (dB, power) */
static void loudness(int st, int minutes, int drift, int print, double *lo, double *hi, double *mean, double *pk)
{
    int w, nw = minutes * 2;
    double sum = 0.0;
    ear(st, 0);
    en_init();
    style(st);
    en_set(P_DRIFT, drift);
    en_play(1);
    {
        stats_t a = {0};
        run(20.0, &a);
    }
    *lo = 1e9, *hi = -1e9, *pk = -1e9;
    for (w = 0; w < nw; w++) {
        stats_t a = {0};
        double r;
        run(30.0, &a);
        r = rms_db(&a);
        sum += a.sum2 / a.n;
        *lo = r < *lo ? r : *lo;
        *hi = r > *hi ? r : *hi;
        *pk = db(a.peak) > *pk ? db(a.peak) : *pk;
        if (print)
            printf("%5.1f min  %-11s rain %.2f wet %.2f  rms %5.1f dB  peak %5.1f dB  frogs %02x\n", (w + 1) * 0.5,
                   en_phase_name(en_phase), (double)en_rain, (double)en_wet, r, db(a.peak), en_frogs_on);
    }
    *mean = 10.0 * log10(sum / nw + 1e-20);
}
static int levels(int st, int minutes)
{
    double lo, hi, mean, pk;
    loudness(st, minutes, 50, 1, &lo, &hi, &mean, &pk);
    printf("# %s: 30 s loudness %.1f .. %.1f dB (spread %.1f), mean %.1f dB, peak %.1f dB\n", en_style_name(st), lo, hi,
           hi - lo, mean, pk);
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

static int one_wav(int st, double sec, const char *path, const char *mix)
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
    en_play(1);
    wav_open(path);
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
        en_set(P_MRAIN + k, (mixmask >> k & 1) ? en_param_info(P_MRAIN + k)->def : 0);
    en_play(1);
    run(warm, &a);
    memset(&a, 0, sizeof a);
    run(sec, &a);
    return rms_db(&a);
}

/* each part alone, at the start (easing), in a steaming spell, and in a downpour */
static int stems(int st)
{
    static const char *const N[5] = {"rain", "frogs", "drips", "forest", "all"};
    int m, ph;
    for (ph = 0; ph < 3; ph++) {
        printf("%-9s", ph == 0 ? "easing" : ph == 1 ? "steaming" : "downpour");
        for (m = 0; m < 5; m++) {
            stats_t a = {0};
            int k;
            ear(st, 0);
            en_init();
            style(st);
            for (k = 0; k < 4; k++)
                en_set(P_MRAIN + k, (m == 4 || m == k) ? EN_MIX0 : 0);
            en_play(1);
            if (ph == 1)
                en_event(EV_CLEAR);
            if (ph == 2)
                en_event(EV_SHOWER);
            run(ph ? 70.0 : 10.0, &a);
            memset(&a, 0, sizeof a);
            run(30.0, &a);
            printf("  %s %5.1f (pk %5.1f)", N[m], rms_db(&a), db(a.peak));
        }
        printf("\n");
    }
    return 0;
}

int main(int argc, char **argv)
{
    int i;
    if (argc > 2 && !strcmp(argv[1], "stems"))
        return stems(atoi(argv[2]));
    if (argc > 3 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), atoi(argv[3]), argc > 4 ? atoi(argv[4]) : 0);
    if (argc > 3 && !strcmp(argv[1], "levels"))
        return levels(atoi(argv[2]), atoi(argv[3]));
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 4 && !strcmp(argv[1], "wav"))
        return one_wav(atoi(argv[2]), atof(argv[3]), argv[4], argc > 5 ? argv[5] : 0);
    /* the sets and the chords */
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS], c[4];
        int k, a, b, ch;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "style %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 16, "name %s too long", en_style_name(i));
        for (a = 0; a < EN_NSET; a++)
            for (b = 0; b < EN_NSET; b++) {
                int d = ((en_deg_cents(i, b) - en_deg_cents(i, a)) % 1200 + 1200) % 1200;
                CHECK(a == b || d > 150, "%s: a semitone in the set (%d, %d)", en_style_name(i), a, b);
            }
        for (k = i + 1; k < EN_NSTYLES; k++)
            CHECK(strcmp(en_style_name(i), en_style_name(k)), "two presets named %s", en_style_name(i));
        for (ch = 0; ch < 4; ch++) {
            en_chord_tones(i, ch, c);
            for (k = 0; k < 4; k++) {
                int in = 0, d;
                for (d = 0; d < EN_NSET; d++)
                    if (((c[k] - en_deg_cents(i, d)) % 1200 + 1200) % 1200 == 0)
                        in = 1;
                CHECK(in, "%s: chord %d tone %d not in the set", en_style_name(i), ch, c[k]);
                CHECK(k == 0 || c[k] > c[0] + 400, "%s: chord %d: tone %d crowds the bass", en_style_name(i), ch, k);
                CHECK(c[k] >= 3600, "%s: chord %d too low", en_style_name(i), ch);
            }
        }
    }
    /* the worlds: fresh ones valid, and a day's weather (fast) */
    for (i = 0; i < EN_NSTYLES; i++) {
        en_world_t w, w0;
        int hr, phases = 0, lastph = -1;
        uint16_t minwet = 1000, maxwet = 0;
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
            run(0.05, &a);
            en_world_get(&w);
            CHECK(en_world_valid(&w, i), "%s: world invalid after %d min", en_style_name(i), hr * 10);
            if (w.phase != lastph)
                phases++, lastph = w.phase;
            minwet = w.wet < minwet ? w.wet : minwet;
            maxwet = w.wet > maxwet ? w.wet : maxwet;
        }
        printf("  %-16s a day: %u showers, %d phase changes seen, wet %u..%u, river %u\n", en_style_name(i), w.showers,
               phases, minwet, maxwet, w.river);
        CHECK(w.showers >= 8, "%s: %u showers in a day", en_style_name(i), w.showers);
        CHECK(maxwet - minwet > 300, "%s: the leaves never dry or never soak", en_style_name(i));
    }
    /* the music: every tuned note in the set; frogs, drips and the pad all playing */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0};
        ear(i, 0);
        ear_reset();
        en_init();
        style(i);
        en_set(P_DRIFT, 100);
        en_play(1);
        run(1200.0, &a);
        printf("  %-16s 20 min (drift x4): %u chords, %u drips, %u runs, %u frog calls, %u crickets, %u bird notes, "
               "%u showers, %u howls; off the set %u\n",
               en_style_name(i), n_chords, n_role[R_DRIP], n_role[R_RUN], n_role[R_FROG], n_role[R_CRICKET],
               n_role[R_BIRD], n_showers, n_howls, bad_set);
        CHECK(bad_set == 0, "%s: notes off the set", en_style_name(i));
        CHECK(n_chords >= 8, "%s: the pad hardly moves", en_style_name(i));
        CHECK(n_role[R_DRIP] > 60, "%s: hardly any drips (%u)", en_style_name(i), n_role[R_DRIP]);
        CHECK(n_role[R_FROG] > 300, "%s: hardly any frogs (%u)", en_style_name(i), n_role[R_FROG]);
        CHECK(n_showers >= 1, "%s: no shower in 20 min at x4", en_style_name(i));
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "%s: peak %.1f", en_style_name(i), db(a.peak));
    }
    /* the loudness: through the weather (30 s windows over two cycles at x4), and between presets */
    {
        double means[EN_NSTYLES], mlo = 1e9, mhi = -1e9;
        for (i = 0; i < EN_NSTYLES; i++) {
            double lo, hi, mean, pk;
            loudness(i, 24, 100, 0, &lo, &hi, &mean, &pk);
            means[i] = mean;
            mlo = mean < mlo ? mean : mlo;
            mhi = mean > mhi ? mean : mhi;
            printf("  %-16s loudness %.1f .. %.1f dB (spread %.1f), mean %.1f, peak %.1f dB\n", en_style_name(i), lo,
                   hi, hi - lo, mean, pk);
            CHECK(hi - lo < 6.5, "%s: loudness swings %.1f dB", en_style_name(i), hi - lo);
            CHECK(pk < -1.0, "%s: peak %.1f", en_style_name(i), pk);
            CHECK(mean > -32.0 && mean < -16.0, "%s: level %.1f", en_style_name(i), mean);
        }
        printf("  presets' loudness %.1f .. %.1f dB\n", mlo, mhi);
        CHECK(mhi - mlo < 4.0, "presets' loudness %.1f apart", mhi - mlo);
        (void)means;
    }
    /* events: each sounds; everything up stays bounded; everything down still plays */
    for (i = 0; i < EN_NSTYLES; i += 3) {
        stats_t a = {0};
        uint32_t d0;
        int k;
        ear(i, 0);
        ear_reset();
        en_init();
        style(i);
        for (k = 0; k < P_NPARAMS; k++)
            en_set(k, en_param_info(k)->hi);
        en_play(1);
        run(5.0, &a);
        d0 = en_drops;
        en_event(EV_SHOWER);
        run(120.0, &a);
        CHECK(en_drops > d0 + 50000, "%s: the shower hardly rains (%u)", en_style_name(i), en_drops - d0);
        en_event(EV_HOWL);
        en_event(EV_BIRD);
        en_event(EV_CLEAR);
        run(180.0, &a);
        CHECK(n_howls >= 1 && n_birds >= 1, "%s: the calls silent", en_style_name(i));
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
    /* a key: a drip on the nearest note of the set, even resting */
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
        run(1.0, &a);
        CHECK(en_notes_played == n0 + 1, "a key: no drip");
        CHECK(db(a.peak) > -40.0, "a key: peak %.1f dB", db(a.peak));
        run(15.0, &a);
        memset(&a, 0, sizeof a);
        run(1.0, &a);
        CHECK(db(a.peak) < -60.0, "a key: still %.1f dB", db(a.peak));
    }
    /* the mix: each part alone sounds; all off is silence */
    for (i = 0; i < EN_NSTYLES; i += 4) {
        double all = rms_of(i, 15, 30.0, 60.0), none = rms_of(i, 0, 30.0, 60.0), rn = rms_of(i, 1, 30.0, 60.0);
        double fg = rms_of(i, 2, 30.0, 60.0), dr = rms_of(i, 4, 30.0, 60.0), fo = rms_of(i, 8, 30.0, 60.0);
        printf("%-16s mix rms: all %.1f, rain %.1f, frogs %.1f, drips %.1f, forest %.1f, none %.1f dB\n",
               en_style_name(i), all, rn, fg, dr, fo, none);
        CHECK(none < -100.0, "%s: all off still sounds (%.1f)", en_style_name(i), none);
        CHECK(rn > -50.0 && fg > -60.0 && dr > -50.0 && fo > -65.0, "%s: a part alone silent", en_style_name(i));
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
        run(12.0, &a);                           /* (the echo rings away first) */
        memset(&a, 0, sizeof a);
        run(15.0, &a);
        printf("all off mid-run: peak %.1f dB\n", db(a.peak));
        CHECK(db(a.peak) < -100.0, "all off mid-run still sounds (%.1f dB)", db(a.peak));
    }
    /* the cost: ns a frame, each preset as it is, then dense (a downpour, every part up, every call going) */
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
                    en_set(P_CHORUS, 100);
                    en_set(P_LEAVES, 100);
                    en_set(P_PULSE, 100);
                    en_set(P_CALLS, 100);
                    en_set(P_MRAIN, 100);
                    en_set(P_MFOREST, 100);
                }
                en_play(1);
                if (pass)
                    en_event(EV_SHOWER);
                for (b = 0; b < 3000; b++)
                    en_render(buf, 256, 4096);
                if (pass)
                    en_event(EV_HOWL);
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
    printf(fails ? "canopy_test: %d FAILED\n" : "canopy_test: all passed\n", fails);
    return fails != 0;
}
