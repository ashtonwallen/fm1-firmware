/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * BAMBOO RAIN: ashtonwallen, 2026 */
/* The garden on the host: the tunings (no semitones in a set), every chord's tones in its set, every tuned sound in
 * the set (drips, melody, bell, knock, stalks, warbler, frogs), the drips and the melody's strong notes on tones of
 * the chord, phrases that come; the worlds (fresh ones valid, a day of weather keeps them valid and brings showers,
 * lulls and bells); and the render: every garden makes sound, nothing is NaN, the peaks stay under -1 dBFS over long
 * runs, the gardens sit within a few dB of each other, resting is silent, the keys play, each mix part alone sounds
 * and all off is silence. Then the render's cost in ns a frame (compare with AMB-1's busiest piece).
 *   bamboo_test                          the checks
 *   bamboo_test dump STYLE MINUTES [SEED] what a garden plays, chord by chord and note by note, with the events
 *   bamboo_test hours STYLE HOURS         a garden's weather over hours (fast)
 *   bamboo_test demos DIR                 the demo clips: NN-<garden>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   bamboo_test wav STYLE SEC FILE [MIX]  one garden from power-on (MIX: four levels, "64,80,80,80")
 *   bamboo_test levels                    each garden's level and its parts' (5 min each) */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "bamboo.h"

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
    double peak, sum2, lo2, hi2;                 /* lo2, hi2: the low (< 200 Hz) and high (> 8 kHz) energy, roughly */
    uint32_t n, nan, maxv;
    double l1, h1, h2;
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
            double v = (double)buf[j] / 8388608.0, lo, hi;
            if (v != v)
                s->nan++;
            if (fabs(v) > s->peak)
                s->peak = fabs(v);
            s->sum2 += v * v;
            if (!(j & 1)) {                      /* (left: one-pole splits, low and high) */
                s->l1 += (v - s->l1) * 0.0281;   /* 200 Hz */
                lo = s->l1;
                s->h1 += (v - s->h1) * 0.68;     /* 8 kHz */
                hi = v - s->h1;
                s->lo2 += lo * lo;
                s->hi2 += hi * hi;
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
static const char *const ROLE[] = {"drip", "mel", "MEL", "BELL", "knock", "bird", "frogs", "stalk", "key", "grace"};
static int16_t cur_t[3];
static int cur_style, verbose;
static uint32_t n_notes, off_set, n_drips, off_drips, n_strong, off_strong, n_mel, n_chords, n_phrases, n_bells,
    n_knocks, n_birds, n_frogs;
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
    int tone = is_tone(cents);
    n_notes++;
    if (!en_in_set(cur_style, cents))
        off_set++;
    if (role == R_DRIP) {
        n_drips++;
        off_drips += !tone;
    }
    if (role == R_STRONG || role == R_BIRD || role == R_FROG || role == R_CLACK) {
        n_strong++;
        off_strong += !tone;
    }
    if (role == R_MEL || role == R_STRONG)
        n_mel++;
    n_bells += role == R_BELL;
    n_knocks += role == R_KNOCK;
    n_birds += role == R_BIRD;
    n_frogs += role == R_FROG;
    if (verbose && (verbose > 1 || role != R_DRIP)) {
        cname(cents, t);
        printf("%3u:%04.1f  %-8s %.2f %-6s%s%s\n", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0, t, (double)vel,
               ROLE[role], tone ? "" : "  (passing)", en_in_set(cur_style, cents) ? "" : "  OFF THE SET");
    }
}
static void dbg_chord(uint32_t ms, const int16_t *tones)
{
    char a[24], b[24], c[24];
    int t = en_style_tonic(cur_style) * 100 + 4800, k;
    memcpy(cur_t, tones, sizeof cur_t);
    n_chords++;
    for (k = 0; k < 3; k++)
        CHECK(en_in_set(en_style_i, en_style_tonic(en_style_i) * 100 + tones[k]), "%s: chord tone %d not in the set",
              en_style_name(en_style_i), tones[k]);
    if (verbose) {
        cname(t + tones[0], a);
        cname(t + tones[1], b);
        cname(t + tones[2], c);
        a[strlen(a) - 1] = 0, b[strlen(b) - 1] = 0, c[strlen(c) - 1] = 0;
        printf("%3u:%04.1f  ---- chord %s %s %s\n", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0, a, b, c);
    }
}
static uint32_t n_showers, n_lulls;
static void dbg_event(uint32_t ms, int kind, const char *what)
{
    (void)kind;
    if (!strcmp(what, "phrase"))
        n_phrases++;
    n_showers += kind == EV_SHOWER;
    n_lulls += kind == EV_LULL;
    if (verbose)
        printf("%3u:%04.1f  ==== %s (rain %.0f%%)\n", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0, what,
               (double)en_rain * 100.0);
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
    n_notes = off_set = n_drips = off_drips = n_strong = off_strong = n_mel = n_chords = n_phrases = n_bells =
        n_knocks = n_birds = n_frogs = n_showers = n_lulls = 0;
}

static void print_world(void)
{
    en_world_t w;
    en_world_get(&w);
    printf("# world: %u min, rain %u (to %u), eaves %u, showers %u, lulls %u, bells %u, knocks %u, phrases %u, chord %u%s\n",
           (unsigned)w.minutes, w.rain, w.rain_to, w.wet, w.showers, w.lulls, w.bells, (unsigned)w.knocks, w.phrases,
           w.chord, w.path ? " (wet path)" : "");
}

static int dump(int st, int minutes, int seed)   /* seed: the world first runs on seed x 5 hours, silently */
{
    stats_t a = {0};
    ear(st, 1);
    en_init();
    style(st);
    if (seed)
        en_ff(seed * 300);
    en_play(1);
    run(0.05, &a);
    printf("# %s: %s on %s, %s\n", en_style_name(st), en_style_scale(st), EN_NOTE_NAME[en_style_tonic(st) % 12],
           en_style_when(st));
    print_world();
    run(60.0 * minutes, &a);
    print_world();
    printf("# peak %.1f dB, rms %.1f dB, max voices %u; notes %u (off the set %u), drips %u (off the chord %u), "
           "strong notes %u (off the chord %u), melody %u, phrases %u, bells %u, knocks %u, birds %u, frogs %u\n",
           db(a.peak), rms(&a), (unsigned)a.maxv, n_notes, off_set, n_drips, off_drips, n_strong, off_strong, n_mel,
           n_phrases, n_bells, n_knocks, n_birds, n_frogs);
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
        run(45.0, &a);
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
        int m[4] = {64, 80, 80, 80}, k;
        sscanf(mix, "%d,%d,%d,%d", &m[0], &m[1], &m[2], &m[3]);
        for (k = 0; k < 4; k++)
            en_set(P_MRAIN + k, m[k]);
    }
    en_play(1);
    wav_open(path);
    run(sec, &a);
    wav_close();
    printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), rms(&a));
    return 0;
}

static double rms_of(int st, int mixmask, double warm, double sec, stats_t *out)   /* the mix: bit k on */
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
    if (out)
        *out = a;
    return rms(&a);
}

static int levels(void)
{
    int i;
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a;
        double all = rms_of(i, 15, 20.0, 300.0, &a);
        double rn = rms_of(i, 1, 20.0, 300.0, 0), wt = rms_of(i, 2, 20.0, 300.0, 0);
        double bl = rms_of(i, 4, 20.0, 300.0, 0), gd = rms_of(i, 8, 20.0, 300.0, 0);
        printf("%-16s all %5.1f (peak %5.1f, low %5.1f, high %5.1f) | rain %5.1f water %5.1f bells %5.1f garden %5.1f\n",
               en_style_name(i), all, db(a.peak), db(sqrt(a.lo2 / (a.n / 2))), db(sqrt(a.hi2 / (a.n / 2))), rn, wt, bl,
               gd);
    }
    return 0;
}

/* the rain alone: the wash and the drops apart (their energy), and how spiky the drops are (the spread of 5 ms
 * frames' energy, and the crest) at a light, a steady and a heavy rain */
extern int en_dbg_rain;
static int rainmix(void)
{
    static const int SHO[3] = {0, 50, 100};
    int k, m;
    for (k = 0; k < 3; k++) {
        double r[3], cv = 0.0, crest = 0.0;
        for (m = 0; m < 3; m++) {
            static int32_t buf[441 * 2];
            double e[2000], mean = 0.0, var = 0.0, pk = 0.0, s2 = 0.0;
            int f, j;
            en_dbg_rain = m;
            en_init();
            style(3);
            en_set(P_SHOWERS, SHO[k]);
            en_set(P_MWATER, 0);
            en_set(P_MBELLS, 0);
            en_set(P_MGARDEN, 0);
            en_ff(240);
            en_play(1);
            for (f = 0; f < 1000; f++)
                en_render(buf, 441, 4096);
            for (f = 0; f < 2000; f++) {         /* 10 ms frames: 2 x 5 ms */
                double s = 0.0;
                en_render(buf, 221, 4096);
                for (j = 0; j < 442; j += 2) {
                    double v = (double)buf[j] / 8388608.0;
                    s += v * v;
                    pk = fabs(v) > pk ? fabs(v) : pk;
                }
                e[f] = s / 221.0;
                mean += e[f];
                s2 += s;
            }
            mean /= 2000.0;
            for (f = 0; f < 2000; f++)
                var += (e[f] - mean) * (e[f] - mean);
            r[m] = db(sqrt(mean));
            if (m == 2) {
                cv = sqrt(var / 2000.0) / mean;
                crest = db(pk / sqrt(s2 / (2000.0 * 221.0)));
            }
        }
        en_dbg_rain = 0;
        printf("showers %3d (rain %.2f): all %.1f dB, wash %.1f, drops %.1f; drops: 5 ms energy spread %.2f, crest %.1f dB\n",
               SHO[k], (double)en_rain, r[0], r[1], r[2], cv, crest);
    }
    return 0;
}

int main(int argc, char **argv)
{
    int i;
    double lv[EN_NSTYLES], lmin = 1e9, lmax = -1e9;
    if (argc > 3 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), atoi(argv[3]), argc > 4 ? atoi(argv[4]) : 0);
    if (argc > 3 && !strcmp(argv[1], "hours"))
        return hours(atoi(argv[2]), atoi(argv[3]));
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 4 && !strcmp(argv[1], "wav"))
        return one_wav(atoi(argv[2]), atof(argv[3]), argv[4], argc > 5 ? argv[5] : 0);
    if (argc > 1 && !strcmp(argv[1], "levels"))
        return levels();
    if (argc > 1 && !strcmp(argv[1], "rain"))
        return rainmix();
    /* the tunings */
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS];
        int k, a, b;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "style %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 16, "name %s too long", en_style_name(i));
        for (a = 0; a < 5; a++)
            for (b = 0; b < 5; b++) {
                int d = ((en_deg_cents(i, b) - en_deg_cents(i, a)) % 1200 + 1200) % 1200;
                CHECK(a == b || (d > 150 && d < 1050), "%s: a semitone in the set (%d, %d)", en_style_name(i), a, b);
            }
        for (k = i + 1; k < EN_NSTYLES; k++)
            CHECK(strcmp(en_style_name(i), en_style_name(k)), "two gardens named %s", en_style_name(i));
    }
    /* every tuned sound over 40 minutes (the melody busy): in the set; drips and strong notes on the chord */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0};
        ear(i, 0);
        ear_reset();
        en_init();
        style(i);
        en_set(P_MELODY, 100);
        en_set(P_EVENTS, 100);
        en_play(1);
        run(2400.0, &a);
        printf("  %-16s 40 min: %u notes (%u off the set), %u drips (%u off the chord), %u strong (%u off), %u melody, "
               "%u phrases, %u chords, %u bells, %u knocks, %u birds, %u frog calls\n",
               en_style_name(i), n_notes, off_set, n_drips, off_drips, n_strong, off_strong, n_mel, n_phrases,
               n_chords, n_bells, n_knocks, n_birds, n_frogs);
        CHECK(off_set == 0, "%s: notes off the set", en_style_name(i));
        CHECK(off_drips == 0, "%s: drips off the chord", en_style_name(i));
        CHECK(off_strong == 0, "%s: strong notes off the chord", en_style_name(i));
        CHECK(n_phrases >= 20, "%s: %u phrases in 40 min", en_style_name(i), n_phrases);
        CHECK(n_chords >= 20, "%s: the chord hardly moves (%u)", en_style_name(i), n_chords);
        CHECK(n_drips >= 100 && n_knocks >= 40 && n_bells >= 2, "%s: the garden too quiet", en_style_name(i));
    }
    /* the worlds: fresh ones valid; a day of weather keeps them valid and brings showers, lulls, bells */
    for (i = 0; i < EN_NSTYLES; i++) {
        en_world_t w, w0;
        int hr;
        ear(i, 0);
        ear_reset();
        en_world_fresh(i, &w0);
        CHECK(en_world_valid(&w0, i), "%s: fresh world invalid", en_style_name(i));
        CHECK(!en_world_valid(&w0, (i + 1) % EN_NSTYLES), "%s: world valid for another garden", en_style_name(i));
        en_init();
        style(i);
        en_play(1);
        for (hr = 0; hr < 24; hr++) {
            stats_t a = {0};
            en_ff(60);
            run(0.3, &a);
            en_world_get(&w);
            CHECK(en_world_valid(&w, i), "%s: world invalid after %d h", en_style_name(i), hr);
        }
        printf("  %-16s a day: %u showers, %u lulls, %u bells, rain now %u\n", en_style_name(i), w.showers, w.lulls,
               w.bells, w.rain);
        CHECK(w.showers >= 4 && w.lulls >= 4 && w.bells >= 20, "%s: no weather in a day", en_style_name(i));
    }
    /* every garden: sound within seconds, bounded over a long run, nothing NaN; their levels close together */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0}, b = {0};
        uint32_t n0;
        ear(i, 0);
        en_init();
        style(i);
        en_play(1);
        run(60.0, &a);
        n0 = en_notes_played;
        run(840.0, &b);
        lv[i] = rms(&b);
        lmin = lv[i] < lmin ? lv[i] : lmin;
        lmax = lv[i] > lmax ? lv[i] : lmax;
        printf("%-16s first minute rms %5.1f dB peak %5.1f dB; next 14 min peak %5.1f dB, rms %5.1f dB (low %5.1f, "
               "high %5.1f), notes/min %4.1f, voices %u\n",
               en_style_name(i), rms(&a), db(a.peak), db(b.peak), lv[i], db(sqrt(b.lo2 / (b.n / 2))),
               db(sqrt(b.hi2 / (b.n / 2))), (double)(en_notes_played - n0) / 14.0,
               (unsigned)(a.maxv > b.maxv ? a.maxv : b.maxv));
        CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
        CHECK(rms(&a) > -40.0, "%s: too quiet", en_style_name(i));
        CHECK(lv[i] > -34.0 && lv[i] < -16.0, "%s: level %.1f", en_style_name(i), lv[i]);
        CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
    }
    printf("levels: %.1f .. %.1f dB (a spread of %.1f dB)\n", lmin, lmax, lmax - lmin);
    CHECK(lmax - lmin <= 4.0, "the gardens' levels spread %.1f dB", lmax - lmin);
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
        en_event(EV_SHOWER);
        en_event(EV_BELL);
        en_event(EV_FROGS);
        run(300.0, &a);
        CHECK(en_notes_played > n0 + 10, "%s: the shower silent", en_style_name(i));
        en_event(EV_LULL);
        en_event(EV_BIRD);
        en_event(EV_KNOCK);
        run(180.0, &a);
        printf("%-16s everything up, every event: peak %.1f dB, rms %.1f dB, voices %u\n", en_style_name(i),
               db(a.peak), rms(&a), a.maxv);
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
        run(50.0, &a);
        en_event(EV_BELL);
        run(1.0, &a);
        en_play(0);
        run(30.0, &a);
        run(2.0, &b);
        CHECK(db(b.peak) < -70.0, "rested: peak %.1f dB", db(b.peak));
        en_play(1);
        memset(&b, 0, sizeof b);
        run(20.0, &b);
        CHECK(rms(&b) > -50.0, "resumed: rms %.1f", rms(&b));
    }
    /* a key: the garden's instrument on the nearest note, even resting (koto, bowl bells, flute) */
    {
        static const int KS[3] = {0, 1, 2};
        int k;
        for (k = 0; k < 3; k++) {
            stats_t a = {0};
            uint32_t n0;
            ear(KS[k], 0);
            en_init();
            style(KS[k]);
            en_play(0);
            run(3.0, &a);
            memset(&a, 0, sizeof a);
            n0 = en_notes_played;
            en_note(65, 100);
            run(2.0, &a);
            CHECK(en_notes_played == n0 + 1, "%s: a key: no note", en_style_name(KS[k]));
            CHECK(db(a.peak) > -40.0, "%s: a key: peak %.1f dB", en_style_name(KS[k]), db(a.peak));
            en_note(65, 0);
            run(25.0, &a);
            memset(&a, 0, sizeof a);
            run(1.0, &a);
            CHECK(db(a.peak) < -60.0, "%s: a key lifted: still %.1f dB", en_style_name(KS[k]), db(a.peak));
        }
    }
    /* the mix: each part alone sounds; all off is silence */
    for (i = 0; i < EN_NSTYLES; i += 4) {
        double all = rms_of(i, 15, 30.0, 90.0, 0), none = rms_of(i, 0, 30.0, 60.0, 0), rn = rms_of(i, 1, 30.0, 90.0, 0);
        double wt = rms_of(i, 2, 30.0, 90.0, 0), bl = rms_of(i, 4, 30.0, 90.0, 0), gd = rms_of(i, 8, 30.0, 90.0, 0);
        printf("%-16s mix rms: all %.1f, rain %.1f, water %.1f, bells %.1f, garden %.1f, none %.1f dB\n",
               en_style_name(i), all, rn, wt, bl, gd, none);
        CHECK(none < -100.0, "%s: all off still sounds (%.1f)", en_style_name(i), none);
        CHECK(rn > -45.0 && wt > -50.0 && bl > -60.0 && gd > -60.0, "%s: a part alone silent", en_style_name(i));
    }
    /* all off while it plays (a key held too): silence within seconds */
    {
        stats_t a = {0};
        int k;
        en_init();
        style(2);
        en_play(1);
        en_note(62, 100);
        run(40.0, &a);
        for (k = 0; k < 4; k++)
            en_set(P_MRAIN + k, 0);
        run(10.0, &a);                           /* (the air rings away first) */
        memset(&a, 0, sizeof a);
        run(15.0, &a);
        en_note(62, 0);
        printf("all off mid-run: peak %.1f dB\n", db(a.peak));
        CHECK(db(a.peak) < -100.0, "all off mid-run still sounds (%.1f dB)", db(a.peak));
    }
    /* the cost: ns a frame, each garden as it is, then dense with a shower and everything up */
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
                    en_set(P_SHOWERS, 100);
                    en_set(P_DRIPS, 100);
                    en_set(P_MELODY, 100);
                    en_set(P_SPOUT, 100);
                    en_set(P_BREEZE, 100);
                    en_set(P_MRAIN, 100);
                }
                en_play(1);
                for (b = 0; b < 3000; b++)
                    en_render(buf, 256, 4096);
                if (pass) {
                    en_event(EV_SHOWER);
                    en_event(EV_FROGS);
                    en_event(EV_BELL);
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
    printf(fails ? "bamboo_test: %d FAILED\n" : "bamboo_test: all passed\n", fails);
    return fails != 0;
}
